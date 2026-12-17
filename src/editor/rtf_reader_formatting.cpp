// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_formatting.cpp
/// @brief Import of RTF: the control words of the document, the characters, their positions,
///        the paragraphs and the text, and of the tables of fonts and colors

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/paragraph_format.h"

#include <QByteArray>
#include <QChar>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QSet>
#include <QString>

#include <optional>

namespace kalahari::editor::rtf {

namespace {

constexpr double HALF_POINTS = 2.0;    ///< \fs is in half points
constexpr int OEM_MULTILINGUAL = 850;
constexpr int OUTLINE_LEVELS = 9;
constexpr int DEFAULT_RAISE = 6;      ///< \up and \dn without a number: 3 points

}  // namespace

void RtfReader::readFontWord(const QByteArray& word, std::optional<int> parameter) {
    if (!parameter) {
        return;
    }
    if (word == "f") {
        m_font = *parameter;
        m_fonts[m_font] = Font();
        m_fontName.clear();
    } else if (word == "fcharset") {
        m_fonts[m_font].charset = *parameter;
    } else if (word == "cpg") {
        m_fonts[m_font].codePage = *parameter;
    }
}

void RtfReader::readColorWord(const QByteArray& word, int value) {
    if (word == "red") {
        m_red = value;
    } else if (word == "green") {
        m_green = value;
    } else if (word == "blue") {
        m_blue = value;
    }
}

bool RtfReader::handleDocumentWord(const QByteArray& word, std::optional<int> parameter) {
    if (word == "ansicpg" && parameter) {
        m_codePage = *parameter;
    } else if (word == "mac") {
        m_codePage = MAC_ROMAN;
    } else if (word == "pc") {
        m_codePage = OEM_UNITED_STATES;
    } else if (word == "pca") {
        m_codePage = OEM_MULTILINGUAL;
    } else if (word == "deff" && parameter) {
        m_defaultFont = *parameter;
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handleCharacterWord(const QByteArray& word, std::optional<int> parameter, bool on) {
    if (handleCharacterSwitch(word, on) || (parameter && handleCharacterValue(word, *parameter))) {
        return true;
    }
    return handlePositionWord(word, parameter, on);
}

bool RtfReader::handleCharacterSwitch(const QByteArray& word, bool on) {
    static const QSet<QByteArray> underlines{
        "ul",      "uld",     "uldash", "uldashd", "uldashdd", "uldb",     "ulhwave",
        "ulldash", "ulth",    "ulthd",  "ulthdash", "ulthdashd", "ulthdashdd", "ulthldash",
        "ululdbwave", "ulw",  "ulwave",
    };
    State& now = state();
    ImportCharFormat& format = now.format;
    if (word == "plain") {
        format = ImportCharFormat();
        now.font = m_defaultFont;
        now.hidden = false;
    } else if (word == "b") {
        format.bold = on;
    } else if (word == "i") {
        format.italic = on;
    } else if (underlines.contains(word)) {
        format.underline = on;
    } else if (word == "ulnone") {
        format.underline = false;
    } else if (word == "strike" || word == "striked") {
        format.strike = on;
    } else if (word == "v") {
        now.hidden = on;
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handleCharacterValue(const QByteArray& word, int value) {
    State& now = state();
    ImportCharFormat& format = now.format;
    if (word == "f") {
        now.font = value;
        format.font = m_fonts.value(value).name;
    } else if (word == "fs") {
        format.size = value / HALF_POINTS;
    } else if (word == "cf") {
        format.color = m_colors.value(value);
    } else if (word == "cb" || word == "highlight" || word == "chcbpat") {
        format.background = m_colors.value(value);
    } else if (word == "expndtw") {
        format.spacing = value / TWIPS_PER_POINT;
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handlePositionWord(const QByteArray& word, std::optional<int> parameter, bool on) {
    ImportCharFormat& format = state().format;
    if (word == "super") {
        format.superscript = on;
        format.subscript = false;
    } else if (word == "sub") {
        format.subscript = on;
        format.superscript = false;
    } else if (word == "nosupersub") {
        format.superscript = false;
        format.subscript = false;
    } else if (word == "up") {
        format.superscript = parameter.value_or(DEFAULT_RAISE) > 0;
    } else if (word == "dn") {
        format.subscript = parameter.value_or(DEFAULT_RAISE) > 0;
    } else if (word == "scaps") {
        format.caps = on ? QStringLiteral("small") : QString();
    } else if (word == "caps") {
        format.caps = on ? QStringLiteral("all") : QString();
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handleParagraphWord(const QByteArray& word, std::optional<int> parameter, bool on) {
    static const QHash<QByteArray, QString> alignments{
        {"ql", QStringLiteral("left")},       {"qc", QStringLiteral("center")},
        {"qr", QStringLiteral("right")},      {"qj", QStringLiteral("justify")},
        {"qd", QStringLiteral("justify")},
    };
    ParagraphState& paragraph = state().paragraph;
    if (word == "pard") {
        paragraph = ParagraphState();
    } else if (const auto align = alignments.constFind(word); align != alignments.cend()) {
        paragraph.align = *align;
    } else if (word == "keepn") {
        paragraph.own.keepWithNext = on;
    } else if (word == "keep") {
        paragraph.own.keepTogether = on;
    } else if (word == "pagebb") {
        paragraph.own.pageBreakBefore = on;
    } else if (word == "widctlpar") {
        paragraph.own.widowControl = true;
    } else if (word == "nowidctlpar") {
        paragraph.own.widowControl = false;
    } else if (word == "slmult") {
        paragraph.lineMultiple = on;
    } else if (!parameter) {
        return false;
    } else {
        return handleParagraphValue(word, *parameter);
    }
    return true;
}

bool RtfReader::handleParagraphValue(const QByteArray& word, int value) {
    ParagraphState& paragraph = state().paragraph;
    const double points = value / TWIPS_PER_POINT;
    if (word == "s") {
        paragraph.style = QStringLiteral("s%1").arg(value);
    } else if (word == "outlinelevel") {
        paragraph.outline = value >= 0 && value < OUTLINE_LEVELS ? value + 1 : 0;
    } else if (word == "fi") {
        paragraph.own.firstLineIndent = points;
    } else if (word == "li") {
        paragraph.own.leftIndent = points;
    } else if (word == "ri") {
        paragraph.own.rightIndent = points;
    } else if (word == "sb") {
        paragraph.own.spaceBefore = points;
    } else if (word == "sa") {
        paragraph.own.spaceAfter = points;
    } else if (word == "sl") {
        paragraph.line = value;
    } else if (word == "ls") {
        paragraph.list = value;
    } else if (word == "ilvl") {
        paragraph.listLevel = value;
    } else {
        return false;
    }
    return true;
}

void RtfReader::handleTextWord(const QByteArray& word) {
    static const QHash<QByteArray, char16_t> characters{
        {"emdash", 0x2014},    {"endash", 0x2013},  {"bullet", 0x2022},
        {"lquote", 0x2018},    {"rquote", 0x2019},  {"ldblquote", 0x201C},
        {"rdblquote", 0x201D}, {"emspace", 0x2003}, {"enspace", 0x2002},
        {"qmspace", 0x2005},
    };
    if (word == "par") {
        endParagraph();
    } else if (word == "sect") {
        endSection();
    } else if (word == "sbknone" || word == "sbkcol") {
        continueSection();
    } else if (word == "line" || word == "softline") {
        addRun(ImportRun::Kind::LineBreak);
    } else if (word == "tab") {
        addTab();
    } else if (word == "page") {
        addPageBreak();
    } else if (word == "ftnalt") {
        sink().endnote = sink().target == Sink::Target::Note;
    } else if (const auto it = characters.constFind(word); it != characters.cend()) {
        addCharacter(QChar(*it));
    }
    // The rest (\chftn, \chatn, \cocoartf, \rtlch...) writes nothing
}

}  // namespace kalahari::editor::rtf
