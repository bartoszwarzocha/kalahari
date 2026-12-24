// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file viewport_manager.h
/// @brief Viewport manager for Word/Writer-style scrolling (OpenSpec #00043 Phase 11.8)
///
/// ViewportManager coordinates viewport state with QTextDocument.
/// It determines which paragraphs (blocks) are visible, manages scrolling, and calculates
/// scrollbar position from document layout heights.
///
/// Key features:
/// - Viewport size and scroll position management
/// - Visible block range calculation
/// - Buffer zone management for smooth scrolling
/// - Scrollbar position from layout heights
/// - Scroll anchoring: the text at the top of the viewport stays in place while blocks
///   change height without a content change (layout on demand, a new width or font)
/// - Qt signals for viewport changes
///
/// Positions and scroll offsets are document coordinates. The view geometry says how the
/// view shows them: the scroll position is drawn at the top inset (widget pixels) and
/// document lengths are multiplied by the view scale (page mode zoom).

#ifndef KALAHARI_EDITOR_VIEWPORT_MANAGER_H
#define KALAHARI_EDITOR_VIEWPORT_MANAGER_H

#include <QObject>
#include <QRectF>
#include <QSize>
#include <QTextBlock>
#include <QTextDocument>

#include <memory>

namespace kalahari::editor {

/// @brief Default buffer size (paragraphs to pre-layout above/below viewport)
constexpr size_t DEFAULT_BUFFER_SIZE = 50;

/// @brief Viewport manager for coordinated scrolling
///
/// ViewportManager provides a high-level interface for viewport management
/// in the Word/Writer architecture. It works directly with QTextDocument
/// and uses QAbstractTextDocumentLayout for efficient scrolling.
///
/// Usage:
/// @code
/// QTextDocument document;
/// document.setPlainText(largeDocument);
///
/// ViewportManager viewport;
/// viewport.setDocument(&document);
/// viewport.setViewportSize(QSize(800, 600));
///
/// // Connect to signals
/// connect(&viewport, &ViewportManager::viewportChanged, this, &MyWidget::onViewportChanged);
///
/// // Scroll to position
/// viewport.setScrollPosition(1000.0);
///
/// // Get visible range and render
/// auto [first, last] = viewport.visibleRange();
/// @endcode
///
/// Thread safety: Not thread-safe. Use from GUI thread only.
class ViewportManager : public QObject {
    Q_OBJECT

public:
    /// @brief Construct viewport manager
    explicit ViewportManager(QObject* parent = nullptr);

    /// @brief Destructor
    ~ViewportManager() override;

    ViewportManager(const ViewportManager&) = delete;
    ViewportManager& operator=(const ViewportManager&) = delete;
    ViewportManager(ViewportManager&&) = delete;
    ViewportManager& operator=(ViewportManager&&) = delete;

    // =========================================================================
    // Component Integration
    // =========================================================================

    /// @brief Set the text document
    /// @param document QTextDocument to track (must outlive manager)
    void setDocument(QTextDocument* document);

    /// @brief Get the text document
    [[nodiscard]] QTextDocument* document() const { return m_document; }

    // =========================================================================
    // Viewport Configuration
    // =========================================================================

    /// @brief Set the viewport size
    /// @param size Viewport dimensions (width x height)
    void setViewportSize(const QSize& size);

    /// @brief Get the viewport size
    [[nodiscard]] QSize viewportSize() const { return m_viewportSize; }

    /// @brief Get the viewport width
    [[nodiscard]] int viewportWidth() const { return m_viewportSize.width(); }

    /// @brief Get the viewport height
    [[nodiscard]] int viewportHeight() const { return m_viewportSize.height(); }

    /// @brief Set the buffer size (paragraphs to pre-layout)
    /// @param paragraphs Number of paragraphs above/below viewport
    void setBufferSize(size_t paragraphs);

    /// @brief Get the buffer size
    [[nodiscard]] size_t bufferSize() const { return m_bufferSize; }

    /// @brief Set top scroll padding (extra space at top for margins)
    /// @param padding Extra scroll space at top in pixels
    void setTopScrollPadding(double padding);

    /// @brief Get top scroll padding
    [[nodiscard]] double topScrollPadding() const { return m_topScrollPadding; }

    /// @brief Set bottom scroll padding (allows scrolling past document end)
    /// @param padding Extra scroll space at bottom in pixels
    void setBottomScrollPadding(double padding);

    /// @brief Get bottom scroll padding
    [[nodiscard]] double bottomScrollPadding() const { return m_bottomScrollPadding; }

    /// @brief Set how the view shows the document
    /// @param scale Widget pixels per document unit (page mode zoom; 1 otherwise)
    /// @param topInset Widget y at which the scroll position is drawn
    void setViewGeometry(double scale, double topInset);

    /// @brief Widget pixels per document unit
    [[nodiscard]] double viewScale() const { return m_viewScale; }

    /// @brief Widget y at which the scroll position is drawn
    [[nodiscard]] double viewTopInset() const { return m_viewTopInset; }

    /// @brief Height of the view in document units
    [[nodiscard]] double visibleDocumentHeight() const;

    // =========================================================================
    // Scroll Position
    // =========================================================================

    /// @brief Set the scroll position (Y coordinate)
    /// @param y Scroll offset in pixels
    void setScrollPosition(double y);

    /// @brief Get the scroll position
    [[nodiscard]] double scrollPosition() const { return m_scrollY; }

    /// @brief Scroll by delta amount
    /// @param delta Pixels to scroll (+ve = down, -ve = up)
    void scrollBy(double delta);

    /// @brief Scroll to make paragraph visible
    /// @param index Paragraph index
    /// @return New scroll position
    double scrollToMakeParagraphVisible(size_t index);

