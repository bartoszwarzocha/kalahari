// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_html_notes.cpp
/// @brief The HTML of other programs before Qt reads it: the marks of what Qt's reading does
///        not keep, and the notes of Word and LibreOffice taken out of it

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>

#include <QChar>
#include <QHash>
#include <QLatin1String>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor::clipboard {

namespace {

/// @brief Word's list items with the marks of their numbers (WORD_LIST_MARK)
QString withWordListMarks(const QString& html)
{
    static const QRegularExpression paragraph(
        QStringLiteral("<p\\b[^>]*mso-list:\\s*l\\d+\\s+level(\\d+)\\s+lfo(\\d+)[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression ignore(QStringLiteral("mso-list:\\s*Ignore"),
                                           QRegularExpression::CaseInsensitiveOption);
    QString marked;
    qsizetype copied = 0;
    for (auto it = paragraph.globalMatch(html); it.hasNext();) {
        const QRegularExpressionMatch item = it.next();
        if (item.capturedStart() < copied) {
            continue;
        }
        const qsizetype end =
            html.indexOf(QStringLiteral("</p"), item.capturedEnd(), Qt::CaseInsensitive);
        const QRegularExpressionMatch number = ignore.match(html, item.capturedEnd());
        if (!number.hasMatch() || (end >= 0 && number.capturedStart() > end)) {
            continue;  // a paragraph of a list without its number
        }
        marked += html.mid(copied, number.capturedStart() - copied);
        marked += QStringLiteral("font-family:%1%2-%3")
                      .arg(QLatin1String(WORD_LIST_MARK), item.captured(2), item.captured(1));
        copied = number.capturedEnd();
    }
    if (copied == 0) {
        return html;
    }
    return marked + html.mid(copied);
}

/// @brief The HTML's style sheets read by CSS: Qt leaves out a style sheet in an HTML comment,
///        as Word writes its styles, and CSS reads it without the comment's marks. The style
///        sheets of the head (before @p start, the fragment's start) are taken out of the HTML
///        into @p head.
QString withReadStyleSheets(const QString& html, qsizetype start, QString& head)
{
    static const QRegularExpression styleSheet(
        QStringLiteral("(<style\\b[^>]*>)(.*?)(</style\\s*>)"),
        QRegularExpression::CaseInsensitiveOption |
            QRegularExpression::DotMatchesEverythingOption);
    QString read;
    qsizetype copied = 0;
    for (auto it = styleSheet.globalMatch(html); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        QString sheet = match.captured(2);
        sheet.remove(QStringLiteral("<!--"));
        sheet.remove(QStringLiteral("-->"));
        sheet = match.captured(1) + sheet + match.captured(3);
        read += html.mid(copied, match.capturedStart() - copied);
        if (match.capturedStart() < start) {
            head += sheet;
        } else {
            read += sheet;
        }
        copied = match.capturedEnd();
    }
    return read + html.mid(copied);
}

/// @brief The mark of a note's number in the HTML read (NOTE_MARK, the note's index,
///        NOTE_MARK): Qt's reading keeps it as text, the KML gets the note in its place
constexpr char16_t NOTE_MARK = 0xE000;

/// @brief The end of the <div> whose start tag ends at @p from: after its end tag, with the
///        <div> elements in it counted; the end of @p html without one
qsizetype divEnd(const QString& html, qsizetype from)
{
    static const QRegularExpression tags(QStringLiteral("<(/?)div\\b[^>]*>"),
                                         QRegularExpression::CaseInsensitiveOption);
    int depth = 1;
    for (auto it = tags.globalMatch(html, from); it.hasNext();) {
        const QRegularExpressionMatch tag = it.next();
        depth += tag.captured(1).isEmpty() ? 1 : -1;
        if (depth == 0) {
            return tag.capturedEnd();
        }
    }
    return html.size();
}

/// @brief The end of the link whose start tag ends at @p from: after its end tag; -1 without
///        one before the next link (a link holds no link)
qsizetype linkEnd(const QString& html, qsizetype from)
{
    static const QRegularExpression tag(QStringLiteral("<(/?)a\\b[^>]*>"),
                                        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = tag.match(html, from);
    return match.hasMatch() && !match.captured(1).isEmpty() ? match.capturedEnd() : -1;
}

/// @brief The link of a note's number: LibreOffice's (class sdfootnoteanc, sdendnoteanc in
///        the text, sdfootnotesym, sdendnotesym in the note) and Word's (mso-footnote-id,
///        mso-endnote-id); the key of its note in the first group (sdfootnote1, ftn1)
const QRegularExpression& noteLinkPattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("<a\\b(?=[^>]*(?:\\bclass\\s*=\\s*[\"']?sd(?:foot|end)note(?:anc|sym)\\b|"
                       "mso-(?:foot|end)note-id))[^>]*?(?:href\\s*=\\s*[\"']?#(sd(?:foot|end)"
                       "note\\d+)(?:anc|sym)|mso-(?:foot|end)note-id\\s*:\\s*((?:ftn|edn)\\d+))"
                       "[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

/// @brief The note's key of a match of noteLinkPattern()
QString noteKeyOf(const QRegularExpressionMatch& link)
{
    return (link.captured(1).isEmpty() ? link.captured(2) : link.captured(1)).toLower();
}

/// @brief A note's text without the link of its number
QString withoutNumberLink(const QString& bodyHtml)
{
    QString body = bodyHtml;
    const QRegularExpressionMatch link = noteLinkPattern().match(body);
    const qsizetype linkStop = link.hasMatch() ? linkEnd(body, link.capturedEnd()) : -1;
    if (linkStop >= 0) {
        body.remove(link.capturedStart(), linkStop - link.capturedStart());
    }
    return body;
}

/// @brief The part of a paragraph's text without the spaces at its ends: its start and end
std::pair<qsizetype, qsizetype> withoutEndSpaces(const QString& text)
{
    qsizetype from = 0;
    qsizetype to = text.size();
    while (from < to && text.at(from) == u' ') {
        ++from;
    }
    while (to > from && text.at(to - 1) == u' ') {
        --to;
    }
    return {from, to};
}

/// @brief The format of a note's text from the HTML read: its emphasis, and a link the
///        program opens (a link's underline is its look)
QTextCharFormat pastedNoteFormat(const QTextCharFormat& source)
{
    QTextCharFormat format = noteFormatOf(source);
    if (source.isAnchor()) {
        format.setFontUnderline(false);
        setLinkAddress(format, isOpenableLinkAddress(source.anchorHref())
                                   ? source.anchorHref().trimmed()
                                   : QString());
    }
    return format;
}

/// @brief Insert a @p part of a paragraph of a note's text (its start and end) at @p cursor, with
///        their formats (in PasteMode::Text only the characters)
void insertNoteText(QTextCursor& cursor, const QTextBlock& block,
                    std::pair<qsizetype, qsizetype> part, PasteMode mode)
{
    const QString text = block.text();
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const auto offset = static_cast<qsizetype>(fragment.position() - block.position());
        const qsizetype start = std::max(offset, part.first);
        const qsizetype end = std::min(offset + fragment.length(), part.second);
        if (start < end) {
            cursor.insertText(text.mid(start, end - start),
                              mode == PasteMode::Text ? QTextCharFormat()
                                                      : pastedNoteFormat(fragment.charFormat()));
        }
    }
}

/// @brief The text of a note of the HTML read: its paragraphs with their emphasis and links
///        (in PasteMode::Text only its characters), without the link of its number and the
///        spaces at the ends of the paragraphs
QString pastedNoteContent(const QString& bodyHtml, PasteMode mode)
{
    ResourcelessDocument document;
    document.setUndoRedoEnabled(false);
    document.setHtml(withoutNumberLink(bodyHtml));

    // Its paragraphs without the empty ones before them
    QTextDocument kept;
    QTextCursor cursor(&kept);
    bool started = false;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        const std::pair<qsizetype, qsizetype> part = withoutEndSpaces(block.text());
        if (!started && part.first == part.second) {
            continue;
        }
        if (started) {
            cursor.insertBlock();
        }
        started = true;
        insertNoteText(cursor, block, part, mode);
    }
    return noteContentOf(kept);
}

/// @brief The notes of HTML of Word or LibreOffice: their texts, Word's lists of them and
///        their numbers in the text (takeHtmlNotes())
class HtmlNotes {
public:
    /// @brief Find the notes of @p html
    explicit HtmlNotes(QString html)
        : m_html(std::move(html))
    {
        findBodies();
        if (!m_bodies.empty()) {
            findLists();
            findNumbers();
        }
    }

    /// @brief Take the texts of the numbers found out of @p html (the HTML found in), each
    ///        number marked: the notes of the marks
    std::vector<PastedNote> takeFrom(QString& html, PasteMode mode) const;

private:
    /// @brief The text of a note: its key, its <div> and what the <div> holds
    struct Body {
        QString key;          ///< sdfootnote1, ftn1...
        qsizetype start = 0;  ///< Of its <div>
        qsizetype end = 0;    ///< After its <div>
        QString html;         ///< Inside its <div>
    };

    /// @brief A number in the text: the link to a note's text, with its end
    struct Number {
        qsizetype start = 0;
        qsizetype end = 0;
        size_t body = 0;  ///< Its note's text
    };

    /// @brief A part of the HTML: its start and end
    using Range = std::pair<qsizetype, qsizetype>;

    void findBodies();
    void findLists();
    void findNumbers();
    [[nodiscard]] bool inNotesPart(qsizetype position) const;
    [[nodiscard]] bool notesPartIn(qsizetype from, qsizetype to) const;
    [[nodiscard]] bool allNumbered(const Range& list) const;
    [[nodiscard]] std::vector<Range> takenParts() const;
    [[nodiscard]] PastedNote noteOf(const Number& number, PasteMode mode) const;

    QString m_html;
    std::vector<Body> m_bodies;
    QHash<QString, size_t> m_bodyOf;  ///< Of each key
    std::vector<Range> m_notesParts;  ///< The bodies and the lists
    std::vector<Range> m_lists;       ///< Word's lists of the texts
    std::vector<Number> m_numbers;
    std::vector<bool> m_numbered;  ///< Of each body: a number of it was found
};

void HtmlNotes::findBodies()
{
    static const QRegularExpression bodyPattern(
        QStringLiteral("<div\\b(?=[^>]*(?:\\bid\\s*=\\s*[\"']?(sd(?:foot|end)note\\d+)[\"'\\s>]|"
                       "mso-element\\s*:\\s*(?:foot|end)note(?![-\\w])))[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression wordId(
        QStringLiteral("\\bid\\s*=\\s*[\"']?((?:ftn|edn)\\d+)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    for (auto it = bodyPattern.globalMatch(m_html); it.hasNext();) {
        const QRegularExpressionMatch body = it.next();
        QString key = body.captured(1).toLower();
        if (key.isEmpty()) {
            key = wordId.match(body.captured()).captured(1).toLower();
        }
        const qsizetype end = divEnd(m_html, body.capturedEnd());
        if (key.isEmpty() || m_bodyOf.contains(key)) {
            continue;
        }
        const qsizetype endTag = std::max<qsizetype>(m_html.lastIndexOf(QLatin1Char('<'), end - 1),
                                                     body.capturedEnd());
        m_bodyOf.insert(key, m_bodies.size());
        m_bodies.push_back(
            {.key = key,
             .start = body.capturedStart(),
             .end = end,
             .html = m_html.mid(body.capturedEnd(), endTag - body.capturedEnd())});
        m_notesParts.emplace_back(body.capturedStart(), end);
    }
}

void HtmlNotes::findLists()
{
    static const QRegularExpression listPattern(
        QStringLiteral("<div\\b[^>]*mso-element\\s*:\\s*(?:foot|end)note-list\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    for (auto it = listPattern.globalMatch(m_html); it.hasNext();) {
        const QRegularExpressionMatch list = it.next();
        m_lists.emplace_back(list.capturedStart(), divEnd(m_html, list.capturedEnd()));
        m_notesParts.push_back(m_lists.back());
    }
}

void HtmlNotes::findNumbers()
{
    m_numbered.assign(m_bodies.size(), false);
    for (auto it = noteLinkPattern().globalMatch(m_html); it.hasNext();) {
        const QRegularExpressionMatch link = it.next();
        const auto body = m_bodyOf.constFind(noteKeyOf(link));
        if (body == m_bodyOf.cend() || inNotesPart(link.capturedStart()) ||
            (!m_numbers.empty() && link.capturedStart() < m_numbers.back().end)) {
            continue;
        }
        const qsizetype end = linkEnd(m_html, link.capturedEnd());
        if (end < 0 || notesPartIn(link.capturedStart(), end)) {
            continue;  // no end of it, or one after a note's text
        }
        m_numbers.push_back({.start = link.capturedStart(), .end = end, .body = *body});
        m_numbered[*body] = true;
    }
}

/// @brief Whether a position of the HTML is in a note's text or in Word's list of them
bool HtmlNotes::inNotesPart(qsizetype position) const
{
    return std::ranges::any_of(m_notesParts, [position](const Range& part) {
        return position >= part.first && position < part.second;
    });
}

/// @brief Whether a note's text or Word's list of them starts in [from, to)
bool HtmlNotes::notesPartIn(qsizetype from, qsizetype to) const
{
    return std::ranges::any_of(m_notesParts, [from, to](const Range& part) {
        return part.first >= from && part.first < to;
    });
}

/// @brief Whether the texts of the notes in a list of Word's all have their numbers
bool HtmlNotes::allNumbered(const Range& list) const
{
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        const qsizetype start = m_bodies[i].start;
        if (!m_numbered[i] && start >= list.first && start < list.second) {
            return false;
        }
    }
    return true;
}

/// @brief What is taken out: the texts of the numbers found, and a list of Word's whose texts
///        all are, in their order
std::vector<HtmlNotes::Range> HtmlNotes::takenParts() const
{
    std::vector<Range> taken;
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        if (m_numbered[i]) {
            taken.emplace_back(m_bodies[i].start, m_bodies[i].end);
        }
    }
    for (const Range& list : m_lists) {
        if (allNumbered(list)) {
            taken.push_back(list);
        }
    }
    std::ranges::sort(taken);
    return taken;
}

/// @brief The note of a number: its kind, its number as the HTML shows it and its text
PastedNote HtmlNotes::noteOf(const Number& number, PasteMode mode) const
{
    static const QRegularExpression tag(QStringLiteral("<[^>]*>"));
    const Body& body = m_bodies[number.body];
    const bool endnote = body.key.contains(QLatin1String("end")) ||
                         body.key.startsWith(QLatin1String("edn"));
    return {.kind = endnote ? NoteKind::Endnote : NoteKind::Footnote,
            .number = m_html.mid(number.start, number.end - number.start)
                          .remove(tag)
                          .remove(QLatin1Char('['))
                          .remove(QLatin1Char(']'))
                          .simplified(),
            .content = pastedNoteContent(body.html, mode)};
}

std::vector<PastedNote> HtmlNotes::takeFrom(QString& html, PasteMode mode) const
{
    std::vector<PastedNote> notes;
    QString kept;
    qsizetype copied = 0;
    auto number = m_numbers.cbegin();
    // The HTML up to a position, with a mark in place of each number in it
    const auto keep = [&](qsizetype until) {
        for (; number != m_numbers.cend() && number->start < until; ++number) {
            if (number->start < copied) {
                continue;
            }
            kept += m_html.mid(copied, number->start - copied);
            kept += QChar(NOTE_MARK) + QString::number(notes.size()) + QChar(NOTE_MARK);
            notes.push_back(noteOf(*number, mode));
            copied = number->end;
        }
        kept += m_html.mid(copied, until - copied);
        copied = until;
    };
    for (const auto& [start, end] : takenParts()) {
        if (start >= copied) {
            keep(start);
        }
        copied = std::max(copied, end);
    }
    keep(m_html.size());
    html = kept;
    return notes;
}

/// @brief What the text has in place of a note's number: the note (in PasteMode::Text its
///        number)
/// @param ids The ids of the notes placed before it
QString placedNote(const PastedNote& note, PasteMode mode, QSet<QString>& ids)
{
    if (mode == PasteMode::Text) {
        return note.number.toHtmlEscaped();
    }
    const QString id = newFootnoteId(ids);
    ids.insert(id);
    return noteKml(Footnote{.id = id, .kind = note.kind, .content = note.content});
}

/// @brief The paragraphs of a note's text as text, its number before the first one
QString noteTextParagraphs(const PastedNote& note)
{
    QString paragraphs;
    const QStringList lines = notePlainText(note.content).split(QLatin1Char('\n'));
    for (qsizetype line = 0; line < lines.size(); ++line) {
        const QString text =
            line == 0 ? note.number + QLatin1Char(' ') + lines[line] : lines[line];
        paragraphs += QStringLiteral("<p>") + text.toHtmlEscaped() + QStringLiteral("</p>");
    }
    return paragraphs;
}

/// @brief The KML of text pasted with the texts of its notes after it, the footnotes first,
///        each after its number (PasteMode::Text)
/// @param placed The notes whose numbers the text has
QString withNoteTexts(const QString& kml, const std::vector<PastedNote>& notes,
                      const std::vector<size_t>& placed)
{
    QString texts;
    for (const NoteKind kind : {NoteKind::Footnote, NoteKind::Endnote}) {
        for (const size_t index : placed) {
            if (notes[index].kind == kind) {
                texts += noteTextParagraphs(notes[index]);
            }
        }
    }
    const QString end = QStringLiteral("</kml>");
    if (kml.endsWith(end)) {
        return kml.left(kml.size() - end.size()) + texts + end;
    }
    return QStringLiteral("<kml>") + texts + end;
}

}  // namespace

QString withMarks(const QString& html, bool styleSheets)
{
    const QString marks =
        QStringLiteral("<style>blockquote, blockquote *, .MsoQuote, .MsoIntenseQuote "
                       "{-qt-block-indent: %1} br[style*=\"page-break-before:always\"], "
                       "br[style*=\"page-break-before: always\"] {font-family: %2}</style>")
            .arg(QUOTE_MARK)
            .arg(QLatin1String(PAGE_BREAK_MARK));
    // Of HTML with <!--StartFragment--> (Word, the browsers on Windows) Qt reads only what
    // follows it, up to <!--EndFragment-->: a style sheet of the head goes after its start
    const QString fragmentStart = QStringLiteral("<!--StartFragment-->");
    QString marked = withWordListMarks(html);
    QString sheets;
    if (styleSheets) {
        marked = withReadStyleSheets(marked, marked.indexOf(fragmentStart), sheets);
    }
    const qsizetype start = marked.indexOf(fragmentStart);
    if (start < 0) {
        return sheets + marks + marked;
    }
    marked.insert(start + fragmentStart.size(), sheets + marks);
    return marked;
}

std::vector<PastedNote> takeHtmlNotes(QString& html, PasteMode mode)
{
    const HtmlNotes notes(html);
    return notes.takeFrom(html, mode);
}

QString withPastedNotes(const QString& kml, const std::vector<PastedNote>& notes, PasteMode mode)
{
    if (notes.empty()) {
        return kml;
    }
    static const QRegularExpression mark(QStringLiteral("\\x{E000}(\\d+)\\x{E000}"));
    QSet<QString> ids;
    QString result;
    qsizetype copied = 0;
    std::vector<size_t> placed;  // the notes whose numbers the text has
    for (auto it = mark.globalMatch(kml); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        bool ok = false;
        const auto index = static_cast<size_t>(match.captured(1).toULongLong(&ok));
        if (!ok || index >= notes.size()) {
            continue;
        }
        result += kml.mid(copied, match.capturedStart() - copied);
        result += placedNote(notes[index], mode, ids);
        placed.push_back(index);
        copied = match.capturedEnd();
    }
    result += kml.mid(copied);
    if (mode != PasteMode::Text) {
        return result;
    }
    return withNoteTexts(result, notes, placed);
}

}  // namespace kalahari::editor::clipboard
