// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_fields.cpp
/// @brief KalahariTextDocumentLayout: captions, cross-references, the list of figures and the
///        fields of the text

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::leadingAbove;
using layout::OBJECT_LINE_OPACITY;
using layout::UNBOUNDED_EXTENT;

namespace {

/// The pages a page field measures the numbers of, the last ones of the text, for the widest
/// (a text of more pages than this has numbers of the longest kind among them)
constexpr int MAX_MEASURED_PAGES = 2000;

/// The widest numbers of the pages kept (by format, font and pages)
constexpr qsizetype MAX_WIDEST_PAGES = 64;

/// What the signatures of the fields put between two fields of a block, and after the text
/// of a cross-reference to a caption the book does not have
constexpr QChar FIELD_SEPARATOR(0x1f);

constexpr QChar BROKEN_FIELD_MARK(0x01);

/// Whether a format is of a character whose number the layout counts: a field, a note's number
bool isNumberedFormat(const QTextFormat& format) {
    return isFieldFormat(format) || isFootnoteFormat(format);
}

/// Whether a block holds a caption's number, a cross-reference or a list of figures, and
/// (unless @p withObjects is false) a note's number or a field of text_fields.h: what they
/// show does not follow the text of their paragraph
bool hasFieldsOrList(const QTextBlock& block, bool withObjects = true) {
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const QTextCharFormat format = fragment.charFormat();
        const bool object = isFootnoteFormat(format) || isTextFieldFormat(format);
        if ((isFieldFormat(format) && !isTextFieldFormat(format)) ||
            textObjectOf(format) == TextObject::FigureList || (withObjects && object)) {
            return true;
        }
    }
    return false;
}

/// What the rows of a list of figures show and where they go, in one text
QString figureListSignature(const std::vector<FigureListRow>& rows) {
    QString signature;
    for (const FigureListRow& row : rows) {
        signature += row.id + FIELD_SEPARATOR + row.elementId + FIELD_SEPARATOR + row.text +
                     QLatin1Char('\n');
    }
    return signature;
}

/// What the blocks outside a change of blocks [first, last] showed before it, by their numbers
/// after it (@p delta: the change in the number of blocks)
QHash<int, QString> signaturesOutside(const std::vector<std::pair<int, QString>>& old, int first,
                                      int last, int delta) {
    QHash<int, QString> outside;
    for (const auto& [number, shown] : old) {
        if (number < first) {
            outside.insert(number, shown);
        } else if (number > last - delta) {
            outside.insert(number + delta, shown);
        }  // else a changed block: laid out anew
    }
    return outside;
}

}  // anonymous namespace

// =============================================================================
// Captions, cross-references and the list of figures
// =============================================================================

void KalahariTextDocumentLayout::setCaptionContext(const CaptionContext& context) {
    if (context == m_captionContext) {
        return;
    }
    m_captionContext = context;
    m_captionNumbersDirty = true;
    if (m_fieldChars.empty()) {
        return;  // nothing in the text shows the numbers: they are counted when asked for
    }
    const std::vector<std::pair<int, QString>> old = m_fieldSignatures;
    refreshFields(0, -1, 0, old);
}

const CaptionNumbers& KalahariTextDocumentLayout::captionNumbers() const {
    if (m_captionNumbersDirty) {
        countFields();
    }
    return m_captionNumbers;
}

bool KalahariTextDocumentLayout::hasFields() const {
    captionNumbers();
    return m_hasFields;
}

// =============================================================================
// Fields of the book, the page, the words and the date
// =============================================================================

void KalahariTextDocumentLayout::setFieldContext(const FieldContext& context) {
    if (context == m_fieldContext) {
        return;
    }
    // Only the time (a text brought to the front): only the dates may show another text
    FieldContext sameTime = context;
    sameTime.now = m_fieldContext.now;
    const bool onlyTime = sameTime == m_fieldContext;
    const std::vector<std::pair<int, QString>> old = m_fieldSignatures;
    m_fieldContext = context;
    if (!onlyTime) {
        m_widestPages.clear();
    }
    if (m_fieldChars.empty() || (onlyTime && !hasTextField(FieldType::Date))) {
        return;  // nothing laid out shows them: the fields get them when they are laid out
    }
    refreshFields(0, -1, 0, old);
}

