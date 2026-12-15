// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_styles.cpp
/// @brief KalahariTextDocumentLayout: the metrics of the paragraphs from their styles and
///        formats, the numbers on the margin and the markers of lists

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/detail/layout_notes_internal.h>  // IWYU pragma: keep (NoteBox complete for m_noteBoxes.clear())
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::extraLeading;
using layout::layOutUnwrapped;
using layout::MAX_LINE_SPACING;
using layout::MIN_LINE_SPACING;
using layout::UNBOUNDED_EXTENT;

namespace {

/// Space above and below a scene break, in lines of Normal
constexpr qreal SCENE_BREAK_PADDING = 0.5;

/// Space above and below a page break, in lines of Normal
constexpr qreal PAGE_BREAK_PADDING = 0.25;

/// A number of a style's properties, or @p fallback without it
qreal numberOf(const QVariantMap& properties, const char* name, qreal fallback) {
    const QVariant value = properties.value(QLatin1String(name));
    bool ok = false;
    const qreal number = value.toDouble(&ok);
    return value.isValid() && ok ? number : fallback;
}

/// A flag of a style's properties, or @p fallback without it
bool flagOf(const QVariantMap& properties, const char* name, bool fallback) {
    const QVariant value = properties.value(QLatin1String(name));
    return value.isValid() ? value.toBool() : fallback;
}

/// Whether a style's property is as Normal's
bool asNormal(const QVariantMap& own, const QVariantMap& normal, const char* name) {
    return own.value(QLatin1String(name)) == normal.value(QLatin1String(name));
}

/// The font of a style where it differs from Normal's (Normal is the document font); its
/// points @p ratio times the package's
QTextCharFormat styleFontFormat(const QVariantMap& own, const QVariantMap& normal, qreal ratio) {
    QTextCharFormat format;
    if (!asNormal(own, normal, "fontSize") && numberOf(own, "fontSize", 0.0) > 0) {
        format.setFontPointSize(numberOf(own, "fontSize", 0.0) * ratio);
    }
    if (const bool bold = flagOf(own, "bold", false); bold != flagOf(normal, "bold", false)) {
        format.setFontWeight(bold ? QFont::Bold : QFont::Normal);
    }
    if (const bool italic = flagOf(own, "italic", false); italic != flagOf(normal, "italic", false)) {
        format.setFontItalic(italic);
    }
    if (const bool underline = flagOf(own, "underline", false);
        underline != flagOf(normal, "underline", false)) {
        format.setFontUnderline(underline);
    }
    if (const QString family = own.value(QStringLiteral("fontFamily")).toString();
        !family.isEmpty() && !asNormal(own, normal, "fontFamily")) {
        format.setFontFamilies(QStringList{family});
    }
    return format;
}

/// The space above and below an object's block, in its height
qreal objectPadding(TextObject object) {
    switch (object) {
        case TextObject::SceneBreak: return SCENE_BREAK_PADDING;
        case TextObject::PageBreak: return PAGE_BREAK_PADDING;
        case TextObject::None:
        case TextObject::HorizontalRule:
        case TextObject::FigureList: break;
    }
    return 0.0;
}

/// The style's font over the fragments of a block, but not over what a fragment sets itself
/// (its own size, weight, family...): the document's formats stay as they are. The letter
/// spacing of the text, in points as in KML, goes over it in pixels, as its size does.
struct StyleOverlay {
    QTextCharFormat format;
    QMap<int, QVariant> properties;  ///< format's
    qreal pixelsPerPoint = 1.0;

