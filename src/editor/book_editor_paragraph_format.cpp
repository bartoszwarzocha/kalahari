// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_paragraph_format.cpp
/// @brief BookEditor: paragraph alignment, paragraph styles and the objects of the text

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_lists.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Half points in a point: the lists of sizes of the styles go by half a point
constexpr qreal HALF_POINTS_PER_POINT = 2.0;

/// @brief The id of a style, Normal's for none
QString styleIdOrNormal(const QString& styleId)
{
    return styleId.isEmpty() ? QString::fromLatin1(NORMAL_STYLE_ID) : styleId;
}

/// @brief The paragraphs @p blocks with their formats in the style @p id
std::vector<std::pair<QTextBlock, QTextBlockFormat>> restyled(
    const std::vector<QTextBlock>& blocks, const QString& id)
{
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> formats;
    formats.reserve(blocks.size());
    for (const QTextBlock& block : blocks) {
        QTextBlockFormat format = block.blockFormat();
        setParagraphStyle(format, id);
        formats.emplace_back(block, format);
    }
    return formats;
}

/// @brief Put in @p properties, by the names of the properties of the styles, the paragraph
///        formatting @p format has of its own (paragraph_format.h): lengths in the points of
///        the styles
void putOwnParagraphFormat(QVariantMap& properties, const QTextBlockFormat& format)
{
    const ParagraphFormat own = paragraphFormatOf(format);
    const auto put = [&properties](const char* name, const auto& value) {
        if (value) {
            properties.insert(QLatin1String(name), *value);
        }
    };
    put("leftMargin", own.leftIndent);
    put("rightMargin", own.rightIndent);
    put("firstLineIndent", own.firstLineIndent);
    put("spaceBefore", own.spaceBefore);
    put("spaceAfter", own.spaceAfter);
    if (own.lineSpacing && own.lineSpacing->rule == LineSpacingRule::Multiple) {
        properties.insert(QStringLiteral("lineHeight"), own.lineSpacing->value);
    }
    put("keepWithNext", own.keepWithNext);
    put("keepTogether", own.keepTogether);
    put("pageBreakBefore", own.pageBreakBefore);
    put("widowControl", own.widowControl);
    if (const QString alignment = styleAlignmentName(ownAlignment(format)); !alignment.isEmpty()) {
        properties.insert(QStringLiteral("alignment"), alignment);
    }
}

/// @brief The character formats of the text of a paragraph, objects aside; an empty
///        paragraph has that of its end
QList<QTextCharFormat> textFormatsOf(const QTextBlock& block)
{
    QList<QTextCharFormat> formats;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (fragment.isValid() && textObjectOf(fragment.charFormat()) == TextObject::None) {
            formats.append(fragment.charFormat());
        }
    }
    if (formats.isEmpty()) {
        formats.append(block.charFormat());
    }
    return formats;
}

/// @brief The value @p valueOf gives every format of @p formats, when they all give the same
template <typename ValueOf>
std::optional<QVariant> commonValue(const QList<QTextCharFormat>& formats, const ValueOf& valueOf)
{
    std::optional<QVariant> shared;
    for (const QTextCharFormat& each : formats) {
        const std::optional<QVariant> value = valueOf(each);
        if (!value || (shared && *shared != *value)) {
            return std::nullopt;
        }
        shared = value;
    }
    return shared;
}

/// @brief The font family a character format gives, as a style holds it
std::optional<QVariant> fontFamilyValue(const QTextCharFormat& format)
{
    const QStringList families = format.fontFamilies().toStringList();
    if (!families.isEmpty()) {
        return QVariant(families.constFirst());
    }
    if (format.hasProperty(QTextFormat::FontFamily)) {
        return QVariant(format.stringProperty(QTextFormat::FontFamily));
    }
    return std::nullopt;
}

/// @brief The font size a character format gives, in the points of the styles: its own
///        times @p scale, to half a point, as the lists of sizes have them
std::optional<QVariant> fontSizeValue(const QTextCharFormat& format, qreal scale)
{
    if (!format.hasProperty(QTextFormat::FontPointSize)) {
        return std::nullopt;
    }
    return QVariant(std::round(format.fontPointSize() * scale * HALF_POINTS_PER_POINT) /
                    HALF_POINTS_PER_POINT);
}

/// @brief Whether a character format makes its text bold, as a style holds it
std::optional<QVariant> boldValue(const QTextCharFormat& format)
{
    if (!format.hasProperty(QTextFormat::FontWeight)) {
        return std::nullopt;
    }
    return QVariant(format.fontWeight() > QFont::Normal);
}