void KalahariTextDocumentLayout::setFieldWords(int words) {
    words = std::max(0, words);
    if (words == m_fieldWords) {
        return;
    }
    const std::vector<std::pair<int, QString>> old = m_fieldSignatures;
    m_fieldWords = words;
    if (m_fieldChars.empty()) {
        return;
    }
    refreshFields(0, -1, 0, old);
}

bool KalahariTextDocumentLayout::hasTextField(FieldType type) const {
    captionNumbers();
    return std::ranges::any_of(m_fieldChars, [type](const FieldChar& field) {
        const std::optional<TextField> text = textFieldOf(field.format);
        return text && text->type == type;
    });
}

FieldText KalahariTextDocumentLayout::fieldText(int position, const QTextFormat& format) const {
    const std::optional<TextField> field = textFieldOf(format);
    if (!field) {
        return captionNumbers().fieldText(position, format);
    }
    FieldCounts counts;
    counts.words = m_fieldWords;
    if (m_pageFlow.enabled) {
        counts.pages = std::max(1, m_fieldPages);
        if (field->type == FieldType::Page) {
            counts.page = std::max(1, pageOfPosition(position));
        }
    }
    return {.text = textFieldText(*field, m_fieldContext, counts), .broken = false};
}

QString KalahariTextDocumentLayout::sizedFieldText(int position, const QTextFormat& format) const {
    const std::optional<TextField> field = textFieldOf(format);
    if (!field || field->type != FieldType::Page || !m_pageFlow.enabled) {
        return fieldText(position, format).text;
    }
    // The widest of the numbers of the pages, in the field's font (in its format the numbers
    // differ in length: "viii" and "ix")
    const int pages = std::max(1, m_fieldPages);
    const QFont font = fieldFont(position, format);
    const QString key = font.key() + QLatin1Char('\x1f') + field->format + QLatin1Char('\x1f') +
                        QString::number(pages);
    if (const auto known = m_widestPages.constFind(key); known != m_widestPages.cend()) {
        return *known;
    }
    const QFontMetricsF metrics(font);
    QString widest;
    qreal widestWidth = -1.0;
    FieldCounts counts;
    counts.pages = pages;
    for (int page = std::max(1, pages - MAX_MEASURED_PAGES + 1); page <= pages; ++page) {
        counts.page = page;
        const QString text = textFieldText(*field, m_fieldContext, counts);
        if (const qreal width = metrics.horizontalAdvance(text); width > widestWidth) {
            widestWidth = width;
            widest = text;
        }
    }
    if (m_widestPages.size() >= MAX_WIDEST_PAGES) {
        m_widestPages.clear();
    }
    m_widestPages.insert(key, widest);
    return widest;
}

int KalahariTextDocumentLayout::pageOfPosition(int position) const {
    if (!m_pageFlow.enabled || m_pageFlow.pitch <= 0.0) {
        return 0;
    }
    updateBlockPositions();
    const QTextBlock block = document()->findBlock(position);
    const auto number = static_cast<size_t>(block.blockNumber());
    if (!block.isValid() || number >= m_blockYPositions.size()) {
        return 0;
    }
    // The middle of its line: the lines are in the text areas of the pages, i * pitch down
    qreal y = m_blockYPositions[number];
    if (const QTextLayout* layout = block.layout(); layout != nullptr && layout->lineCount() > 0) {
        const QTextLine line = layout->lineForTextPosition(position - block.position());
        const QTextLine shown = line.isValid() ? line : layout->lineAt(0);
        y += shown.y() + (shown.height() / 2);
    }
    return static_cast<int>(std::floor(std::max<qreal>(0.0, y) / m_pageFlow.pitch)) + 1;
}