    /// What goes over a fragment of format @p own (no property: nothing)
    [[nodiscard]] QTextCharFormat over(const QTextCharFormat& own) const {
        const qreal spacing = own.doubleProperty(KmlPropLetterSpacing);
        if (properties.isEmpty() && spacing == 0.0) {
            return {};
        }
        QTextCharFormat shown = format;
        for (auto property = properties.cbegin(); property != properties.cend(); ++property) {
            if (own.hasProperty(property.key())) {
                shown.clearProperty(property.key());
            }
        }
        if (own.hasProperty(QTextFormat::FontFamilies) || own.hasProperty(QTextFormat::FontFamily)) {
            shown.clearProperty(QTextFormat::FontFamilies);
            shown.clearProperty(QTextFormat::FontFamily);
        }
        if (spacing != 0.0) {
            shown.setFontLetterSpacingType(QFont::AbsoluteSpacing);
            shown.setFontLetterSpacing(spacing * pixelsPerPoint);
        }
        return shown;
    }
};

/// Whether a block among [first, last] is a list item
bool hasListItem(const QTextDocument& doc, int first, int last) {
    const QTextBlock afterLast = doc.findBlockByNumber(last).next();
    for (QTextBlock block = doc.findBlockByNumber(first); block.isValid() && block != afterLast;
         block = block.next()) {
        if (isListItem(block.blockFormat())) {
            return true;
        }
    }
    return false;
}

/// The number a block showed as a list item before a change (@p oldNumber: its number
/// then); empty when it showed none, or when that is not known
QString markerBefore(const std::vector<QString>& old, bool oldKnown, int oldNumber) {
    if (!oldKnown || oldNumber < 0 || std::cmp_greater_equal(oldNumber, old.size())) {
        return {};
    }
    return old[static_cast<size_t>(oldNumber)];
}

}  // anonymous namespace

// =============================================================================
// The numbers on the margin
// =============================================================================

MarginCounts KalahariTextDocumentLayout::marginCountsBefore(int blockNumber) const {
    // Counted again only when asked after a change (the numbers are shown): typing, a block
    // laid out. The blocks before the first changed one keep their counts
    const QTextDocument* doc = document();
    const int blockCount = doc->blockCount();
    if (m_marginCountsFrom < blockCount ||
        m_marginCounts.size() != static_cast<size_t>(blockCount) + 1) {
        const int from = std::clamp(m_marginCountsFrom, 0,
                                    std::max(static_cast<int>(m_marginCounts.size()) - 1, 0));
        m_marginCounts.resize(static_cast<size_t>(from) + 1);
        m_marginCounts.reserve(static_cast<size_t>(blockCount) + 1);
        auto index = static_cast<size_t>(from);
        for (QTextBlock block = doc->findBlockByNumber(from); block.isValid();
             block = block.next(), ++index) {
            MarginCounts next = m_marginCounts.back();
            next.lines += marginLines(block, index);
            next.paragraphs += isNumberedParagraph(block) ? 1 : 0;
            m_marginCounts.push_back(next);
        }
        m_marginCountsFrom = std::numeric_limits<int>::max();
    }
    const auto last = static_cast<int>(m_marginCounts.size()) - 1;
    return m_marginCounts[static_cast<size_t>(std::clamp(blockNumber, 0, last))];
}

int KalahariTextDocumentLayout::marginLines(const QTextBlock& block, size_t index) const {
    // Every block shows a line at least (an edited one has none for a moment); the lines of
    // the cells of a table are not counted, as in Word: side by side, their numbers would be
    // drawn over each other
    if (tableOf(block) != nullptr) {
        return 0;
    }
    const QTextLayout* layout = block.layout();
    if (index < m_blockPending.size() && m_blockPending[index] == 0 && layout != nullptr) {
        return std::max(1, layout->lineCount());
    }
    const qreal extent = index < m_blockExtents.size() ? m_blockExtents[index] : block.length();
    return static_cast<int>(estimatedLines(extent, blockMetrics(block)));
}

bool KalahariTextDocumentLayout::isNumberedParagraph(const QTextBlock& block) {
    return blockObject(block) == TextObject::None &&
           headingLevelOf(paragraphStyleOf(block.blockFormat())) == 0 &&
           !block.text().trimmed().isEmpty() && tableOf(block) == nullptr;
}

// =============================================================================
// Paragraph styles and objects
// =============================================================================

void KalahariTextDocumentLayout::setParagraphStyles(const ParagraphStyleSet& styles) {
    if (styles == m_styles) {
        return;
    }
    m_styles = styles;
    clearMetrics();
    restyle();
}

