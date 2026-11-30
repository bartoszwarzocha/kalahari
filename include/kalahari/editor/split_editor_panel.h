// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file split_editor_panel.h
/// @brief SplitEditorPanel - Container for split view editing (OpenSpec #00042)
///
/// SplitEditorPanel manages one or two BookEditor instances in a split view
/// configuration. Each editor loads its own copy of the same KML (loadKml()), with
/// independent scroll positions, cursor positions, and selections; an edit in one
/// pane does not show in the other yet.
///
/// Features:
/// - Single editor or horizontal/vertical split
/// - Active editor tracking with visual indicator
/// - Same content in both panes, independent view state
/// - State save/restore for session persistence

#ifndef KALAHARI_EDITOR_SPLIT_EDITOR_PANEL_H
#define KALAHARI_EDITOR_SPLIT_EDITOR_PANEL_H

#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/view_modes.h>

#include <QWidget>

class QFocusEvent;
class QKeyEvent;
class QSplitter;
class QVBoxLayout;

namespace kalahari::editor {

// =============================================================================
// Split Orientation
// =============================================================================

/// @brief Orientation of the editor split
enum class SplitOrientation {
    None,        ///< Single editor (no split)
    Horizontal,  ///< Side by side (Ctrl+Backslash)
    Vertical     ///< Stacked top/bottom (Ctrl+Shift+Backslash)
};

// =============================================================================
// SplitEditorPanel
// =============================================================================

/// @brief Container widget for split view editing
///
/// SplitEditorPanel provides the ability to view the same document in up to two
/// panes simultaneously. Each pane contains a BookEditor instance with its own copy
/// of the content.
///
/// Usage:
/// @code
/// auto panel = new SplitEditorPanel(this);
/// panel->loadKml(kml);
///
/// // Split horizontally
/// panel->splitHorizontal();
///
/// // Work with editors
/// auto active = panel->activeEditor();
/// active->insertText("Hello");
///
/// // Close split
/// panel->closeSplit();
/// @endcode
///
/// Keyboard shortcuts:
/// - Ctrl+Backslash: Split horizontally, or close the split
/// - Ctrl+Shift+Backslash: Split vertically, or close the split
/// (Ctrl+W is left unused by the program, so that it closes nothing by mistake)
class SplitEditorPanel : public QWidget {
    Q_OBJECT

public:
    /// @brief Construct a SplitEditorPanel
    /// @param parent Parent widget (optional)
    explicit SplitEditorPanel(QWidget* parent = nullptr);

    /// @brief Destructor
    ~SplitEditorPanel() override;

    /// @brief Copy constructor (deleted - QWidget cannot be copied)
    SplitEditorPanel(const SplitEditorPanel&) = delete;

    /// @brief Copy assignment (deleted - QWidget cannot be copied)
    SplitEditorPanel& operator=(const SplitEditorPanel&) = delete;

    // =========================================================================
    // Content Management (Phase 11: KML-based API)
    // =========================================================================

    /// @brief Load KML content into all editors
    /// @param kml The KML content to load
    ///
    /// Content is loaded into all editor instances in the split.
    /// Each editor maintains its own cursor/scroll position.
    void loadKml(const QString& kml);

    /// @brief Get the current content as KML
    /// @return KML content from the primary editor
    [[nodiscard]] QString toKml() const;

    // =========================================================================
    // Split Operations
    // =========================================================================

    /// @brief Get the current split orientation
    /// @return Current split orientation
    [[nodiscard]] SplitOrientation splitOrientation() const;

    /// @brief Check if the view is currently split
    /// @return true if there are two editors visible
    [[nodiscard]] bool isSplit() const;

    /// @brief Split the view horizontally (side by side)
    /// @return true if split was successful, false if already split
    ///
    /// Creates a second editor to the right of the primary editor.
    /// Both editors share the same document.
    /// Shortcut: Ctrl+Backslash
    bool splitHorizontal();

    /// @brief Split the view vertically (stacked)
    /// @return true if split was successful, false if already split
    ///
    /// Creates a second editor below the primary editor.
    /// Both editors share the same document.
    /// Shortcut: Ctrl+Shift+Backslash
    bool splitVertical();

    /// @brief Close the split view
    /// @return true if split was closed, false if not split
    ///
    /// Removes the secondary editor and restores single-editor view.
    /// Shortcut: Ctrl+Backslash or Ctrl+Shift+Backslash while split
    bool closeSplit();