void KalahariTextDocumentLayout::refreshPageFields() {
    m_pageFieldsQueued = false;
    const int pages = m_pageFlow.enabled ? pageCount() : 0;
    if (pages == m_fieldPages) {
        return;
    }
    const std::vector<std::pair<int, QString>> old = m_fieldSignatures;
    m_fieldPages = pages;
    if (m_fieldChars.empty()) {
        return;
    }
    // The pages field shows the new number, a page field may need the room of a longer one
    refreshFields(0, -1, 0, old);
}

void KalahariTextDocumentLayout::countFields() const {
    m_captionNumbersDirty = false;
    m_fieldChars.clear();
    const QTextDocument& doc = *document();
    int number = 0;
    for (QTextBlock block = doc.begin(); block.isValid(); block = block.next(), ++number) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            addFieldChars(it.fragment(), number);
        }
    }
    m_hasFields = std::ranges::any_of(m_fieldChars, [](const FieldChar& field) {
        return !isFootnoteFormat(field.format);
    });
    m_hasPageFields = std::ranges::any_of(m_fieldChars, [](const FieldChar& field) {
        const std::optional<TextField> text = textFieldOf(field.format);
        return text && isPageField(text->type);
    });
    m_captionNumbers = CaptionNumbers(doc, m_captionContext);
    m_footnoteNumbers = FootnoteNumbers(doc, m_footnoteContext);
}

void KalahariTextDocumentLayout::addFieldChars(const QTextFragment& fragment, int block) const {
    if (!fragment.isValid()) {
        return;
    }
    const QTextCharFormat format = fragment.charFormat();
    if (!isNumberedFormat(format) && textObjectOf(format) != TextObject::FigureList) {
        return;
    }
    // Objects of one format next to each other are one fragment
    const QString text = fragment.text();
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QChar::ObjectReplacementCharacter) {
            m_fieldChars.push_back(
                {.position = fragment.position() + i, .block = block, .format = format});
        }
    }
}

std::vector<std::pair<int, QString>> KalahariTextDocumentLayout::fieldSignatures() const {
    const CaptionNumbers& numbers = captionNumbers();
    std::vector<std::pair<int, QString>> signatures;
    std::optional<QString> list;  // the rows of the list of figures, worked out once
    for (const FieldChar& field : m_fieldChars) {
        QString shown;
        if (textObjectOf(field.format) == TextObject::FigureList) {
            if (!list) {
                list = figureListSignature(numbers.figureList());
            }
            shown = *list;
        } else {
            shown = fieldSignature(field.position, field.format, numbers);
        }
        if (signatures.empty() || signatures.back().first != field.block) {
            signatures.emplace_back(field.block, shown);
        } else {
            signatures.back().second += FIELD_SEPARATOR + shown;
        }
    }
    return signatures;
}

QString KalahariTextDocumentLayout::fieldSignature(int position, const QTextCharFormat& format,
                                                   const CaptionNumbers& numbers) const {
    if (isFootnoteFormat(format)) {
        return m_footnoteNumbers.numberAt(position);
    }
    if (isTextFieldFormat(format)) {
        return sizedFieldText(position, format);
    }
    FieldText text = numbers.fieldText(position, format);
    if (text.broken) {
        text.text += BROKEN_FIELD_MARK;  // drawn on another background
    }
    return text.text;
}

bool KalahariTextDocumentLayout::touchesFields(int from, int charsRemoved, int charsAdded,
                                               const QTextBlock& first,
                                               const QTextBlock& last) const {
    const auto removed = std::ranges::lower_bound(m_fieldChars, from, {}, &FieldChar::position);
    if (removed != m_fieldChars.end() && removed->position < from + charsRemoved) {
        return true;
    }
    // A field's text may follow its paragraph (a caption); a note's number and a field of
    // the book, the page or the date change only with one brought (an object of the new text)
    // or one removed
    bool objectAdded = false;
    const QTextDocument* doc = document();
    for (int position = from; position < from + charsAdded && !objectAdded; ++position) {
        objectAdded = doc->characterAt(position) == QChar::ObjectReplacementCharacter;
    }
    const QTextBlock afterLast = last.next();
    for (QTextBlock block = first; block.isValid() && block != afterLast; block = block.next()) {
        if (hasFieldsOrList(block, objectAdded)) {
            return true;
        }
    }
    return false;
}