void KalahariTextDocumentLayout::restyle() {
    // A change of the whole document without a change of its text: documentChanged() gives
    // each block the formats of its style, and every block waits for layout. Formats set
    // outside such a change would be announced with the next edit, as a change of every
    // block between the two.
    m_restyling = true;
    document()->markContentsDirty(0, document()->characterCount());
    m_restyling = false;
}

void KalahariTextDocumentLayout::clearMetrics() {
    m_styleMetrics.clear();
    m_objectMetrics.clear();
    m_directMetrics.clear();
    m_spaceMetrics.clear();
    m_noteBoxes.clear();  // laid out in the style Footnote
}

const KalahariTextDocumentLayout::BlockMetrics& KalahariTextDocumentLayout::blockMetrics(
    const QTextBlock& block) const {
    if (const TextObject object = blockObject(block); object != TextObject::None) {
        auto it = m_objectMetrics.find(object);
        if (it == m_objectMetrics.end()) {
            it = m_objectMetrics.emplace(object, objectMetrics(object)).first;
        }
        return it->second;
    }
    const QTextBlockFormat format = block.blockFormat();
    const ParagraphStyle& style = m_styles.shownStyle(paragraphStyleOf(format));
    auto it = m_styleMetrics.find(style.id);
    if (it == m_styleMetrics.end()) {
        it = m_styleMetrics.emplace(style.id, styleMetrics(style)).first;
    }

    // The paragraph's own formatting and its list over the style
    const QString own = paragraphFormatKey(format);
    const bool listItem = isListItem(format);
    QString key = style.id;
    const BlockMetrics* metrics = &it->second;
    if (!own.isEmpty() || listItem) {
        key += QLatin1Char('|') + own;
        if (listItem) {
            key += QStringLiteral("|%1|").arg(format.intProperty(LIST_LEVEL_PROPERTY)) +
                   format.stringProperty(LIST_DEFINITION_PROPERTY);
        }
        auto direct = m_directMetrics.find(key);
        if (direct == m_directMetrics.end()) {
            direct = m_directMetrics
                         .emplace(key, directMetrics(it->second, format,
                                                     listItem ? listItemOf(format) : std::nullopt))
                         .first;
        }
        metrics = &direct->second;
    }

    // The room of an image around its block and its caption, and of a table next to the
    // block, over the paragraph's own
    const BlockSpace space = blockSpace(block);
    if (space.isEmpty()) {
        return *metrics;
    }
    const qreal pixels = packagePixels();
    const qreal before = std::round(space.before * pixels);
    const qreal after = std::round(space.after * pixels);
    key += QStringLiteral("|space|%1|%2").arg(before).arg(after);
    auto spaced = m_spaceMetrics.find(key);
    if (spaced == m_spaceMetrics.end()) {
        BlockMetrics withSpace = *metrics;
        withSpace.spaceBefore += before;
        withSpace.spaceAfter += after;
        spaced = m_spaceMetrics.emplace(key, withSpace).first;
    }
    return spaced->second;
}

qreal KalahariTextDocumentLayout::packagePixels() const {
    const QFont font = document()->defaultFont();
    const qreal fontPoints = font.pointSizeF() > 0 ? font.pointSizeF() : QFontInfo(font).pointSizeF();
    const qreal normalPoints =
        numberOf(m_styles.normal().properties, "fontSize", DEFAULT_NORMAL_POINT_SIZE);
    const qreal ratio = normalPoints > 0 ? fontPoints / normalPoints : 1.0;
    return ratio * QFontMetricsF(font).fontDpi() / POINTS_PER_INCH;
}

