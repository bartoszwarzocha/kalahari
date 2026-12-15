// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_settings.cpp
/// @brief KalahariTextDocumentLayout: its settings - the width and the font of the text, the
///        tab guides, the flow of the pages, the images and the typography

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_tables.h>

#include <QDynamicPropertyChangeEvent>
#include <QTextDocument>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::MAX_LINE_SPACING;
using layout::MIN_LINE_SPACING;
using layout::UNBOUNDED_EXTENT;

namespace {

/// Accepted range of the spaces between two tab stops
constexpr int MIN_TAB_SPACES = 1;

constexpr int MAX_TAB_SPACES = 32;

}  // namespace

void KalahariTextDocumentLayout::setTextWidth(qreal width) {
    // QTextDocument::setTextWidth() re-lays out the whole document through
    // documentChanged() even when the width does not change.
    if (document()->textWidth() != width) {
        document()->setTextWidth(width);
    }
}

qreal KalahariTextDocumentLayout::textWidth() const {
    return document()->textWidth();
}

void KalahariTextDocumentLayout::setFont(const QFont& font) {
    // Same as setTextWidth(): setDefaultFont() always re-lays out the whole document.
    if (document()->defaultFont() != font) {
        document()->setDefaultFont(font);
    }
}

QFont KalahariTextDocumentLayout::font() const {
    return document()->defaultFont();
}

bool KalahariTextDocumentLayout::eventFilter(QObject* watched, QEvent* event) {
    if (watched == document() && event->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(event)->propertyName() ==
            TAB_GUIDES_PROPERTY) {
        if (std::vector<double> guides = tabGuidesOf(*document()); guides != m_tabGuides) {
            m_tabGuides = std::move(guides);
            invalidateAll();  // the tabs of every paragraph go to the guides
        }
    }
    return QAbstractTextDocumentLayout::eventFilter(watched, event);
}

std::vector<qreal> KalahariTextDocumentLayout::tabGuidePositions() const {
    std::vector<qreal> positions;
    if (m_typography.pixelsPerMillimetre <= 0.0) {
        return positions;
    }
    positions.reserve(m_tabGuides.size());
    for (const double guide : m_tabGuides) {
        positions.push_back(guide * m_typography.pixelsPerMillimetre);
    }
    return positions;
}

QList<QTextOption::Tab> KalahariTextDocumentLayout::tabGuideTabs(const QTextBlock& block,
                                                                const LineFrame& frame) const {
    // The cells of a table have their own edges. Qt counts the tabs from the start of each
    // line, and a paragraph has one set of them: they are counted from its first line, which
    // a guide is mostly for (a line of its own: "Name<Tab>John"), so the lines after it are as
    // far off as its indent.
    QList<QTextOption::Tab> tabs;
    if (m_tabGuides.empty() || frame.rightToLeft || tableOf(block) != nullptr) {
        return tabs;
    }
    const qreal lineStart = frame.left + frame.firstIndent;
    for (const qreal position : tabGuidePositions()) {
        if (position > lineStart) {
            tabs.append(QTextOption::Tab(position - lineStart, QTextOption::LeftTab));
        }
    }
    return tabs;
}

void KalahariTextDocumentLayout::setPageFlow(const PageFlow& flow) {
    // Whole pixels keep the lines on the pixel grid; a page's text area is at least a pixel
    // high and fits within the pitch
    PageFlow normalized;
    normalized.textHeight = std::max<qreal>(0.0, std::round(flow.textHeight));
    if (flow.enabled) {
        normalized.enabled = true;
        normalized.textHeight = std::max<qreal>(1.0, normalized.textHeight);
        normalized.pitch = std::max(normalized.textHeight, std::round(flow.pitch));
        normalized.firstPageTop =
            std::clamp<qreal>(std::round(flow.firstPageTop), 0.0, normalized.textHeight);
    }
    if (normalized == m_pageFlow) {
        return;
    }
    const bool placementChanged = normalized.enabled || m_pageFlow.enabled;
    // An image is never higher than a page's text: the images get their sizes again
    const bool imagesChanged = m_hasImages && normalized.textHeight != m_pageFlow.textHeight;
    m_pageFlow = normalized;
    if (imagesChanged || placementChanged) {
        // New sizes of the images; or the line breaks stay (design metrics in every view),
        // but the lines of each block are placed anew: on the pages, or one under another
        invalidateAll();
    } else {
        // Only the height the endless text area takes at least: the lines stay
        reportDocumentSize();
    }
}

void KalahariTextDocumentLayout::setImageStore(std::shared_ptr<ImageStore> store) {
    if (store == m_imageStore) {
        return;
    }
    m_imageStore = std::move(store);
    if (m_hasImages) {
        invalidateAll();  // the sizes of their files
    }
}

void KalahariTextDocumentLayout::refreshImages() {
    if (m_hasImages) {
        invalidateAll();
    }
}

void KalahariTextDocumentLayout::setMissingImageColor(const QColor& color) {
    if (color == m_missingImageColor) {
        return;
    }
    m_missingImageColor = color;
    if (m_hasImages) {
        emit update(QRectF(0, 0, UNBOUNDED_EXTENT, UNBOUNDED_EXTENT));
    }
}

void KalahariTextDocumentLayout::setTypography(const LayoutTypography& typography) {
    LayoutTypography normalized = typography;
    normalized.lineSpacing = std::clamp(typography.lineSpacing, MIN_LINE_SPACING, MAX_LINE_SPACING);
    normalized.paragraphSpacing = std::max<qreal>(0, typography.paragraphSpacing);
    normalized.firstLineIndent = std::max<qreal>(0, typography.firstLineIndent);
    normalized.referencePointSize = std::max<qreal>(0, typography.referencePointSize);
    normalized.tabIndent = std::max<qreal>(0, typography.tabIndent);
    normalized.tabSpaces = std::clamp(typography.tabSpaces, MIN_TAB_SPACES, MAX_TAB_SPACES);
    if (normalized == m_typography) {
        return;
    }
    m_typography = normalized;
    clearMetrics();
    invalidateAll();
}

qreal KalahariTextDocumentLayout::typographyScale() const {
    if (m_typography.referencePointSize <= 0) {
        return 1.0;
    }
    const qreal pointSize = document()->defaultFont().pointSizeF();
    return pointSize > 0 ? pointSize / m_typography.referencePointSize : 1.0;
}

qreal KalahariTextDocumentLayout::paragraphSpacing() const {
    // Whole pixels keep the blocks below on the pixel grid
    return std::round(m_typography.paragraphSpacing * typographyScale());
}

qreal KalahariTextDocumentLayout::firstLineIndent() const {
    return m_typography.firstLineIndent * typographyScale();
}

}  // namespace kalahari::editor
