// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_text.cpp
/// @brief Import of RTF: the text, its bytes in the code pages of their fonts, and the text of
///        the other destinations (the names of the fonts, the colors, the titles)

#include "kalahari/core/ascii_characters.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/text_lists.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QChar>
#include <QLatin1Char>
#include <QLatin1String>
#include <QSet>
#include <QString>
#include <QStringDecoder>

#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

constexpr int SYMBOL_CHARSET = 2;
constexpr unsigned char FIRST_NON_ASCII = 0x80;  ///< The bytes from it on depend on the code page
/// The code pages of IBM (OEM) have fewer digits; Windows' have four or more
constexpr int FIRST_FOUR_DIGIT_CODE_PAGE = 1000;
constexpr char16_t NOT_SIGN = 0x00AC;        ///< After TextEdit's attachment

/// The code page of a font's \fcharset; 0: the document's
int codePageOfCharset(int charset) {
    static const std::map<int, int> pages{
        {77, MAC_ROMAN}, {128, 932}, {129, 949}, {134, 936}, {136, 950}, {161, 1253},
        {162, 1254},     {163, 1258}, {177, 1255}, {178, 1256}, {186, 1257}, {204, 1251},
        {222, 874},      {238, 1250}, {255, OEM_UNITED_STATES},
    };
    const auto it = pages.find(charset);
    return it == pages.end() ? 0 : it->second;
}

/// The color of a table's entry as the formats keep it; empty for black and white
QString colorOf(int red, int green, int blue) {
    QString color = QStringLiteral("#%1%2%3")
                        .arg(red, 2, core::HEXADECIMAL_BASE, QLatin1Char('0'))
                        .arg(green, 2, core::HEXADECIMAL_BASE, QLatin1Char('0'))
                        .arg(blue, 2, core::HEXADECIMAL_BASE, QLatin1Char('0'));
    if (color == QLatin1String("#000000") || color == QLatin1String("#ffffff")) {
        return {};
    }
    return color;
}

/// The family of a font's face as Cocoa names it ("Palatino-Italic": "Palatino"), so that the
/// italic and bold text of a family is in its family
QString familyOfFace(const QString& name) {
    static const QSet<QString> faces{
        QStringLiteral("Roman"),        QStringLiteral("Regular"),    QStringLiteral("Italic"),
        QStringLiteral("Bold"),         QStringLiteral("BoldItalic"), QStringLiteral("Oblique"),
        QStringLiteral("BoldOblique"),  QStringLiteral("Light"),      QStringLiteral("LightItalic"),
        QStringLiteral("Medium"),       QStringLiteral("MediumItalic"), QStringLiteral("Semibold"),
        QStringLiteral("SemiboldItalic"), QStringLiteral("Book"),     QStringLiteral("BookItalic"),
        QStringLiteral("It"),           QStringLiteral("BoldIt"),
    };
    const qsizetype dash = name.lastIndexOf(QLatin1Char('-'));
    if (dash > 0 && faces.contains(name.mid(dash + 1))) {
        return name.left(dash);
    }
    return name;
}

bool isHexDigit(char ch) {
    return isDigit(ch) || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
}

}  // namespace

void RtfReader::addText(char ch) {
    if (state().destination == Destination::Picture) {
        if (isHexDigit(ch)) {
            m_picture.hex += ch;
        }
        return;
    }
    addByte(static_cast<unsigned char>(ch));
}

void RtfReader::addByte(unsigned char byte) {
    if (skipUnicodeFallback()) {
        return;
    }
    if (byte < FIRST_NON_ASCII) {
        addCharacter(QChar(QLatin1Char(static_cast<char>(byte))));
        return;
    }
    const int fontId = state().destination == Destination::FontTable ? m_font : state().font;
    const auto font = m_fonts.constFind(fontId);
    int codePage = m_codePage;
    if (font != m_fonts.cend() && font->codePage > 0) {
        codePage = font->codePage;
    } else if (font != m_fonts.cend() && font->charset == SYMBOL_CHARSET) {
        addCharacter(byte == SYMBOL_BULLET ? QChar(BULLET_DISC)
                                           : QChar(static_cast<char16_t>(byte)));
        return;
    } else if (font != m_fonts.cend() && codePageOfCharset(font->charset) > 0) {
        codePage = codePageOfCharset(font->charset);
    }
    const QString text = textOf(byte, codePage);
    for (const QChar ch : text) {
        addCharacter(ch);
    }
}