KalahariTextDocumentLayout::BlockMetrics KalahariTextDocumentLayout::directMetrics(
    const BlockMetrics& style, const QTextBlockFormat& format,
    const std::optional<ListItem>& item) const {
    // Points of the paragraph's own formatting are shown as the style's points are
    BlockMetrics metrics = style;
    const qreal pixels = packagePixels();
    const auto length = [pixels](qreal points) { return std::round(points * pixels); };
    const ParagraphFormat own = paragraphFormatOf(format);
    if (own.leftIndent) {
        metrics.leftMargin = std::max<qreal>(0.0, length(*own.leftIndent));
    }
    if (own.rightIndent) {
        metrics.rightMargin = std::max<qreal>(0.0, length(*own.rightIndent));
    }
    if (own.firstLineIndent) {
        metrics.firstLineIndent = *own.firstLineIndent * pixels;
    }
    if (own.spaceBefore) {
        metrics.spaceBefore = std::max<qreal>(0.0, length(*own.spaceBefore));
    }
    if (own.spaceAfter) {
        metrics.spaceAfter = std::max<qreal>(0.0, length(*own.spaceAfter));
    }
    if (own.lineSpacing) {
        // A multiple as the style's line height is: in the proportion of Normal's, over the
        // typography's line spacing; exactly so many points; at least so many, else as the
        // style spaces its lines
        metrics.lineSpacingRule = own.lineSpacing->rule;
        if (own.lineSpacing->rule == LineSpacingRule::Multiple) {
            const qreal normalLineHeight = numberOf(m_styles.normal().properties, "lineHeight", 1.0);
            metrics.lineSpacing = std::clamp(
                m_typography.lineSpacing * own.lineSpacing->value /
                    (normalLineHeight > 0 ? normalLineHeight : 1.0),
                MIN_LINE_SPACING, MAX_LINE_SPACING);
            metrics.lineHeight = 0.0;
        } else {
            metrics.lineHeight = std::max<qreal>(1.0, length(own.lineSpacing->value));
        }
    }
    metrics.keepWithNext = own.keepWithNext.value_or(metrics.keepWithNext);
    metrics.keepTogether = own.keepTogether.value_or(metrics.keepTogether);
    metrics.pageBreakBefore = own.pageBreakBefore.value_or(metrics.pageBreakBefore);
    metrics.widowControl = own.widowControl.value_or(metrics.widowControl);

    // A list item: its lines at the text of its level, its first line after the number
    if (item) {
        const ListLevel& level = item->levelFormat();
        metrics.listItem = true;
        metrics.leftMargin = length(level.textIndent);
        metrics.firstLineIndent = 0.0;
        metrics.markerIndent = length(level.markerIndent);
        metrics.markerAlignment = level.alignment;
    }
    metrics.estimatedLineHeight = boxHeightOf(metrics.emptyLineHeight, metrics);
    return metrics;
}

