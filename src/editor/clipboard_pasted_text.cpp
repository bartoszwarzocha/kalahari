// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_pasted_text.cpp
/// @brief The text of a paragraph of HTML that Qt has read: its characters, Word's marks in
///        it, and the formats a paste mode keeps

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>

#include <QChar>
#include <QFont>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextFormat>
#include <QTextList>

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::clipboard {

namespace {

/// @brief The points of a pixel of CSS: CSS has 96 pixels in an inch, 72 points
constexpr double POINTS_PER_CSS_PIXEL = 0.75;

/// @brief Whether XML, and so KML, can hold a character of a text read from HTML: not a
///        control character other than a tab, not a mark of Qt's document (an object, the
///        start or end of a frame), not U+FFFE or U+FFFF
bool holdable(QChar ch)
{
    const char16_t code = ch.unicode();
    return xmlCanHold(ch) && code != QChar::ObjectReplacementCharacter && code != FRAME_START &&
           code != FRAME_END;
}

/// @brief The length of the white space a text starts with
qsizetype leadingSpaceOf(const QString& text)
{
    const auto* const end =
        std::ranges::find_if_not(text, [](QChar ch) { return ch.isSpace(); });
    return std::distance(text.cbegin(), end);
}

/// @brief Take the number or bullet of Word's list item into @p text when a fragment is it
///        (a span with the family WORD_LIST_MARK before the text): false for any other one
bool takeWordMark(const QTextFragment& fragment, PastedText& text)
{
    const QStringList families = fragment.charFormat().fontFamilies().toStringList();
    const auto mark = std::ranges::find_if(families, [](const QString& family) {
        return family.startsWith(QLatin1String(WORD_LIST_MARK));
    });
    if (mark == families.end() || !text.text.trimmed().isEmpty()) {
        return false;
    }
    const QStringList parts =
        mark->mid(QLatin1String(WORD_LIST_MARK).size()).split(QLatin1Char('-'));
    if (parts.size() == 2) {
        text.wordList = parts.at(0).toInt();
        text.wordLevel = parts.at(1).toInt() - 1;
    }
    text.wordMark += fragment.text();
    return true;
}

/// @brief Add the characters of a fragment that XML can hold to @p text, with @p format; a
///        line break of Word's page break (@p pageBreak) is a page break of the text
void appendCharacters(PastedText& text, const QString& part, const QTextCharFormat& format,
                      bool pageBreak)
{
    for (qsizetype i = 0; i < part.size(); ++i) {
        const QChar ch = part.at(i);
        if (pageBreak && ch == QChar::LineSeparator) {
            text.pageBreaks.push_back(text.text.size());
        } else if (ch.isHighSurrogate() && i + 1 < part.size() &&
                   part.at(i + 1).isLowSurrogate()) {
            text.append(ch, format);
            text.append(part.at(++i), format);
        } else if (!ch.isSurrogate() && holdable(ch)) {
            text.append(ch, format);
        }
    }
}

/// @brief The text of Word's list item when only the text is pasted: the number stays, as a
///        list of HTML keeps it, and a bullet of Symbol or Wingdings is the character it shows
PastedText withWordNumber(const PastedText& text)
{
    const ListLevel shown =
        wordListLevelOf(text.wordMark, ListKind::Numbered, 0, std::nullopt).first;
    PastedText marked;
    marked.append((shown.isBullet() ? shown.bullet : text.wordMark.trimmed()) +
                      QLatin1Char(' '),
                  QTextCharFormat());
    const qsizetype shift = marked.text.size();
    marked.append(text);
    for (const qsizetype pageBreak : text.pageBreaks) {
        marked.pageBreaks.push_back(pageBreak + shift);
    }
    return marked;
}

/// @brief The family of a CSS font list that a computer can have: the first that is not a
///        generic one (serif, monospace...) or a browser's name of the system's font
QString sourceFontFamily(const QStringList& families)
{
    static const QStringList generic = {
        QStringLiteral("serif"),         QStringLiteral("sans-serif"),
        QStringLiteral("monospace"),     QStringLiteral("cursive"),
        QStringLiteral("fantasy"),       QStringLiteral("system-ui"),
        QStringLiteral("ui-serif"),      QStringLiteral("ui-sans-serif"),
        QStringLiteral("ui-monospace"),  QStringLiteral("ui-rounded"),
        QStringLiteral("math"),          QStringLiteral("emoji"),
        QStringLiteral("fangsong"),      QStringLiteral("BlinkMacSystemFont"),
        QLatin1String(PAGE_BREAK_MARK)};
    for (const QString& family : families) {
        const QString name = family.trimmed();
        if (!name.isEmpty() && !name.startsWith(u'-') &&
            !name.startsWith(QLatin1String(WORD_LIST_MARK)) &&
            !generic.contains(name, Qt::CaseInsensitive)) {
            return name;
        }
    }
    return {};
}

/// @brief The emphasis of a fragment's format, and its link to a page or an e-mail address
///        (not one to a place in the source page, nor a script); a link's underline and color
///        are the look of a link
/// @param heading The fragment is in a heading, whose own bold is the look of a heading
QTextCharFormat emphasisOf(const QTextCharFormat& source, bool heading)
{
    QTextCharFormat format;
    if (!heading && source.fontWeight() >= QFont::DemiBold) {
        format.setFontWeight(QFont::Bold);
    }
    if (source.fontItalic()) {
        format.setFontItalic(true);
    }
    if (source.fontUnderline() && !source.isAnchor()) {
        format.setFontUnderline(true);
    }
    if (source.fontStrikeOut()) {
        format.setFontStrikeOut(true);
    }
    const QTextCharFormat::VerticalAlignment vertical = source.verticalAlignment();
    if (vertical == QTextCharFormat::AlignSubScript ||
        vertical == QTextCharFormat::AlignSuperScript) {
        format.setVerticalAlignment(vertical);
    }
    if (source.fontCapitalization() == QFont::SmallCaps ||
        source.fontCapitalization() == QFont::AllUppercase) {
        format.setFontCapitalization(source.fontCapitalization());
    }
    if (source.isAnchor() && isOpenableLinkAddress(source.anchorHref())) {
        setLinkAddress(format, source.anchorHref().trimmed());
    }
    return format;
}

/// @brief Add the look of the source to a format: its font, size and colors (KmlSerializer
///        leaves out black and transparent ones) and its letter spacing
void addSourceLook(QTextCharFormat& format, const QTextCharFormat& source)
{
    const QString family = sourceFontFamily(source.fontFamilies().toStringList());
    if (!family.isEmpty()) {
        format.setFontFamilies({family});
    }
    if (source.hasProperty(QTextFormat::FontPointSize) && source.fontPointSize() > 0) {
        format.setFontPointSize(source.fontPointSize());
    } else if (source.hasProperty(QTextFormat::FontPixelSize) &&
               source.intProperty(QTextFormat::FontPixelSize) > 0) {
        format.setFontPointSize(source.intProperty(QTextFormat::FontPixelSize) *
                                POINTS_PER_CSS_PIXEL);
    }
    if (source.hasProperty(QTextFormat::ForegroundBrush) && !source.isAnchor()) {
        format.setForeground(source.foreground().color());
    }
    if (source.hasProperty(QTextFormat::BackgroundBrush)) {
        format.setBackground(source.background().color());
    }
    if (source.hasProperty(QTextFormat::FontLetterSpacing) &&
        source.fontLetterSpacingType() == QFont::AbsoluteSpacing &&
        source.fontLetterSpacing() != 0.0) {
        // In CSS pixels, as the size above
        format.setProperty(KmlPropLetterSpacing,
                           std::clamp(source.fontLetterSpacing() * POINTS_PER_CSS_PIXEL,
                                      MIN_LETTER_SPACING, MAX_LETTER_SPACING));
    }
}

}  // namespace

void PastedText::append(QChar ch, const QTextCharFormat& format)
{
    text += ch;
    formats.push_back(format);
}

void PastedText::append(const QString& part, const QTextCharFormat& format)
{
    for (const QChar ch : part) {
        append(ch, format);
    }
}

void PastedText::append(const PastedText& part)
{
    text += part.text;
    formats.insert(formats.end(), part.formats.begin(), part.formats.end());
}

PastedText PastedText::mid(qsizetype from, qsizetype to) const
{
    PastedText part;
    part.text = text.mid(from, to - from);
    part.formats.assign(formats.begin() + from, formats.begin() + to);
    return part;
}

bool PastedText::shows() const
{
    return std::ranges::any_of(text, [](QChar ch) { return ch != u' '; });
}

void PastedText::trim()
{
    std::vector<bool> kept(text.size(), true);
    qsizetype lineStart = 0;
    for (qsizetype i = 0; i <= text.size(); ++i) {
        if (i < text.size() && text.at(i) != QChar::LineSeparator) {
            continue;
        }
        for (qsizetype j = lineStart; j < i && text.at(j) == u' '; ++j) {
            kept[j] = false;
        }
        for (qsizetype j = i - 1; j >= lineStart && text.at(j) == u' '; --j) {
            kept[j] = false;
        }
        lineStart = i + 1;
    }
    keep(kept);

    if (text.endsWith(QChar(QChar::LineSeparator))) {
        text.chop(1);
        formats.pop_back();
    }
    while (!text.isEmpty() && (text.back() == u' ' || text.back() == QChar::Nbsp)) {
        text.chop(1);
        formats.pop_back();
    }
}

void PastedText::keep(const std::vector<bool>& kept)
{
    QString keptText;
    std::vector<QTextCharFormat> keptFormats;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (kept[i]) {
            keptText += text.at(i);
            keptFormats.push_back(formats[i]);
        }
    }
    text = keptText;
    formats = std::move(keptFormats);
}