void KalahariTextDocumentLayout::shiftFields(int from, int charsRemoved, int charsAdded,
                                             int firstBlock, int oldLastBlock, int blockDelta) {
    // The changed blocks hold no field (the change touched none), at most notes' numbers and
    // fields of text_fields.h, which stay as they are: the fields and the notes after the
    // change move with it
    const int end = from + charsRemoved;
    const int delta = charsAdded - charsRemoved;
    for (FieldChar& field : m_fieldChars) {
        if (field.position >= end) {
            field.position += delta;
            field.block += blockDelta;
        }
    }
    if (!m_captionNumbersDirty) {
        m_captionNumbers.shift(end, delta);
        m_footnoteNumbers.shift(end, delta);
    }
    std::vector<std::pair<int, QString>> shifted;
    shifted.reserve(m_fieldSignatures.size());
    for (auto& [number, shown] : m_fieldSignatures) {
        if (number < firstBlock || (blockDelta == 0 && number <= oldLastBlock)) {
            shifted.emplace_back(number, std::move(shown));  // its notes show the same numbers
        } else if (number > oldLastBlock) {
            shifted.emplace_back(number + blockDelta, std::move(shown));
        }
    }
    m_fieldSignatures = std::move(shifted);
}

void KalahariTextDocumentLayout::refreshFields(int first, int last, int delta,
                                               const std::vector<std::pair<int, QString>>& old) {
    const QHash<int, QString> before = signaturesOutside(old, first, last, delta);
    m_fieldSignatures = fieldSignatures();

    // The laid out ones that show something else: their fields are as wide as their new
    // text, a list of figures as high as its new rows
    int firstMoved = -1;
    for (const auto& [number, shown] : m_fieldSignatures) {
        const auto was = before.constFind(number);
        const bool sameText = was != before.cend() && *was == shown;
        if ((number >= first && number <= last) || sameText || !isLaidOut(number)) {
            continue;  // a changed block is laid out anew, one not laid out yet when shown
        }
        if (refreshFieldBlock(number) && firstMoved < 0) {
            firstMoved = number;
        }
    }
    // With page flow the notes at the bottom of the pages are placed again with the positions
    if (refreshEndnotes() && m_pageFlow.enabled) {
        m_positionsDirty = true;
        firstMoved = std::max(firstMoved, 0);
    }
    if (firstMoved >= 0) {
        emit blockGeometryChanged(firstMoved);
        notifyGeometryChanged(firstMoved, UNBOUNDED_EXTENT);
    }
}

bool KalahariTextDocumentLayout::refreshFieldBlock(int number) {
    const QTextBlock block = document()->findBlockByNumber(number);
    if (!block.isValid()) {
        return false;
    }
    const bool moved = layOutBlock(number, block);
    if (moved) {
        m_positionsDirty = true;
    }
    // Its notes show their new numbers under it too (a table's under its last block)
    if (hasNotes(block)) {
        const QTextTable* table = tableOf(block);
        const int roomBlock = table != nullptr
                                  ? document()->findBlock(table->lastPosition()).blockNumber()
                                  : number;
        updateSpaceBelow(roomBlock, roomBlock);
    }
    emit blocksLaidOut(number, 1);
    emit update(QRectF(0, blockY(number), UNBOUNDED_EXTENT, blockHeight(number)));
    return moved;
}

bool KalahariTextDocumentLayout::refreshEndnotes() {
    const bool notesBelow = !m_blockNotesBelow.empty() && m_blockNotesBelow.back() > 0.0;
    if (m_footnoteNumbers.notes().empty() && m_footnoteContext.otherEndnotes.empty() &&
        !notesBelow) {
        return false;
    }
    updateSpaceBelow(document()->blockCount() - 1);
    return true;
}