KalahariTextDocumentLayout::BlockMetrics KalahariTextDocumentLayout::styleMetrics(
    const ParagraphStyle& style) const {
    const QVariantMap& own = style.properties;
    const QVariantMap& normal = m_styles.normal().properties;
    const auto fromNormal = [&own, &normal](const char* name) {
        return asNormal(own, normal, name);
    };

    // The package's points are as many times larger in the view as the document font is
    // larger than the package's Normal
    const QFont font = document()->defaultFont();
    const qreal fontPoints = font.pointSizeF() > 0 ? font.pointSizeF() : QFontInfo(font).pointSizeF();
    const qreal normalPoints = numberOf(normal, "fontSize", DEFAULT_NORMAL_POINT_SIZE);
    const qreal ratio = normalPoints > 0 ? fontPoints / normalPoints : 1.0;
    const qreal pixels = packagePixels();
    const auto length = [&own, pixels](const char* name) {
        return std::round(numberOf(own, name, 0.0) * pixels);
    };

    BlockMetrics metrics;
    const qreal normalLineHeight = numberOf(normal, "lineHeight", 1.0);
    metrics.lineSpacing =
        fromNormal("lineHeight") || normalLineHeight <= 0
            ? m_typography.lineSpacing
            : std::clamp(m_typography.lineSpacing * numberOf(own, "lineHeight", 1.0) / normalLineHeight,
                         MIN_LINE_SPACING, MAX_LINE_SPACING);
    metrics.spaceBefore = length("spaceBefore");
    metrics.spaceAfter = fromNormal("spaceAfter") ? paragraphSpacing() : length("spaceAfter");
    const qreal normalIndent = numberOf(normal, "firstLineIndent", 0.0);
    if (fromNormal("firstLineIndent")) {
        metrics.firstLineIndent = firstLineIndent();
    } else if (normalIndent != 0.0) {
        metrics.firstLineIndent = numberOf(own, "firstLineIndent", 0.0) * firstLineIndent() / normalIndent;
    } else {
        metrics.firstLineIndent = numberOf(own, "firstLineIndent", 0.0) * pixels;
    }
    metrics.leftMargin = length("leftMargin");
    metrics.rightMargin = length("rightMargin");
    if (const Qt::Alignment alignment = styleAlignmentOf(own.value(QStringLiteral("alignment")).toString());
        alignment.toInt() != 0) {
        metrics.alignment = alignment;
    }
    metrics.keepWithNext = flagOf(own, "keepWithNext", false);
    metrics.keepTogether = flagOf(own, "keepTogether", false);
    metrics.pageBreakBefore = flagOf(own, "pageBreakBefore", false);
    metrics.widowControl = flagOf(own, "widowControl", true);

    metrics.charFormat = styleFontFormat(own, normal, ratio);

    // The line of an empty paragraph has the height of the style's font (Qt gives it the
    // height of the document font: the formats go over the text, and it has none)
    QTextCharFormat styled;
    styled.setFont(font);
    styled.merge(metrics.charFormat);
    const QFontMetricsF styledMetrics(styled.font());
    metrics.emptyAscent = styledMetrics.ascent();
    metrics.emptyLineHeight = std::ceil(styledMetrics.ascent() + styledMetrics.descent());
    metrics.estimatedLineHeight =
        metrics.emptyLineHeight + extraLeading(metrics.emptyLineHeight, metrics.lineSpacing);

    // The tab stops: every first-line indent of the style (a style without one, as headings
    // have, takes the indent of the settings), or every few spaces of its font
    if (m_typography.tabStops == TabStops::Spaces) {
        metrics.tabStopDistance =
            m_typography.tabSpaces * styledMetrics.horizontalAdvance(QLatin1Char(' '));
    } else {
        metrics.tabStopDistance = metrics.firstLineIndent > 0
                                      ? metrics.firstLineIndent
                                      : m_typography.tabIndent * typographyScale();
    }
    return metrics;
}

KalahariTextDocumentLayout::BlockMetrics KalahariTextDocumentLayout::objectMetrics(
    TextObject object) const {
    // One line of Normal high, with no line spacing of its own: the object's height is the
    // box of a line of Normal; a break has some space around it
    BlockMetrics metrics;
    metrics.alignment = Qt::AlignLeft;
    metrics.spaceAfter = paragraphSpacing();
    const qreal line = objectHeight(object);
    const qreal padding = objectPadding(object);
    metrics.spaceBefore = std::round(line * padding);
    metrics.spaceAfter += std::round(line * padding);
    metrics.estimatedLineHeight = line;
    metrics.pageBreak = object == TextObject::PageBreak;
    return metrics;
}

qreal KalahariTextDocumentLayout::objectHeight(TextObject /*object*/) const {
    return m_estimatedLineHeight;
}

qreal KalahariTextDocumentLayout::lineSpacingOf(const QTextBlock& block) const {
    return blockMetrics(block).lineSpacing;
}

qreal KalahariTextDocumentLayout::blockLineSpacing(const QTextBlock& block) {
    if (!block.isValid()) {
        return 1.0;
    }
    const auto* layout =
        qobject_cast<const KalahariTextDocumentLayout*>(block.document()->documentLayout());
    return layout != nullptr ? layout->lineSpacingOf(block) : 1.0;
}

Qt::Alignment KalahariTextDocumentLayout::shownAlignment(const QTextBlock& block) const {
    const Qt::Alignment own = ownAlignment(block.blockFormat());
    return own.toInt() != 0 ? own : blockMetrics(block).alignment;
}

