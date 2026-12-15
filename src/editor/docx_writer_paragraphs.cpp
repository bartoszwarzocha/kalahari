// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_paragraphs.cpp
/// @brief Export to a Word document: the paragraphs of the texts – their properties (style,
///        list, indents, room, tab stops), their runs, links and fields – and the objects of
///        the text (page breaks, rules, scene breaks)

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/block_space.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>

#include <QLatin1String>
#include <QString>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QVariantMap>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace kalahari::editor::exporting::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The properties of a paragraph that starts a page: <w:pageBreakBefore/> after its style,
/// keepNext and keepLines, as the schema orders them
QString withPageBreakBefore(QString properties) {
    properties.remove(QStringLiteral("<w:pageBreakBefore w:val=\"0\"/>"));
    if (properties.contains(QLatin1String("<w:pageBreakBefore/>"))) {
        return properties;
    }
    qsizetype at = 0;
    for (const char* before : {"<w:pStyle", "<w:keepNext", "<w:keepLines"}) {
        if (properties.indexOf(QLatin1String(before), at) == at) {
            at = properties.indexOf(QLatin1String("/>"), at) + 2;
        }
    }
    properties.insert(at, QStringLiteral("<w:pageBreakBefore/>"));
    return properties;
}

/// The tab stops of the text's tab guides (tab_guides.h): Word counts them from the left
/// margin of the text, as the guides are; empty without guides
QString tabStops(const QTextDocument& document) {
    const std::vector<double> guides = tabGuidesOf(document);
    if (guides.empty()) {
        return {};
    }
    QString tabs = QStringLiteral("<w:tabs>");
    for (const double guide : guides) {
        tabs += QStringLiteral("<w:tab w:val=\"left\" w:pos=\"%1\"/>").arg(millimetreTwips(guide));
    }
    return tabs + QStringLiteral("</w:tabs>");
}

/// The room of an image around its paragraph and its caption, and of a table next to the
/// paragraph, over the paragraph's own room or its style's (@p style)
void addBlockSpace(const BlockSpace& space, const QVariantMap& style,
                   ParagraphProperties& properties) {
    const auto styleSpace = [&style](const char* name) {
        return std::max(0.0, style.value(QLatin1String(name)).toDouble());
    };
    if (space.before > 0.0) {
        properties.spaceBefore =
            properties.spaceBefore.value_or(styleSpace("spaceBefore")) + space.before;
    }
    if (space.after > 0.0) {
        properties.spaceAfter =
            properties.spaceAfter.value_or(styleSpace("spaceAfter")) + space.after;
    }
}

}  // namespace

void DocxWriter::appendParagraph(const QString& properties, const QString& content, bool topLevel) {
    QString pPr = properties;
    if (m_pageBreakPending && topLevel) {
        // The page break of the text before it: the paragraph starts a page
        pPr = withPageBreakBefore(pPr);
        m_pageBreakPending = false;
    }
    m_body += QStringLiteral("<w:p><w:pPr>") + pPr;
    if (topLevel) {
        m_lastParagraphProperties = m_body.size();
        m_lastIsParagraph = true;
    }
    m_body += QStringLiteral("</w:pPr>") + content + QStringLiteral("</w:p>");
}

void DocxWriter::writeParagraph(const ExportText& text, size_t item, const QTextBlock& block,
                                double lineWidth, bool topLevel) {
    const ParagraphProperties properties = paragraphProperties(text, item, block, topLevel);
    QString content = paragraphContent(text, block, lineWidth, Part::Document);
    // A heading of the text: a bookmark the table of contents goes to
    if (const QString bookmark =
            m_headingBookmarks.value(qMakePair(static_cast<int>(item), block.blockNumber()));
        !bookmark.isEmpty()) {
        content = bookmarked(bookmark, content);
    }
    appendParagraph(properties.xml(), content, topLevel);
}

ParagraphProperties DocxWriter::paragraphProperties(const ExportText& text, size_t item,
                                                    const QTextBlock& block, bool topLevel) {
    const QTextBlockFormat format = block.blockFormat();
    const QString styleId = shownStyleOf(m_book.styles, block);
    ParagraphProperties properties;
    properties.style = wordStyleOf(styleId);
    ParagraphFormat own = paragraphFormatOf(format);
    if (const std::optional<ListItem> listItem = listItemOf(format)) {
        // The indents of its level, also on the paragraph: a style's indent does not move it;
        // an item without a number at the text of its level
        const ListLevel& level = listItem->levelFormat();
        properties.leftIndent = level.textIndent;
        properties.firstLineIndent = listItem->numbered ? -hangingOf(level) : 0.0;
        if (listItem->numbered) {
            properties.numbering = listNumbering(item, *listItem, text.listNumber(block));
        }
        own.leftIndent.reset();  // the list's indents (as the editor shows the items)
        own.firstLineIndent.reset();
    }
    properties.merge(own);
    if (const Qt::Alignment alignment = ownAlignment(format); alignment.toInt() != 0) {
        properties.alignment = alignmentValue(alignment);
    }
    if (const BlockSpace space = blockSpace(block); !space.isEmpty()) {
        addBlockSpace(space, m_book.styles.shownStyle(styleId).properties, properties);
    }
    // A Tab goes to the guides of the text, as in the editor (not in the cells of a table)
    if (topLevel) {
        properties.tabs = tabStops(text.document());
    }
    return properties;
}