/// @brief Whether a character format makes its text italic, as a style holds it
std::optional<QVariant> italicValue(const QTextCharFormat& format)
{
    if (!format.hasProperty(QTextFormat::FontItalic)) {
        return std::nullopt;
    }
    return QVariant(format.fontItalic());
}

/// @brief Whether a character format underlines its text, as a style holds it
std::optional<QVariant> underlineValue(const QTextCharFormat& format)
{
    if (!format.hasProperty(QTextFormat::TextUnderlineStyle) &&
        !format.hasProperty(QTextFormat::FontUnderline)) {
        return std::nullopt;
    }
    return QVariant(format.fontUnderline());
}

/// @brief How many times bigger the sizes in the styles are than in the text: the editor's
///        font of @p editorPoints is Normal's, whose size in the styles is @p normalPoints
///        (none: the default)
qreal styleSizeScale(qreal editorPoints, qreal normalPoints)
{
    if (editorPoints <= 0) {
        return 1.0;
    }
    const qreal normal = normalPoints > 0 ? normalPoints : DEFAULT_NORMAL_POINT_SIZE;
    return normal / editorPoints;
}

/// @brief The properties of the block format and of the character formats of the text that
///        hold what a new style took from its paragraphs
struct TakenProperties {
    QList<int> block;      ///< Of the block format
    QList<int> character;  ///< Of the character formats of the text
};

/// @brief The properties that hold the properties of a style @p taken (by their names in
///        the styles)
TakenProperties takenProperties(const QStringList& taken)
{
    static const QHash<QString, QList<int>> blockProperties = {
        {QStringLiteral("leftMargin"), {PARAGRAPH_LEFT_INDENT_PROPERTY}},
        {QStringLiteral("rightMargin"), {PARAGRAPH_RIGHT_INDENT_PROPERTY}},
        {QStringLiteral("firstLineIndent"), {PARAGRAPH_FIRST_LINE_INDENT_PROPERTY}},
        {QStringLiteral("spaceBefore"), {PARAGRAPH_SPACE_BEFORE_PROPERTY}},
        {QStringLiteral("spaceAfter"), {PARAGRAPH_SPACE_AFTER_PROPERTY}},
        {QStringLiteral("lineHeight"),
         {PARAGRAPH_LINE_SPACING_RULE_PROPERTY, PARAGRAPH_LINE_SPACING_PROPERTY}},
        {QStringLiteral("keepWithNext"), {PARAGRAPH_KEEP_WITH_NEXT_PROPERTY}},
        {QStringLiteral("keepTogether"), {PARAGRAPH_KEEP_TOGETHER_PROPERTY}},
        {QStringLiteral("pageBreakBefore"), {PARAGRAPH_PAGE_BREAK_BEFORE_PROPERTY}},
        {QStringLiteral("widowControl"), {PARAGRAPH_WIDOW_CONTROL_PROPERTY}},
        {QStringLiteral("alignment"), {QTextFormat::BlockAlignment}},
    };
    static const QHash<QString, QList<int>> charProperties = {
        {QStringLiteral("fontFamily"), {QTextFormat::FontFamilies, QTextFormat::FontFamily}},
        {QStringLiteral("fontSize"), {QTextFormat::FontPointSize}},
        {QStringLiteral("bold"), {QTextFormat::FontWeight}},
        {QStringLiteral("italic"), {QTextFormat::FontItalic}},
        {QStringLiteral("underline"),
         {QTextFormat::FontUnderline, QTextFormat::TextUnderlineStyle}},
    };
    TakenProperties properties;
    for (const QString& name : taken) {
        properties.block += blockProperties.value(name);
        properties.character += charProperties.value(name);
    }
    return properties;
}

/// @brief @p format without the properties @p cleared
template <typename Format>
Format withoutProperties(Format format, const QList<int>& cleared)
{
    for (const int property : cleared) {
        format.clearProperty(property);
    }
    return format;
}

}  // namespace

// =============================================================================
// Paragraph Alignment
// =============================================================================

void BookEditor::setAlignLeft()
{
    setParagraphAlignment(Qt::AlignLeft);
}

void BookEditor::setAlignCenter()
{
    setParagraphAlignment(Qt::AlignHCenter);
}

void BookEditor::setAlignRight()
{
    setParagraphAlignment(Qt::AlignRight);
}

void BookEditor::setAlignJustify()
{
    setParagraphAlignment(Qt::AlignJustify);
}