ParagraphFormat KalahariTextDocumentLayout::styleParagraphFormat(const QTextBlock& block) const {
    const ParagraphStyle& style = m_styles.shownStyle(paragraphStyleOf(block.blockFormat()));
    auto it = m_styleMetrics.find(style.id);
    if (it == m_styleMetrics.end()) {
        it = m_styleMetrics.emplace(style.id, styleMetrics(style)).first;
    }
    const BlockMetrics& metrics = it->second;

    // The pixels of the view back in points, to two decimals as KML writes them
    const qreal pixels = packagePixels();
    const auto points = [pixels](qreal length) {
        return pixels > 0 ? std::round(length / pixels * 100.0) / 100.0 : 0.0;
    };
    ParagraphFormat format;
    format.leftIndent = points(metrics.leftMargin);
    format.rightIndent = points(metrics.rightMargin);
    format.firstLineIndent = points(metrics.firstLineIndent);
    format.spaceBefore = points(metrics.spaceBefore);
    format.spaceAfter = points(metrics.spaceAfter);
    // A multiple as a paragraph's own one is read (directMetrics())
    const qreal normalLineHeight = numberOf(m_styles.normal().properties, "lineHeight", 1.0);
    const qreal multiple = m_typography.lineSpacing > 0
                               ? metrics.lineSpacing * (normalLineHeight > 0 ? normalLineHeight : 1.0) /
                                     m_typography.lineSpacing
                               : 1.0;
    format.lineSpacing = LineSpacing{.rule = LineSpacingRule::Multiple,
                                     .value = std::round(multiple * 100.0) / 100.0};
    format.keepWithNext = metrics.keepWithNext;
    format.keepTogether = metrics.keepTogether;
    format.pageBreakBefore = metrics.pageBreakBefore;
    format.widowControl = metrics.widowControl;
    return format;
}

ParagraphFormat KalahariTextDocumentLayout::shownParagraphFormat(const QTextBlock& block) const {
    ParagraphFormat format = styleParagraphFormat(block);
    const QTextBlockFormat blockFormat = block.blockFormat();
    const ParagraphFormat own = paragraphFormatOf(blockFormat);
    const auto over = [](auto& shown, const auto& value) {
        if (value) {
            shown = value;
        }
    };
    over(format.leftIndent, own.leftIndent);
    over(format.rightIndent, own.rightIndent);
    over(format.firstLineIndent, own.firstLineIndent);
    over(format.spaceBefore, own.spaceBefore);
    over(format.spaceAfter, own.spaceAfter);
    over(format.lineSpacing, own.lineSpacing);
    over(format.keepWithNext, own.keepWithNext);
    over(format.keepTogether, own.keepTogether);
    over(format.pageBreakBefore, own.pageBreakBefore);
    over(format.widowControl, own.widowControl);
    // A list item's lines start at the text of its level, its first line at the number
    if (const std::optional<ListItem> item = listItemOf(blockFormat)) {
        const ListLevel& level = item->levelFormat();
        format.leftIndent = level.textIndent;
        format.firstLineIndent = level.markerIndent - level.textIndent;
    }
    return format;
}

void KalahariTextDocumentLayout::setSceneBreakLook(SceneBreakLook look) {
    if (look == m_sceneBreakLook) {
        return;
    }
    m_sceneBreakLook = look;
    emit update(QRectF(0, 0, UNBOUNDED_EXTENT, UNBOUNDED_EXTENT));
}

