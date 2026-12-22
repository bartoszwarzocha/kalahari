// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_pages_items.cpp
/// @brief The pages of a book: the documents of the items, laid out as the editor lays out a
///        text, and the headings of their texts

#include <kalahari/editor/book_pages.h>

#include "kalahari/editor/detail/book_editor_internal.h"
#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/book_pages_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/text_tables.h>

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace kalahari::editor {

namespace {

/// The share of the column of the page numbers in the width of a table of contents, in percent
constexpr int CONTENTS_NUMBER_PERCENT = 12;

/// The share of the headings in the width of a table of contents, in percent: the rest of it
constexpr int CONTENTS_HEADING_PERCENT = 100 - CONTENTS_NUMBER_PERCENT;

/// The indent of a heading of a table of contents of each level below the first, in points
constexpr double CONTENTS_LEVEL_INDENT = 14.0;

/// What a page number of the table of contents shows before the pages are known: as wide as
/// most numbers, so the table's lines break as they will
constexpr const char* CONTENTS_NUMBER_PLACEHOLDER = "000";

/// @brief A quarter of a turn of a picture (degrees)
constexpr int QUARTER_TURN = 90;

/// @brief The quarter turns of a picture turned by @p degrees, clockwise (0 to 3)
int quarterTurns(int degrees) {
    return (((degrees / QUARTER_TURN) % 4) + 4) % 4;
}

/// @brief Whether the first paragraph with text of a model is a heading: the text keeps its
///        own, without the title of the Navigator (exporting::startsWithHeading())
bool modelStartsWithHeading(const KmlDocumentModel& model, const ParagraphStyleSet& styles) {
    for (size_t i = 0; i < model.paragraphCount(); ++i) {
        if (model.paragraphCell(i) || model.paragraphObject(i) != TextObject::None) {
            return false;
        }
        if (model.paragraphText(i).trimmed().isEmpty()) {
            continue;
        }
        const QString style = model.paragraphStyle(i);
        const QString shown = styles.contains(style) ? style : QString::fromLatin1(NORMAL_STYLE_ID);
        return exporting::headingLevelOfStyle(styles, shown) > 0;
    }
    return false;
}

/// @brief The text of a fragment of a heading as it reads: its fields as they show, its notes
///        and images left out (headingText())
QString fragmentText(const QTextFragment& fragment, const KalahariTextDocumentLayout& layout) {
    QString text;
    const QString characters = fragment.text();
    for (qsizetype i = 0; i < characters.size(); ++i) {
        const QChar ch = characters.at(i);
        if (ch != QChar::ObjectReplacementCharacter) {
            text += ch == QChar::LineSeparator ? QChar(QLatin1Char(' ')) : ch;
            continue;
        }
        const QTextCharFormat format = fragment.charFormat();
        if (captionNumberOf(format) || crossReferenceOf(format)) {
            text += layout.captionNumbers()
                        .fieldText(fragment.position() + static_cast<int>(i), format)
                        .text;
        }
    }
    return text;
}

/// @brief The text of a heading as it reads (exporting::plainTextOf())
QString headingText(const QTextBlock& block, const KalahariTextDocumentLayout& layout) {
    QString text;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        if (it.fragment().isValid()) {
            text += fragmentText(it.fragment(), layout);
        }
    }
    return text.simplified();
}

/// @brief The picture of a spread as turned; null: none, or unreadable
QImage spreadPictureOf(const ExportItem& source, const ImageStore& store) {
    if (source.kind != ExportItemKind::Spread || source.spread.picture.isEmpty()) {
        return {};
    }
    ImageProperties picture;
    picture.source = source.spread.picture;
    picture.rotation = quarterTurns(source.spread.rotation);
    const std::optional<QSize> pixels = store.shownPixelSize(picture);
    return pixels ? store.shownImage(picture, *pixels) : QImage();
}

/// @brief A link as a page shows it: one the program opens stays a link (a PDF makes it
///        clickable), underlined and in @p linkColor unless it has its own color; with
///        @p openable false, or another link, it is text, as on paper
QTextCharFormat shownLinkFormat(QTextCharFormat format, const QString& address, bool openable,
                                const QColor& linkColor) {
    if (!openable || !isOpenableLinkAddress(address)) {
        setLinkAddress(format, QString());
        return format;
    }
    if (!format.hasProperty(QTextFormat::ForegroundBrush)) {
        format.setForeground(linkColor);
    }
    format.setFontUnderline(true);
    return format;
}

/// @brief The links of a document as its pages show them (shownLinkFormat()); the formats
///        change after the fragments are read
void showLinks(QTextDocument& document, bool openable, const QColor& linkColor) {
    struct Link {
        int start = 0;
        int end = 0;
        QTextCharFormat format;
    };
    std::vector<Link> links;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const QString address =
                fragment.isValid() ? linkAddressOf(fragment.charFormat()) : QString();
            if (!address.isEmpty()) {
                links.push_back(Link{
                    .start = fragment.position(), .end = fragment.position() + fragment.length(),
                    .format = shownLinkFormat(fragment.charFormat(), address, openable, linkColor)});
            }
        }
    }
    for (const Link& link : links) {
        QTextCursor range(&document);
        range.setPosition(link.start);
        range.setPosition(link.end, QTextCursor::KeepAnchor);
        range.setCharFormat(link.format);
    }
}

}  // namespace

