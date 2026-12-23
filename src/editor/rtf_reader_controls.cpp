// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_controls.cpp
/// @brief Import of RTF: the control words and symbols, read from the bytes and handed to
///        the parts they belong to

#include "kalahari/editor/detail/rtf_reader_internal.h"
#include <kalahari/core/ascii_characters.h>

#include <QByteArray>
#include <QChar>
#include <QLatin1Char>
#include <QLatin1String>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

namespace kalahari::editor::rtf {

namespace {

constexpr int MAX_CONTROL_LETTERS = 32;
constexpr int MAX_PARAMETER_DIGITS = 10;
constexpr int UNICODE_RANGE = 65536;  ///< \u of a negative number is this much more
constexpr char16_t NO_BREAK_SPACE = 0x00A0;
constexpr char16_t NO_BREAK_HYPHEN = 0x2011;

bool isLetter(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

}  // namespace

void RtfReader::readControl() {
    if (m_pos >= m_data.size()) {
        return;
    }
    const char first = m_data.at(m_pos);
    if (!isLetter(first)) {
        ++m_pos;
        readSymbol(first);
        return;
    }
    const QByteArray word = readWord();
    const std::optional<int> parameter = readParameter();
    if (m_pos < m_data.size() && m_data.at(m_pos) == ' ') {
        ++m_pos;  // the delimiter
    }
    const bool ignorable = std::exchange(m_ignorable, false);
    if (word != "u" && word != "bin" && skipUnicodeFallback()) {
        return;
    }
    if (ignorable || isDestination(word)) {
        startDestination(word, ignorable);
        return;
    }
    handleWord(word, parameter);
}

QByteArray RtfReader::readWord() {
    QByteArray word;
    while (m_pos < m_data.size() && word.size() < MAX_CONTROL_LETTERS &&
           isLetter(m_data.at(m_pos))) {
        word += m_data.at(m_pos++);
    }
    // Scrivener's own words have underscores: \Scrv_annot
    if (word == "Scrv") {
        while (m_pos < m_data.size() && word.size() < MAX_CONTROL_LETTERS &&
               (isLetter(m_data.at(m_pos)) || m_data.at(m_pos) == '_')) {
            word += m_data.at(m_pos++);
        }
    }
    return word;
}

std::optional<int> RtfReader::readParameter() {
    const qsizetype start = m_pos;
    const bool negative = m_pos < m_data.size() && m_data.at(m_pos) == '-';
    if (negative) {
        ++m_pos;
    }
    std::int64_t value = 0;
    int digits = 0;
    while (m_pos < m_data.size() && isDigit(m_data.at(m_pos))) {
        if (digits < MAX_PARAMETER_DIGITS) {
            value = (value * core::DECIMAL_BASE) + (m_data.at(m_pos) - '0');
        }
        ++digits;
        ++m_pos;
    }
    if (digits == 0) {
        m_pos = start;  // a '-' alone is text
        return std::nullopt;
    }
    value = std::min<std::int64_t>(value, std::numeric_limits<int>::max());
    return static_cast<int>(negative ? -value : value);
}

void RtfReader::readSymbol(char symbol) {
    m_ignorable = false;
    switch (symbol) {
        case '*':
            m_ignorable = true;  // the next word is a destination the reader may leave out
            return;
        case '\'':
            readHexByte();
            return;
        case '\r':
        case '\n':
            if (!skipUnicodeFallback()) {
                endParagraph();  // \<newline>: Cocoa's paragraph
            }
            return;
        default:
            break;
    }
    if (skipUnicodeFallback()) {
        return;
    }
    switch (symbol) {
        case '\\':
        case '{':
        case '}':
            addCharacter(QChar(QLatin1Char(symbol)));
            break;
        case '\t':
            addTab();
            break;
        case '~':
            addCharacter(QChar(NO_BREAK_SPACE));
            break;
        case '_':
            addCharacter(QChar(NO_BREAK_HYPHEN));
            break;
        default:
            break;  // \- (an optional hyphen), \: and \| write nothing
    }
}

bool RtfReader::skipUnicodeFallback() {
    if (m_unicodeLeft > 0) {
        --m_unicodeLeft;
        return true;
    }
    return false;
}

void RtfReader::readHexByte() {
    if (m_pos + 2 > m_data.size()) {
        m_pos = m_data.size();
        return;
    }
    bool ok = false;
    // \'hh: a byte in two hexadecimal digits
    const int value = m_data.mid(m_pos, 2).toInt(&ok, core::HEXADECIMAL_BASE);
    m_pos += 2;
    if (!ok || skipUnicodeFallback() || state().destination == Destination::Picture) {
        return;
    }
    addByte(static_cast<unsigned char>(value));
}

void RtfReader::handleWord(const QByteArray& word, std::optional<int> parameter) {
    if (handleUnicodeWord(word, parameter)) {
        return;
    }
    switch (state().destination) {
        case Destination::Picture:
            readPictureWord(word, parameter);
            return;
        case Destination::FontTable:
            readFontWord(word, parameter);
            return;
        case Destination::ColorTable:
            readColorWord(word, parameter.value_or(0));
            return;
        case Destination::Skip:
        case Destination::Info:
            return;
        case Destination::Style:
            if (readStyleWord(word, parameter)) {
                return;
            }
            break;
        case Destination::Attachment:
            if (word == "width" && parameter) {
                m_attachmentWidth = *parameter;
                return;
            }
            break;
        default:
            break;
    }
    const bool on = parameter.value_or(1) != 0;
    if (handleDocumentWord(word, parameter) || handleCharacterWord(word, parameter, on) ||
        handleParagraphWord(word, parameter, on)) {
        return;
    }
    if (state().destination == Destination::Body && handleTableWord(word, parameter)) {
        return;
    }
    handleTextWord(word);
}

bool RtfReader::handleUnicodeWord(const QByteArray& word, std::optional<int> parameter) {
    if (word == "bin") {
        readBinary(parameter.value_or(0));
    } else if (word == "uc") {
        state().unicodeSkip = std::max(0, parameter.value_or(1));
    } else if (word == "u" && parameter) {
        const int code = *parameter < 0 ? *parameter + UNICODE_RANGE : *parameter;
        if (code > 0 && code < UNICODE_RANGE) {
            addCharacter(QChar(static_cast<char16_t>(code)));
        }
        m_unicodeLeft = state().unicodeSkip;
    } else {
        return false;
    }
    return true;
}

}  // namespace kalahari::editor::rtf