QString RtfReader::textOf(unsigned char byte, int codePage) {
    if (const std::optional<QChar> known = windowsCharacter(byte, codePage)) {
        return {*known};
    }
    auto it = m_decoders.find(codePage);
    if (it == m_decoders.end()) {
        const QByteArray name = codePage == MAC_ROMAN
                                    ? QByteArray("macintosh")
                                    : "windows-" + QByteArray::number(codePage);
        QStringDecoder decoder(name.constData());
        if (!decoder.isValid() && codePage < FIRST_FOUR_DIGIT_CODE_PAGE) {
            decoder = QStringDecoder(("IBM" + QByteArray::number(codePage)).constData());
        }
        it = m_decoders.emplace(codePage, std::move(decoder)).first;
    }
    if (it->second.isValid()) {
        const char ch = static_cast<char>(byte);
        return it->second.decode(QByteArrayView(&ch, 1));
    }
    return {QChar(QLatin1Char(static_cast<char>(byte)))};
}

void RtfReader::addCharacter(QChar ch) {
    if (!addToDestination(ch) || state().hidden) {
        return;
    }
    if (std::exchange(m_afterAttachment, false) && ch == QChar(NOT_SIGN)) {
        return;  // TextEdit's mark of the attachment before it
    }
    const State& now = state();
    ImportBlock& paragraph = sink().paragraph;
    const std::vector<int> annotations = annotationsNow();
    if (!paragraph.runs.empty()) {
        ImportRun& last = paragraph.runs.back();
        if (last.kind == ImportRun::Kind::Text && last.format == now.format &&
            last.link == now.link && last.annotations == annotations) {
            last.text += ch;
            return;
        }
    }
    ImportRun run;
    run.text = QString(ch);
    run.format = now.format;
    run.link = now.link;
    run.annotations = annotations;
    paragraph.runs.push_back(std::move(run));
}

bool RtfReader::addToDestination(QChar ch) {
    switch (state().destination) {
        case Destination::Body:
            return true;
        case Destination::FontTable:
            if (ch == QLatin1Char(';')) {
                m_fonts[m_font].name =
                    familyOfFace(std::exchange(m_fontName, QString()).trimmed());
            } else {
                m_fontName += ch;
            }
            break;
        case Destination::ColorTable:
            if (ch == QLatin1Char(';')) {
                m_colors.insert(m_colorIndex++,
                                m_red < 0 ? QString() : colorOf(m_red, m_green, m_blue));
                m_red = m_green = m_blue = -1;
            }
            break;
        case Destination::Style:
            m_style.name += ch;
            break;
        case Destination::Title:
        case Destination::Author:
        case Destination::AnnotationAuthor:
            m_info += ch;
            break;
        case Destination::FieldInstruction:
        case Destination::ListText:
        case Destination::Attachment:
            m_text += ch;
            break;
        case Destination::Skip:
        case Destination::Info:
        case Destination::StyleSheet:
        case Destination::Picture:
            break;
    }
    return false;
}

std::vector<int> RtfReader::annotationsNow() const {
    const int annotation = m_states.back().annotation;
    return annotation < 0 ? std::vector<int>() : std::vector<int>{annotation};
}

void RtfReader::addTab() {
    if (state().destination == Destination::Body) {
        addRun(ImportRun::Kind::Tab);
    } else if (state().destination == Destination::ListText ||
               state().destination == Destination::FieldInstruction) {
        m_text += QLatin1Char(' ');
    }
}

void RtfReader::addRun(ImportRun::Kind kind, int index) {
    if (state().destination != Destination::Body || state().hidden) {
        return;
    }
    ImportRun run;
    run.kind = kind;
    run.index = index;
    run.format = state().format;
    run.link = state().link;
    if (kind == ImportRun::Kind::Note) {
        run.format.superscript = false;  // a note's number is raised by itself
        run.format.subscript = false;
    }
    sink().paragraph.runs.push_back(std::move(run));
}

}  // namespace kalahari::editor::rtf