void BookEditor::setParagraphAlignment(Qt::Alignment alignment)
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer) {
        return;
    }

    // Phase 11: Use QTextBlockFormat for paragraph alignment
    int startPara = m_cursorPosition.paragraph;
    int endPara = m_cursorPosition.paragraph;

    if (hasSelection()) {
        const SelectionRange normRange = m_selection.normalized();
        startPara = normRange.start.paragraph;
        endPara = normRange.end.paragraph;
    }

    // All the paragraphs in one undo step. Undoing or redoing it brings back the cursor and
    // selection it was made with: QTextDocument would put the cursor after the last
    // paragraph changed, so the next paragraph's alignment would show.
    QTextCursor cursor(m_textBuffer.get());
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
    for (int i = startPara; i <= endPara; ++i) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(i);
        if (block.isValid()) {
            cursor.setPosition(block.position());
            QTextBlockFormat format = block.blockFormat();
            format.setAlignment(alignment);
            cursor.setBlockFormat(format);
        }
    }
    cursor.endEditBlock();

    // Phase 12.3: Mark pipeline dirty for relayout
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }

    emit contentChanged();
    update();
}


Qt::Alignment BookEditor::currentAlignment() const
{
    if (!m_textBuffer) {
        return DEFAULT_PARAGRAPH_ALIGNMENT;
    }

    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return DEFAULT_PARAGRAPH_ALIGNMENT;
    }
    // A heading is centred by its style
    if (const auto* layout =
            qobject_cast<const KalahariTextDocumentLayout*>(m_textBuffer->documentLayout())) {
        return layout->shownAlignment(block);
    }
    return effectiveAlignment(ownAlignment(block.blockFormat()));
}

// =============================================================================
// Paragraph styles and the objects of the text
// =============================================================================

void BookEditor::setParagraphStyles(const ParagraphStyleSet& styles)
{
    if (styles == m_paragraphStyles) {
        return;
    }
    m_paragraphStyles = styles;
    emit paragraphStylesChanged();
    if (!m_textBuffer) {
        return;
    }
    std::vector<QTextBlock> blocks;  // a style may now be checked or not
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        blocks.push_back(block);
    }
    checkParagraphsAgain(blocks);
    if (auto* layout = qobject_cast<KalahariTextDocumentLayout*>(m_textBuffer->documentLayout())) {
        layout->setParagraphStyles(styles);
    }
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    update();
}

QString BookEditor::currentParagraphStyle() const
{
    if (!m_textBuffer) {
        return QString::fromLatin1(NORMAL_STYLE_ID);
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return QString::fromLatin1(NORMAL_STYLE_ID);
    }
    if (blockObject(block) != TextObject::None) {
        return {};
    }
    return paragraphStyleOf(block.blockFormat());
}

QString BookEditor::selectedParagraphStyle() const
{
    if (!hasSelection()) {
        return currentParagraphStyle();
    }
    if (!m_textBuffer) {
        return QString::fromLatin1(NORMAL_STYLE_ID);
    }
    const SelectionRange range = m_selection.normalized();
    QString common;
    for (QTextBlock block = m_textBuffer->findBlockByNumber(range.start.paragraph);
         block.isValid() && block.blockNumber() <= range.end.paragraph; block = block.next()) {
        if (blockObject(block) != TextObject::None) {
            continue;
        }
        const QString style = paragraphStyleOf(block.blockFormat());
        if (!common.isEmpty() && style != common) {
            return {};
        }
        common = style;
    }
    return common;
}

TextObject BookEditor::currentObject() const
{
    if (!m_textBuffer) {
        return TextObject::None;
    }
    return blockObject(m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph));
}

void BookEditor::applyParagraphStyle(const QString& styleId)
{
    if (refusesChange() || !m_textBuffer) {
        return;
    }

    // The paragraphs of text not in the style yet; nothing to change, no undo step
    const QString id = styleIdOrNormal(styleId);
    const std::vector<QTextBlock> selected = selectedTextBlocks();
    std::vector<QTextBlock> changed;
    std::ranges::copy_if(selected, std::back_inserter(changed), [&id](const QTextBlock& block) {
        return paragraphStyleOf(block.blockFormat()) != id;
    });
    if (changed.empty()) {
        return;
    }

    // One undo step that brings back the cursor and selection it was made with, as the
    // alignment does (setParagraphAlignment())
    setBlockFormats(restyled(changed, id));
    checkParagraphsAgain(changed);  // Code is not checked, the other styles are
}

int BookEditor::replaceParagraphStyle(const QString& from, const QString& to)
{
    const QString source = styleIdOrNormal(from);
    const QString target = styleIdOrNormal(to);
    if (refusesChange() || !m_textBuffer || source == target) {
        return 0;
    }
    std::vector<QTextBlock> changed;
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (blockObject(block) == TextObject::None &&
            paragraphStyleOf(block.blockFormat()) == source) {
            changed.push_back(block);
        }
    }
    if (changed.empty()) {
        return 0;
    }

    // One undo step, as applyParagraphStyle() makes
    setFormats({}, restyled(changed, target));
    checkParagraphsAgain(changed);
    return static_cast<int>(changed.size());
}