    /// @brief Get maximum scroll position
    [[nodiscard]] double maxScrollPosition() const;

    /// @brief Clamp scroll position to valid range
    [[nodiscard]] double clampScrollPosition(double y) const;

    /// @brief Keep the text at the top of the viewport in place while blocks change
    ///        height without a content change (on by default)
    ///
    /// Page mode turns it off: its scroll position is a position on the pages.
    void setScrollAnchoringEnabled(bool enabled);

    /// @brief Whether scroll anchoring is on
    [[nodiscard]] bool isScrollAnchoringEnabled() const { return m_anchoringEnabled; }

    // =========================================================================
    // Visible Range
    // =========================================================================

    /// @brief Get first visible paragraph (in viewport)
    [[nodiscard]] size_t firstVisibleParagraph() const { return m_firstVisible; }

    /// @brief Get last visible paragraph (in viewport)
    [[nodiscard]] size_t lastVisibleParagraph() const { return m_lastVisible; }

    /// @brief Get visible range as pair
    [[nodiscard]] std::pair<size_t, size_t> visibleRange() const {
        return {m_firstVisible, m_lastVisible};
    }

    /// @brief Get buffer start (first paragraph to pre-layout)
    [[nodiscard]] size_t bufferStart() const;

    /// @brief Get buffer end (last paragraph to pre-layout)
    [[nodiscard]] size_t bufferEnd() const;

    /// @brief Get full range including buffer
    [[nodiscard]] std::pair<size_t, size_t> bufferedRange() const {
        return {bufferStart(), bufferEnd()};
    }

    /// @brief Check if paragraph is in visible range
    [[nodiscard]] bool isParagraphVisible(size_t index) const;

    /// @brief Check if paragraph is in buffered range
    [[nodiscard]] bool isParagraphInBuffer(size_t index) const;

    // =========================================================================
    // Scrollbar
    // =========================================================================

    /// @brief Get scrollbar position (0.0 to 1.0)
    /// @return Normalized scroll position
    [[nodiscard]] double scrollbarPosition() const;

    /// @brief Get scrollbar thumb size (0.0 to 1.0)
    /// @return Proportion of content visible
    [[nodiscard]] double scrollbarThumbSize() const;

    /// @brief Set scroll position from scrollbar (0.0 to 1.0)
    /// @param position Normalized position
    void setScrollbarPosition(double position);

    /// @brief Check if scrollbar is needed
    [[nodiscard]] bool isScrollbarNeeded() const;

    // =========================================================================
    // Geometry Queries
    // =========================================================================

    /// @brief Get viewport rectangle in document coordinates
    [[nodiscard]] QRectF viewportRect() const;

    /// @brief Get total document height
    [[nodiscard]] double totalDocumentHeight() const;

    /// @brief Find paragraph at Y coordinate
    [[nodiscard]] size_t paragraphAtY(double y) const;

    /// @brief Get Y position of paragraph
    [[nodiscard]] double paragraphY(size_t index) const;

    /// @brief Get height of paragraph
    [[nodiscard]] double paragraphHeight(size_t index) const;

signals:
    /// @brief Emitted when viewport position or size changes
    void viewportChanged();

    /// @brief Emitted when visible paragraph range changes
    /// @param first First visible paragraph
    /// @param last Last visible paragraph
    void visibleRangeChanged(size_t first, size_t last);

    /// @brief Emitted when scroll position changes
    /// @param position New scroll position
    void scrollPositionChanged(double position);

    /// @brief Emitted when the scroll position moved to keep the text at the top of the
    ///        viewport in place (scroll anchoring) - the visible text did not move
    /// @param position New scroll position
    void scrollPositionAnchored(double position);

    /// @brief Emitted when layout is needed for paragraphs
    /// @param first First paragraph to layout
    /// @param last Last paragraph to layout
    void layoutRequested(size_t first, size_t last);

    /// @brief Emitted when total document height changes
    /// @param newHeight New total height
    void documentHeightChanged(double newHeight);

private slots:
    /// @brief Handle document content changes
    void onDocumentChanged();

    /// @brief Handle a new document height
    void onDocumentSizeChanged();

    /// @brief Keep the anchored text in place after blocks changed height
    void onBlockGeometryChanged(int firstBlock);

private:
    /// @brief Update visible range from current scroll position
    void updateVisibleRange();

    /// @brief Remember the text at the top of the viewport (the scroll anchor)
    void captureAnchor();

    /// @brief Scroll position that puts the anchored text back at the top
    [[nodiscard]] double anchoredPosition() const;

    /// @brief Emit signals for range change
    void notifyRangeChanged();

    QTextDocument* m_document = nullptr;

    QSize m_viewportSize{0, 0};
    double m_scrollY = 0.0;
    size_t m_bufferSize = DEFAULT_BUFFER_SIZE;
    double m_topScrollPadding = 0.0;     ///< Extra scroll space at top for margins
    double m_bottomScrollPadding = 0.0;  ///< Extra scroll space at bottom for margins
    double m_viewScale = 1.0;            ///< Widget pixels per document unit
    double m_viewTopInset = 0.0;         ///< Widget y of the scroll position

    size_t m_firstVisible = 0;
    size_t m_lastVisible = 0;

    /// Text at the top of the viewport, taken when the scroll position was set or the
    /// content changed (the scroll position is the document y at the top)
    struct ScrollAnchor {
        int block = -1;           ///< Block at the top (-1: none)
        double offset = 0.0;      ///< Top below the block's top
        double height = 0.0;      ///< Block height at the time
        int lineStart = -1;       ///< Laid out block: start of the line at the top
        double lineShare = 0.0;   ///< Top below that line's box top, in box heights
    };
    ScrollAnchor m_anchor;
    bool m_anchoringEnabled = true;
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_VIEWPORT_MANAGER_H