QFont KalahariTextDocumentLayout::paragraphFont(const QTextBlock& block) const {
    return fieldFont(block.position(), block.charFormat());
}

QFont KalahariTextDocumentLayout::fieldFont(int position, const QTextFormat& format) const {
    QTextCharFormat merged;
    merged.setFont(document()->defaultFont());
    if (const QTextBlock block = document()->findBlock(position); block.isValid()) {
        merged.merge(blockMetrics(block).charFormat);
    }
    merged.merge(format.toCharFormat());
    return merged.font();
}

const KalahariTextDocumentLayout::FigureListPlacement&
KalahariTextDocumentLayout::figureListPlacement() const {
    std::vector<FigureListRow> rows = captionNumbers().figureList();
    const QString signature = figureListSignature(rows);
    const qreal documentWidth = document()->textWidth();
    const qreal width = documentWidth > 0 ? documentWidth : UNWRAPPED_LINE_WIDTH;
    const QFont font = document()->defaultFont();
    const qreal lineHeight = m_estimatedLineHeight;
    const qreal spacing = paragraphSpacing();
    if (m_figureList && m_figureList->signature == signature && m_figureList->width == width &&
        m_figureList->font == font && m_figureList->lineHeight == lineHeight &&
        m_figureList->spacing == spacing) {
        return *m_figureList;
    }

    auto placement = std::make_unique<FigureListPlacement>();
    placement->signature = signature;
    placement->width = width;
    placement->font = font;
    placement->lineHeight = lineHeight;
    placement->spacing = spacing;
    if (rows.empty()) {
        //: The list of figures of a book without captions (Insert > List of Figures). In
        //: Polish: Książka nie ma jeszcze podpisów z numerami
        rows.push_back({.id = QString(),
                        .text = tr("The book has no numbered captions yet"),
                        .numberStart = 0,
                        .numberLength = 0,
                        .elementId = QString()});
        placement->noCaptions = true;
    }

    // Each row wrapped on the width in the document font, its lines as far apart as the lines
    // of Normal; the rows as far apart as its paragraphs
    qreal y = 0.0;
    for (FigureListRow& row : rows) {
        FigureListPlacement::Row placed;
        placed.text = std::make_unique<QTextLayout>(row.text, font);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        option.setUseDesignMetrics(true);
        placed.text->setTextOption(option);
        placed.text->setCacheEnabled(true);
        placed.text->beginLayout();
        qreal lines = 0.0;
        for (QTextLine line = placed.text->createLine(); line.isValid();
             line = placed.text->createLine()) {
            line.setLineWidth(width);
            line.setPosition(QPointF(
                0.0, lines + leadingAbove(std::max<qreal>(0.0, lineHeight - line.height()))));
            lines += lineHeight;
        }
        placed.text->endLayout();
        placed.height = std::max(lineHeight, lines);
        placed.row = std::move(row);
        if (!placement->rows.empty()) {
            y += spacing;
        }
        placed.top = y;
        y += placed.height;
        placement->rows.push_back(std::move(placed));
    }
    placement->height = std::max(lineHeight, y);
    m_figureList = std::move(placement);
    return *m_figureList;
}

std::vector<qreal> KalahariTextDocumentLayout::figureListTops(qreal start) const {
    const FigureListPlacement& placement = figureListPlacement();
    std::vector<qreal> tops;
    tops.reserve(placement.rows.size());
    if (!m_pageFlow.enabled || start < 0) {
        for (const FigureListPlacement::Row& row : placement.rows) {
            tops.push_back(row.top);
        }
        return tops;
    }
    // On the pages its rows go on as the lines of a paragraph: one that would cross the end
    // of a page's text starts the next page, without the spacing above it
    qreal y = start;
    for (size_t i = 0; i < placement.rows.size(); ++i) {
        const qreal height = placement.rows[i].height;
        const qreal top = flowLineTop(i == 0 ? y : y + placement.spacing, height);
        tops.push_back(top - start);
        y = top + height;
    }
    return tops;
}