// =============================================================================
// The documents of the items
// =============================================================================

void BookPages::build(size_t index) {
    Item& item = *m_items[index];
    const ExportItem& source = *item.source;
    const ParagraphStyleSet& styles = m_book.styles;
    setUpDocument(item);
    QTextDocument& document = *item.document;

    // Its title, as a paragraph of its title's style, unless its text starts with a heading
    KmlDocumentModel model;
    if (source.kind == ExportItemKind::Text) {
        model.loadKml(source.kml);  // unreadable KML: the paragraphs read before the error
    } else if (source.kind == ExportItemKind::Contents) {
        model.loadKml(contentsKml());
    }
    setTabGuidesOf(document, model.tabGuides());  // its tabs go to its guides, as in the editor
    // A spread shows no title on its pages: its picture and its caption only
    item.titled = m_book.titleHeadings && !item.spread() && !source.title.trimmed().isEmpty() &&
                  (source.kind != ExportItemKind::Text || !modelStartsWithHeading(model, styles));
    item.picture = spreadPictureOf(source, *m_store);
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    QTextBlockFormat plain;
    plain.setTopMargin(0);
    plain.setBottomMargin(0);
    if (item.titled) {
        QTextBlockFormat title = plain;
        setParagraphStyle(title, exporting::titleStyleOf(source, styles));
        cursor.setBlockFormat(title);
        cursor.insertText(source.title.simplified(), QTextCharFormat());
        if (model.paragraphCount() > 0) {
            cursor.insertBlock(plain, QTextCharFormat());
        }
    }
    item.textStart = cursor.position();
    appendParagraphs(cursor, model);
    cursor.endEditBlock();
    showLinks(document, m_options.links, m_context.colors.link);
}

void BookPages::setUpDocument(Item& item) const {
    // The document laid out as the editor lays out a text: the layout and the pipeline get the
    // font, the width and the page before the content, which is laid out once
    const ExportItem& source = *item.source;
    item.pipeline.reset();
    item.document = std::make_unique<QTextDocument>();
    QTextDocument* document = item.document.get();
    document->setUndoRedoEnabled(false);
    document->setDocumentMargin(0);
    auto* layout = new KalahariTextDocumentLayout(document);
    document->setDocumentLayout(layout);
    item.layout = layout;
    layout->setPrinted(true);
    layout->setParagraphStyles(m_book.styles);
    layout->setImageStore(m_store);
    layout->setSceneBreakLook(m_book.sceneBreak);
    layout->setCaptionContext(source.captions);
    layout->setFootnoteContext(source.footnotes);
    layout->setFieldContext(exportFieldContext(m_book, source));
    item.pipeline = std::make_unique<EditorRenderPipeline>();
    item.pipeline->setTextSource(std::make_unique<QTextDocumentSource>(document));
    item.pipeline->configure(m_context);
    KalahariTextDocumentLayout::NoteColors notes;
    notes.text = m_context.colors.text;
    notes.line = m_book.colors.noteLineColor(EditorColorMode::Light);
    notes.link = m_context.colors.link;
    item.pipeline->setPageDecorator([layout, notes](QPainter* painter, int page) {
        layout->drawPageNotes(painter, page, notes);
    });
}

