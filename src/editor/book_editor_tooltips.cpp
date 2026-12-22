// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_tooltips.cpp
/// @brief BookEditor: the tooltips of the text – an annotation's card or mark, the mark beside
///        a paragraph, a field, a note's number, a link

#include "kalahari/editor/editor_types.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>

#include <QHelpEvent>
#include <QPointF>
#include <QStringList>
#include <QToolTip>

#include <optional>

namespace kalahari::editor {

namespace {

/// @brief The longest text of an annotation, a note or the address of a link a tooltip shows
constexpr qsizetype MARK_TOOLTIP_LENGTH = 600;

/// @brief A text cut to what a tooltip shows of it
QString shortened(QString text) {
    if (text.size() > MARK_TOOLTIP_LENGTH) {
        text = text.left(MARK_TOOLTIP_LENGTH) + QStringLiteral("...");
    }
    return text;
}

/// @brief A tooltip of lines of HTML, their spaces and breaks as they are written
QString writtenToolTip(const QString& html) {
    return QStringLiteral("<p style='white-space:pre-wrap'>%1</p>").arg(html);
}

/// @brief The tooltip of an annotation's mark: who made the annotation, in bold, and its text;
///        empty when it has neither
QString annotationMarkToolTip(const AnnotationMark& mark) {
    QStringList lines;
    if (const QString author = mark.author.trimmed(); !author.isEmpty()) {
        lines << QStringLiteral("<b>%1</b>").arg(author.toHtmlEscaped());
    }
    if (!mark.text.trimmed().isEmpty()) {
        lines << shortened(mark.text).toHtmlEscaped();
    }
    return lines.isEmpty() ? QString() : writtenToolTip(lines.join(QStringLiteral("<br>")));
}

/// @brief The tooltip of a link: its address, and how to open it
QString linkToolTip(const TextLink& link) {
    //: %1 is the key held for the click: "Ctrl+" (on macOS "⌘")
    const QString open = BookEditor::tr("%1click to open the link").arg(linkClickKeys());
    return writtenToolTip(QStringLiteral("%1<br><b>%2</b>")
                              .arg(shortened(link.address).toHtmlEscaped(), open.toHtmlEscaped()));
}

}  // namespace

void BookEditor::showToolTip(QHelpEvent& help)
{
    if (const QString tip = toolTipAt(QPointF(help.pos())); !tip.isEmpty()) {
        QToolTip::showText(help.globalPos(), tip, this);
        return;
    }
    QToolTip::hideText();
    help.ignore();
}

QString BookEditor::toolTipAt(const QPointF& point) const
{
    if (QString tip = annotationCardToolTip(point); !tip.isEmpty()) {
        return tip;
    }
    // The mark beside a paragraph: the materials or the cards linked with it, the clippings
    // cut from it
    if (const std::optional<ParagraphMark> marked = paragraphMarkAt(point)) {
        return paragraphMarkToolTip(*marked);
    }
    // A field: what it shows and how it changes
    if (const std::optional<int> field = fieldAt(point)) {
        if (QString tip = fieldToolTip(*field); !tip.isEmpty()) {
            return tip;
        }
    }
    // A note's number: its name and its text, as the frame shows them
    if (noteTextAt(point).isEmpty()) {
        if (const std::optional<NotePlace> note = noteAt(point)) {
            return noteToolTip(note->note);
        }
    }
    if (const std::optional<AnnotationMark> mark =
            m_renderPipeline->annotationMarkDetailsAt(point)) {
        if (QString tip = annotationMarkToolTip(*mark); !tip.isEmpty()) {
            return tip;
        }
    }
    const std::optional<TextLink> link = linkAt(point);
    return link ? linkToolTip(*link) : QString();
}

QString BookEditor::noteToolTip(const Footnote& note) const
{
    const QString content = shortened(notePlainText(note.content).trimmed());
    //: The tooltip of a note's number without its text. In Polish: (bez treści)
    const QString shown = content.isEmpty() ? QStringLiteral("<i>%1</i>").arg(tr("(no text)"))
                                            : content.toHtmlEscaped();
    const QString title = noteTitle(note.kind, noteNumber(note.id)).toHtmlEscaped();
    return writtenToolTip(QStringLiteral("<b>%1</b><br>%2").arg(title, shown));
}

}  // namespace kalahari::editor