/// @brief The text of a block with the formats the mode keeps; a list item starts with
///        its number or bullet
PastedText PastedKml::textOf(const QTextBlock& block, bool heading) const
{
    PastedText text;
    if (const QTextList* list = block.textList(); list != nullptr && !keepsStructure()) {
        text.append(listMarker(*list, block) + QLatin1Char(' '), QTextCharFormat());
    }
    bool afterWordMark = false;  // the white space after Word's number is left out
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const QTextCharFormat source = fragment.charFormat();
        if (source.isImageFormat()) {
            continue;  // until the editor has images
        }
        if (takeWordMark(fragment, text)) {
            afterWordMark = true;
            continue;
        }
        QString part = fragment.text();
        if (afterWordMark) {
            part = part.mid(leadingSpaceOf(part));
            afterWordMark = part.isEmpty();  // only white space: more of it may follow
        }
        appendCharacters(
            text, part, keptFormat(source, heading),
            source.fontFamilies().toStringList().contains(QLatin1String(PAGE_BREAK_MARK)));
    }
    if (text.wordList >= 0 && !keepsStructure()) {
        return withWordNumber(text);
    }
    return text;
}

/// @brief The format the mode keeps of a fragment's format
/// @param heading The fragment is in a heading, whose own bold is the look of a heading
QTextCharFormat PastedKml::keptFormat(const QTextCharFormat& source, bool heading) const
{
    if (m_mode == PasteMode::Text) {
        return {};
    }
    QTextCharFormat format = emphasisOf(source, heading);
    if (m_mode == PasteMode::Source) {
        addSourceLook(format, source);
    }
    return format;
}

}  // namespace kalahari::editor::clipboard