    /// @brief Close a specific editor by index
    /// @param index Editor index (0 = primary, 1 = secondary)
    /// @return true if editor was closed, false if invalid index
    bool closeSplit(int index);

    // =========================================================================
    // Editor Access
    // =========================================================================

    /// @brief Get the currently active editor
    /// @return Pointer to the active editor, never nullptr
    [[nodiscard]] BookEditor* activeEditor() const;

    /// @brief Get editor by index
    /// @param index Editor index (0 = primary, 1 = secondary)
    /// @return Pointer to editor, or nullptr if index invalid
    [[nodiscard]] BookEditor* editor(int index) const;

    /// @brief Get the number of visible editors
    /// @return 1 if not split, 2 if split
    [[nodiscard]] int editorCount() const;

    /// @brief Set the active editor by index
    /// @param index Editor index (0 = primary, 1 = secondary)
    void setActiveEditor(int index);

    // =========================================================================
    // Appearance
    // =========================================================================

    /// @brief Set the appearance for all editors
    /// @param appearance The appearance configuration
    void setAppearance(const EditorAppearance& appearance);

    /// @brief Get the current appearance configuration
    /// @return Current editor appearance
    [[nodiscard]] EditorAppearance appearance() const;

    // =========================================================================
    // View Mode
    // =========================================================================

    /// @brief Set the view mode for all editors
    /// @param mode The view mode to set
    ///
    /// View mode is shared across all editors in the split.
    void setViewMode(ViewMode mode);

    /// @brief Get the current view mode
    /// @return Current view mode
    [[nodiscard]] ViewMode viewMode() const;

    // =========================================================================
    // State Persistence
    // =========================================================================

    /// @brief Save the current panel state
    /// @return Serialized state data
    ///
    /// Saves:
    /// - Split orientation
    /// - Splitter sizes
    /// - Active editor index
    [[nodiscard]] QByteArray saveState() const;

    /// @brief Restore panel state
    /// @param state Previously saved state data
    /// @return true if state was restored successfully
    bool restoreState(const QByteArray& state);

signals:
    /// @brief Emitted when split orientation changes
    /// @param orientation The new orientation
    void splitChanged(SplitOrientation orientation);

    /// @brief Emitted when the active editor changes
    /// @param editor The new active editor
    void activeEditorChanged(BookEditor* editor);

    /// @brief Emitted when cursor position changes in active editor
    /// @param position The new cursor position
    void cursorPositionChanged(const CursorPosition& position);

    /// @brief Emitted when selection changes in active editor
    void selectionChanged();

    /// @brief Emitted when view mode changes
    /// @param mode The new view mode
    void viewModeChanged(ViewMode mode);

protected:
    /// @brief Handle key press events
    /// @param event The key event
    ///
    /// Handles split-related shortcuts:
    /// - Ctrl+Backslash: Split horizontal, or close the split
    /// - Ctrl+Shift+Backslash: Split vertical, or close the split
    void keyPressEvent(QKeyEvent* event) override;

    /// @brief Event filter to track focus changes
    /// @param watched The watched object
    /// @param event The event
    /// @return true if event was handled
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// @brief Create a new editor instance
    /// @return Newly created editor
    BookEditor* createEditor();

    /// @brief Setup signal connections for an editor
    /// @param editor The editor to connect
    void setupEditorConnections(BookEditor* editor);

    /// @brief Update visual indicators for active/inactive editors
    void updateActiveIndicators();

    /// @brief Create split with given orientation
    /// @param orientation The split orientation
    /// @return true if successful
    bool createSplit(SplitOrientation orientation);

    /// @brief Setup the main layout
    void setupLayout();

    // =========================================================================
    // Member Variables
    // =========================================================================

    QString m_kmlContent;                       ///< Cached KML content for new editors
    QSplitter* m_splitter{nullptr};            ///< Split container (created on split)
    QVBoxLayout* m_layout{nullptr};            ///< Main layout

    BookEditor* m_primaryEditor{nullptr};      ///< Primary (always visible) editor
    BookEditor* m_secondaryEditor{nullptr};    ///< Secondary (split only) editor
    BookEditor* m_activeEditor{nullptr};       ///< Currently active editor

    SplitOrientation m_orientation{SplitOrientation::None};  ///< Current split orientation
    EditorAppearance m_appearance;             ///< Shared appearance configuration
    ViewMode m_viewMode{ViewMode::Continuous}; ///< Shared view mode
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_SPLIT_EDITOR_PANEL_H