qreal KalahariTextDocumentLayout::figureListStart(int position) const {
    // The top of the list's line in the document, as the pages placed it last
    const QTextBlock block = document()->findBlock(position);
    const QTextLayout* layout = block.layout();
    const auto number = static_cast<size_t>(block.blockNumber());
    if (!m_pageFlow.enabled || m_positionsDirty || layout == nullptr || layout->lineCount() == 0 ||
        number >= m_blockYPositions.size()) {
        return -1.0;
    }
    return m_blockYPositions[number] + layout->lineAt(0).y();
}

void KalahariTextDocumentLayout::drawFigureList(QPainter* painter, const QRectF& rect,
                                                int position) const {
    const FigureListPlacement& placement = figureListPlacement();
    const std::vector<qreal> tops = figureListTops(figureListStart(position));
    // In the color of the text (the painter's pen); the note of a book without captions
    // fainter, as the labels of the objects
    QColor color = painter->pen().color();
    if (placement.noCaptions) {
        color.setAlphaF(color.alphaF() * OBJECT_LINE_OPACITY);
    }
    const QRectF clip = painter->hasClipping() ? painter->clipBoundingRect() : QRectF();
    painter->save();
    painter->setPen(color);
    for (size_t i = 0; i < placement.rows.size() && i < tops.size(); ++i) {
        const FigureListPlacement::Row& row = placement.rows[i];
        const QRectF rowRect(rect.left(), rect.top() + tops[i], rect.width(), row.height);
        if (!clip.isNull() && !clip.intersects(rowRect)) {
            continue;
        }
        row.text->draw(painter, rowRect.topLeft());
    }
    painter->restore();
}

std::optional<QRectF> KalahariTextDocumentLayout::figureListRect(int position) const {
    const QTextBlock block = document()->findBlock(position);
    const QTextLayout* layout = block.layout();
    if (!block.isValid() || layout == nullptr || layout->lineCount() == 0) {
        return std::nullopt;
    }
    const int offset = position - block.position();
    bool isList = false;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (fragment.isValid() && fragment.position() <= position &&
            position < fragment.position() + fragment.length()) {
            isList = textObjectOf(fragment.charFormat()) == TextObject::FigureList &&
                     block.text().at(offset) == QChar::ObjectReplacementCharacter;
            break;
        }
    }
    if (!isList) {
        return std::nullopt;
    }
    const QTextLine line = layout->lineForTextPosition(offset);
    if (!line.isValid()) {
        return std::nullopt;
    }
    // Qt draws an object from its line's baseline up (QTextLine::draw())
    const qreal left = line.cursorToX(offset);
    const qreal right = line.cursorToX(offset + 1);
    const qreal height = figureListPlacement().height;
    const qreal baseline = line.y() + line.ascent();
    return QRectF(std::min(left, right), baseline - height, std::abs(right - left), height);
}

std::optional<FigureListRow> KalahariTextDocumentLayout::figureListRowAt(int position,
                                                                       const QPointF& point) const {
    const std::optional<QRectF> rect = figureListRect(position);
    if (!rect || point.x() < rect->left() || point.x() >= rect->right() || point.y() < rect->top()) {
        return std::nullopt;  // on the pages the rows go on below its line
    }
    const FigureListPlacement& placement = figureListPlacement();
    if (placement.noCaptions) {
        return std::nullopt;
    }
    const qreal y = point.y() - rect->top();
    const std::vector<qreal> tops = figureListTops(figureListStart(position));
    for (size_t i = 0; i < placement.rows.size() && i < tops.size(); ++i) {
        if (y >= tops[i] && y < tops[i] + placement.rows[i].height) {
            return placement.rows[i].row;
        }
    }
    return std::nullopt;
}

}  // namespace kalahari::editor