void KalahariTextDocumentLayout::applyStyleFormats(const QTextBlock& block) const {
    QTextLayout* layout = block.layout();
    if (layout == nullptr) {
        return;
    }

    QList<QTextLayout::FormatRange> ranges;
    QTextCharFormat styleFormat = blockMetrics(block).charFormat;
    if (const QTextTable* table = tableOf(block);
        table != nullptr &&
        table->cellAt(block.position()).row() < table->format().headerRowCount()) {
        styleFormat.setFontWeight(QFont::Bold);  // the header of a table
    }
    const StyleOverlay overlay{
        .format = styleFormat,
        .properties = styleFormat.properties(),
        .pixelsPerPoint = QFontMetricsF(document()->defaultFont()).fontDpi() / POINTS_PER_INCH};
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        if (const QTextCharFormat format = overlay.over(fragment.charFormat());
            format.propertyCount() > 0) {
            QTextLayout::FormatRange range;
            range.start = fragment.position() - block.position();
            range.length = fragment.length();
            range.format = format;
            ranges.append(range);
        }
    }
    // Setting formats announces a change of the block: only when they change
    if (ranges != layout->formats()) {
        layout->setFormats(ranges);
    }
}

KalahariTextDocumentLayout::FlowEntry KalahariTextDocumentLayout::flowEntry(
    const BlockMetrics& metrics, qreal lead) {
    FlowEntry entry;
    if (metrics.keepWithNext) {
        entry.flags |= FLOW_KEEP_WITH_NEXT;
    }
    if (metrics.pageBreak) {
        entry.flags |= FLOW_PAGE_BREAK;
    }
    if (metrics.pageBreakBefore) {
        entry.flags |= FLOW_PAGE_BREAK_BEFORE;
    }
    entry.lead = lead;
    entry.spaceBefore = metrics.spaceBefore;
    entry.spaceAfter = metrics.spaceAfter;
    entry.estimatedLineHeight = std::max<qreal>(1.0, metrics.estimatedLineHeight);
    return entry;
}

void KalahariTextDocumentLayout::storeFlowEntries(int number, const QTextBlock& block, qreal lead) {
    FlowEntry& entry = m_blockFlowEntries[static_cast<size_t>(number)];
    entry = flowEntry(blockMetrics(block), lead);
    if (hasNotes(block)) {
        entry.flags |= FLOW_NOTES;
    }
    addFloat(entry, block);
}

// =============================================================================
// Lists
// =============================================================================

const std::vector<QString>& KalahariTextDocumentLayout::listMarkers() const {
    if (m_listMarkersDirty) {
        m_listMarkers = editor::listMarkers(*document(), &m_hasLists);
        m_listMarkersDirty = false;
    }
    return m_listMarkers;
}

void KalahariTextDocumentLayout::renumberLists(int first, int last, int delta,
                                               const std::vector<QString>& old, bool oldKnown,
                                               bool hadLists) {
    // A document without lists stays without numbers, unless the change brought an item;
    // else the numbers wait to be counted when an item asks for its own
    if (!hadLists && !hasListItem(*document(), first, last)) {
        return;
    }

    // The laid out items outside the change whose numbers changed: their first lines may
    // start elsewhere, and their numbers are drawn anew
    const std::vector<QString>& markers = listMarkers();
    const auto count = std::min(markers.size(), m_blockPending.size());
    int firstMoved = -1;
    QTextBlock block = document()->begin();
    for (size_t number = 0; number < count && block.isValid(); ++number, block = block.next()) {
        const int index = static_cast<int>(number);
        const int oldNumber = index < first ? index : index - delta;
        if ((index >= first && index <= last) || m_blockPending[number] != 0 ||
            markers[number] == markerBefore(old, oldKnown, oldNumber)) {
            continue;  // laid out anew, laid out when shown, or the same number
        }
        if (relayOutBlock(index, block) && firstMoved < 0) {
            firstMoved = index;
        }
    }
    if (firstMoved >= 0) {
        emit blockGeometryChanged(firstMoved);
        notifyGeometryChanged(firstMoved, UNBOUNDED_EXTENT);
    }
}

bool KalahariTextDocumentLayout::relayOutBlock(int number, const QTextBlock& block) {
    const bool moved = layOutBlock(number, block);
    if (moved) {
        m_positionsDirty = true;
    }
    emit blocksLaidOut(number, 1);
    emit update(QRectF(0, blockY(number), UNBOUNDED_EXTENT, blockHeight(number)));
    return moved;
}