QHash<QString, int> BookEditor::paragraphStyleCounts() const
{
    QHash<QString, int> counts;
    if (!m_textBuffer) {
        return counts;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (blockObject(block) == TextObject::None) {
            ++counts[paragraphStyleOf(block.blockFormat())];
        }
    }
    return counts;
}

QVariantMap BookEditor::ownStyleProperties() const
{
    QVariantMap properties;
    if (!m_textBuffer) {
        return properties;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid() || blockObject(block) != TextObject::None) {
        return properties;
    }
    putOwnParagraphFormat(properties, block.blockFormat());

    // The font all of its text has of its own. The size in the text is the editor's (its font
    // is Normal's); in the styles, in the proportion of Normal's size.
    const QList<QTextCharFormat> formats = textFormatsOf(block);
    const qreal scale = styleSizeScale(
        m_appearance.typography.textFont.pointSizeF(),
        m_paragraphStyles.normal().properties.value(QStringLiteral("fontSize")).toDouble());
    const auto give = [&properties, &formats](const char* name, const auto& valueOf) {
        if (const std::optional<QVariant> value = commonValue(formats, valueOf)) {
            properties.insert(QLatin1String(name), *value);
        }
    };
    give("fontFamily", fontFamilyValue);
    give("fontSize", [scale](const QTextCharFormat& each) { return fontSizeValue(each, scale); });
    give("bold", boldValue);
    give("italic", italicValue);
    give("underline", underlineValue);
    return properties;
}

void BookEditor::applyNewParagraphStyle(const QString& styleId, const QStringList& taken)
{
    if (refusesChange() || !m_textBuffer) {
        return;
    }
    const QString id = styleIdOrNormal(styleId);
    const TakenProperties cleared = takenProperties(taken);

    // What changes: the blocks, and the fragments of their text
    std::vector<QTextBlock> changed;
    std::vector<FormatPiece> pieces;
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> formats;
    for (const QTextBlock& block : selectedTextBlocks()) {
        QTextBlockFormat format = withoutProperties(block.blockFormat(), cleared.block);
        setParagraphStyle(format, id);
        const std::vector<FormatPiece> plain = piecesWithout(block, cleared.character);
        pieces.insert(pieces.end(), plain.begin(), plain.end());
        if (!plain.empty() || format != block.blockFormat()) {
            changed.push_back(block);
            formats.emplace_back(block, format);
        }
    }
    if (changed.empty()) {
        return;
    }

    // One undo step that brings back the cursor, as applyParagraphStyle() makes
    setFormats(pieces, formats);
    checkParagraphsAgain(changed);
    ensureCursorVisible();
    emit paragraphModified(m_cursorPosition.paragraph);
}

std::vector<BookEditor::FormatPiece> BookEditor::piecesWithout(const QTextBlock& block,
                                                               const QList<int>& cleared)
{
    std::vector<FormatPiece> pieces;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const QTextCharFormat own = fragment.charFormat();
        if (!fragment.isValid() || textObjectOf(own) != TextObject::None) {
            continue;
        }
        if (const QTextCharFormat plain = withoutProperties(own, cleared); plain != own) {
            pieces.push_back({.from = fragment.position(),
                              .to = fragment.position() + fragment.length(),
                              .format = plain});
        }
    }
    if (block.length() == 1) {
        if (const QTextCharFormat plain = withoutProperties(block.charFormat(), cleared);
            plain != block.charFormat()) {
            pieces.push_back({.from = block.position(),
                              .to = block.position(),
                              .format = plain,
                              .emptyParagraph = true});
        }
    }
    return pieces;
}

void BookEditor::insertTextObject(TextObject object)
{
    if (refusesChange()) {
        return;
    }
    if (object == TextObject::None || isInTable()) {
        return;
    }
    ensureDocument();

    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }

    // The replaced selection and the object: one undo step. At the end of a paragraph the
    // one after the object is in the style Enter would start there.
    cursor.beginEditBlock();
    removeKeepingAnnotations(cursor);
    QTextBlockFormat nextFormat = paragraphBlockFormat();
    setParagraphStyle(nextFormat,
                      m_paragraphStyles.nextStyleOf(paragraphStyleOf(cursor.blockFormat())));
    insertObject(cursor, object, nextFormat);
    cursor.endEditBlock();
    finishEdit(cursor);
}

}  // namespace kalahari::editor