void BookPages::findHeadings() {
    // The titles of the items and the headings of their texts, in reading order (the
    // writers of DOCX and Markdown take the same)
    m_headings.clear();
    m_headingBlocks.clear();
    for (size_t index = 0; index < m_items.size(); ++index) {
        const Item& item = *m_items[index];
        if (item.contents() || !item.document) {
            continue;
        }
        // A spread's title only when it goes to the table of contents; a spread has no text
        const bool titleHeading = item.spread() ? item.source->inContents &&
                                                      !item.source->title.trimmed().isEmpty()
                                                : item.titled;
        if (titleHeading) {
            addTitleHeading(index);
        }
        if (!item.spread()) {
            addTextHeadings(index);
        }
    }
}

void BookPages::addTitleHeading(size_t index) {
    const ExportItem& source = *m_items[index]->source;
    const ParagraphStyleSet& styles = m_book.styles;
    PageHeading heading;
    heading.level = std::max(
        1, exporting::headingLevelOfStyle(styles, exporting::titleStyleOf(source, styles)));
    heading.text = source.title.simplified();
    m_headings.push_back(heading);
    m_headingBlocks.emplace_back(index, 0);
}

void BookPages::addTextHeadings(size_t index) {
    const Item& item = *m_items[index];
    const ParagraphStyleSet& styles = m_book.styles;
    for (QTextBlock block = item.document->findBlock(item.textStart); block.isValid();
         block = block.next()) {
        if ((item.titled && block.blockNumber() == 0) || tableOf(block) != nullptr ||
            blockObject(block) != TextObject::None || listItemOf(block.blockFormat())) {
            continue;
        }
        const int level =
            exporting::headingLevelOfStyle(styles, exporting::shownStyleOf(styles, block));
        const QString text = level > 0 ? headingText(block, *item.layout) : QString();
        if (!text.isEmpty()) {
            m_headings.push_back(PageHeading{.level = level, .text = text, .place = PagePlace{}});
            m_headingBlocks.emplace_back(index, block.blockNumber());
        }
    }
}

QString BookPages::contentsKml() const {
    // A table without borders: the headings, indented by their levels, their pages on the
    // right (as wide as most numbers until the pages are known)
    if (m_headings.empty()) {
        return {};
    }
    QString kml =
        QStringLiteral("<kml><table borders=\"none\"><col width=\"%1%\"/><col width=\"%2%\"/>")
            .arg(CONTENTS_HEADING_PERCENT)
            .arg(CONTENTS_NUMBER_PERCENT);
    for (size_t i = 0; i < m_headings.size(); ++i) {
        const PageHeading& heading = m_headings[i];
        const int page = i < m_contentsPages.size() ? m_contentsPages[i] : -1;
        const QString number = page >= 0 ? QString::number(page + 1)
                                         : QString::fromLatin1(CONTENTS_NUMBER_PLACEHOLDER);
        const double indent = (std::clamp(heading.level, 1, 3) - 1) * CONTENTS_LEVEL_INDENT;
        kml += QStringLiteral("<tr><td><p indent-first=\"0\" indent-left=\"%1\">").arg(indent) +
               exporting::xmlEscaped(heading.text) +
               QStringLiteral("</p></td><td><p align=\"right\" indent-first=\"0\">") + number +
               QStringLiteral("</p></td></tr>");
    }
    return kml + QStringLiteral("</table></kml>");
}

}  // namespace kalahari::editor