qreal KalahariTextDocumentLayout::markerOverflow(const QTextBlock& block,
                                                 const BlockMetrics& metrics) const {
    const std::optional<ListMarker> marker = listMarker(block);
    if (!marker) {
        return 0.0;
    }
    const qreal gap = QFontMetricsF(marker->font).horizontalAdvance(QLatin1Char(' '));
    return std::max<qreal>(0.0, std::ceil(marker->x + marker->width + gap) - metrics.leftMargin);
}

std::optional<KalahariTextDocumentLayout::ListMarker> KalahariTextDocumentLayout::listMarker(
    const QTextBlock& block) const {
    const std::vector<QString>& markers = listMarkers();
    const auto number = static_cast<size_t>(block.blockNumber());
    if (!block.isValid() || number >= markers.size() || markers[number].isEmpty()) {
        return std::nullopt;
    }
    const BlockMetrics& metrics = blockMetrics(block);
    if (!metrics.listItem) {
        return std::nullopt;
    }

    // The font of the first character of the item (of the paragraph when it is empty), with
    // its style's font under it, without its lines and background
    QTextCharFormat format;
    format.setFont(document()->defaultFont());
    format.merge(metrics.charFormat);
    const QTextBlock::iterator first = block.begin();
    format.merge(first.atEnd() ? block.charFormat() : first.fragment().charFormat());
    ListMarker marker;
    marker.text = markers[number];
    marker.font = format.font();
    marker.font.setUnderline(false);
    marker.font.setStrikeOut(false);
    marker.font.setOverline(false);
    if (format.verticalAlignment() == QTextCharFormat::AlignSuperScript ||
        format.verticalAlignment() == QTextCharFormat::AlignSubScript) {
        // The style's font: the number is not raised or lowered with its first character
        marker.font = document()->defaultFont();
        if (metrics.charFormat.propertyCount() > 0) {
            QTextCharFormat styled;
            styled.setFont(marker.font);
            styled.merge(metrics.charFormat);
            marker.font = styled.font();
        }
    }
    if (format.foreground().style() != Qt::NoBrush) {
        marker.color = format.foreground().color();
    }

    // As wide as its glyphs are with the font's design metrics, as the text's
    QTextLayout text(marker.text, marker.font);
    layOutUnwrapped(text);
    marker.width = text.lineCount() > 0 ? text.lineAt(0).naturalTextWidth() : 0.0;
    switch (metrics.markerAlignment) {
        case ListMarkerAlignment::Left:
            marker.x = metrics.markerIndent;
            break;
        case ListMarkerAlignment::Center:
            marker.x = metrics.markerIndent - (marker.width / 2);
            break;
        case ListMarkerAlignment::Right:
            marker.x = metrics.markerIndent - marker.width;
            break;
    }
    marker.x = std::max<qreal>(0.0, marker.x);
    return marker;
}

void KalahariTextDocumentLayout::drawListMarker(QPainter* painter, const QTextBlock& block,
                                                const QPointF& origin, const QColor& textColor) const {
    if (painter == nullptr) {
        return;
    }
    const QTextLayout* layout = block.layout();
    if (layout == nullptr || layout->lineCount() == 0) {
        return;
    }
    const std::optional<ListMarker> marker = listMarker(block);
    if (!marker) {
        return;
    }

    // On the baseline of the first line
    QTextLayout text(marker->text, marker->font);
    layOutUnwrapped(text);
    if (text.lineCount() == 0) {
        return;
    }
    const QTextLine line = text.lineAt(0);
    const QTextLine firstLine = layout->lineAt(0);
    const qreal baseline = firstLine.y() + firstLine.ascent();
    const qreal left = tableOf(block) != nullptr ? cellTextLeft(block) : 0.0;
    painter->save();
    painter->setPen(marker->color.isValid() ? marker->color : textColor);
    text.draw(painter, origin + QPointF(left + marker->x, baseline - line.ascent()));
    painter->restore();
}

}  // namespace kalahari::editor