QString DocxWriter::paragraphContent(const ExportText& text, const QTextBlock& block,
                                     double lineWidth, Part part) {
    QString content;
    QString openLink;  // the address of the link open; empty: none
    const auto closeLink = [&content, &openLink]() {
        if (!openLink.isEmpty()) {
            content += QStringLiteral("</w:hyperlink>");
            openLink.clear();
        }
    };
    for (const Piece& piece : piecesOf(block, text)) {
        if (const QString events = commentEvents(text, piece.position, part); !events.isEmpty()) {
            closeLink();
            content += events;
        }
        // A link of the text: Word's link to the address
        if (piece.link != openLink) {
            closeLink();
            if (!piece.link.isEmpty()) {
                content += hyperlinkStart(piece.link, part);
                openLink = piece.link;
            }
        }
        const QString style = openLink.isEmpty() ? QString() : QString(HYPERLINK_STYLE);
        content += pieceContent(piece, block, lineWidth, part, style);
    }
    closeLink();
    return content + commentEvents(text, block.position() + std::max(0, block.length() - 1), part);
}

QString DocxWriter::pieceContent(const Piece& piece, const QTextBlock& block, double lineWidth,
                                 Part part, const QString& style) {
    switch (piece.kind) {
        case Piece::Kind::Text:
            return textRun(piece.text, runProperties(piece.format, style));
        case Piece::Kind::Image:
            // An image alone in its paragraph may have the text flowing around it
            return drawing(piece.image, lineWidth, part, floatingImage(block).has_value(),
                           ownAlignment(block.blockFormat()));
        case Piece::Kind::Field:
            return fieldContent(piece, style);
        case Piece::Kind::Note:
            break;
    }
    // A note has no notes of its own
    return part == Part::Document ? noteReference(piece.note) : QString();
}

QString DocxWriter::fieldContent(const Piece& piece, const QString& style) {
    QString run = textRun(piece.text, runProperties(piece.format, style));
    // A caption's number: the bookmark its cross-references and the list of figures go to
    if (piece.captionNumber && !piece.captionNumber->id.isEmpty() &&
        m_captionIds.contains(piece.captionNumber->id)) {
        return bookmarked(captionBookmark(piece.captionNumber->id), run);
    }
    // A cross-reference outside a link of the text: a link to its caption
    if (piece.reference && piece.reference->link && style.isEmpty() &&
        m_captionIds.contains(piece.reference->target)) {
        return QStringLiteral("<w:hyperlink") +
               attribute("w:anchor", captionBookmark(piece.reference->target)) +
               QStringLiteral(">") + run + QStringLiteral("</w:hyperlink>");
    }
    return run;
}

QString DocxWriter::hyperlinkStart(const QString& address, Part part) {
    const QString id =
        relationshipsOf(part).add(officeRelationship("hyperlink"_L1), address, true);
    return QStringLiteral("<w:hyperlink") + attribute("r:id", id) +
           QStringLiteral(" w:history=\"1\">");
}

void DocxWriter::writeObject(TextObject object, const ExportText& text, bool topLevel) {
    switch (object) {
        case TextObject::PageBreak:
            if (topLevel) {
                m_pageBreakPending = true;
            } else {
                appendParagraph(QString(), PAGE_BREAK_RUN, false);
            }
            return;
        case TextObject::HorizontalRule:
            appendParagraph(QStringLiteral("<w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" "
                                           "w:space=\"1\" w:color=\"auto\"/></w:pBdr>"
                                           "<w:spacing w:before=\"120\" w:after=\"120\"/>") +
                                NO_INDENT,
                            QString(), topLevel);
            return;
        case TextObject::SceneBreak:
            writeSceneBreak(topLevel);
            return;
        case TextObject::FigureList:
            writeFigureList(text, topLevel);
            return;
        case TextObject::None:
            break;
    }
}

void DocxWriter::writeSceneBreak(bool topLevel) {
    if (m_book.sceneBreak == SceneBreakLook::Line) {
        // A short line in the middle of the column
        const double side = m_textWidth * (1.0 - SCENE_BREAK_LINE_SHARE) / 2;
        appendParagraph(QStringLiteral("<w:keepNext/><w:pBdr><w:bottom w:val=\"single\" "
                                       "w:sz=\"6\" w:space=\"1\" w:color=\"auto\"/></w:pBdr>"
                                       "<w:spacing w:before=\"120\" w:after=\"240\"/>"
                                       "<w:ind w:left=\"%1\" w:right=\"%1\" w:firstLine=\"0\"/>")
                            .arg(twips(side)),
                        QString(), topLevel);
        return;
    }
    const QString symbol = sceneBreakText(m_book.sceneBreak);
    appendParagraph(NO_INDENT + QStringLiteral("<w:jc w:val=\"center\"/>"),
                    symbol.isEmpty() ? QString() : textRun(symbol, QString()), topLevel);
}

}  // namespace kalahari::editor::exporting::docx
