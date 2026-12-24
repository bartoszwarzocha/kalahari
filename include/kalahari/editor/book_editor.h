// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor.h
/// @brief BookEditor - Custom text editor widget (OpenSpec #00042 Phase 3.1-3.5)
///
/// BookEditor is the main text editing widget for Kalahari. It renders KML
/// documents using virtual scrolling for efficient handling of large texts.
/// This is the foundation for the writer-focused editing experience.
///
/// Key responsibilities:
/// - Render KML documents with efficient virtual scrolling
/// - Manage layout and scroll state
/// - Provide basic widget infrastructure for text editing
/// - Handle scrollbar and mouse wheel scrolling with smooth animation
/// - Cursor position tracking and blinking cursor rendering

#ifndef KALAHARI_EDITOR_BOOK_EDITOR_H
#define KALAHARI_EDITOR_BOOK_EDITOR_H

#include <kalahari/core/text_statistics.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/annotation_cards.h>
#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/character_format.h>
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/grammar_error.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_issue.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_places.h>
#include <kalahari/editor/text_points.h>
#include <kalahari/editor/text_sorting.h>
#include <kalahari/editor/view_modes.h>
// Phase 11: New 2-step architecture (OpenSpec #00043)
// KML → QTextDocument (with QTextCharFormat) → Render visible fragment
#include <kalahari/editor/editor_render_pipeline.h>  // Phase 12.3: Unified render pipeline
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/viewport_manager.h>

#include <QElapsedTimer>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QScopedValueRollback>
#include <QSet>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>
#include <QWidget>

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QAction;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QHelpEvent;
class QInputMethodEvent;
class QKeyEvent;
class QMouseEvent;
class QVariantAnimation;
class QScreen;
class QShowEvent;
class QTextBlock;
class QTextTable;
class QScrollBar;
class QTimer;
class QMenu;
class QMimeData;

namespace kalahari::core {
class BookDictionary;
struct RuleDeviation;
}  // namespace kalahari::core

namespace kalahari::editor {

// Forward declarations
class FindReplaceBar;
class KmlDocumentModel;
class SpellCheckService;
class GrammarCheckService;
class SharedHistory;
class ParagraphData;

/// @brief Custom text editor widget for KML documents
///
/// BookEditor is a QWidget-based text editor designed for rendering and
/// editing KML (Kalahari Markup Language) documents. Uses Qt's QTextDocument
/// as the single source of truth (Phase 11 - 2-step architecture).
///
/// Architecture (OpenSpec #00043 Phase 11):
/// - QTextDocument: Document model with inline formatting (QTextCharFormat)
/// - ViewportManager: Visible paragraph range calculation
/// - RenderEngine: Efficient rendering of visible content
///
/// Usage:
/// @code
/// auto editor = new BookEditor(parentWidget);
/// editor->fromKml(kmlContent);  // Load KML content
/// // Document is now rendered in the widget
/// @endcode
///
/// Thread safety: Not thread-safe. Use from GUI thread only.
class BookEditor : public QWidget {
    Q_OBJECT

public:
    /// @brief Construct a BookEditor widget
    /// @param parent Parent widget (optional)
    explicit BookEditor(QWidget* parent = nullptr);

    /// @brief Destructor
    ~BookEditor() override;

    BookEditor(const BookEditor&) = delete;
    BookEditor& operator=(const BookEditor&) = delete;
    BookEditor(BookEditor&&) = delete;
    BookEditor& operator=(BookEditor&&) = delete;

    // =========================================================================
    // Document Management (Phase 11: QTextDocument-based)
    // =========================================================================

    /// @brief Get document content as KML markup
    /// @return KML string representing document state
    [[nodiscard]] QString toKml() const;

    /// @brief Load document content from KML markup
    /// @param kml The KML string to load
    ///
    /// Reads the KML (KmlDocumentModel) into a new QTextDocument, with QTextCharFormat
    /// for formatting and metadata. Resets the cursor position and the undo stack.
    /// KML that is not well-formed gives the text read before the error.
    /// @return False when the KML is not well-formed, so part of it was not read
    bool fromKml(const QString& kml);

    /// @brief Replace the document content with KML markup, as one edit
    /// @param kml The KML string to put in place of the current content
    ///
    /// Unlike fromKml(), the document and its undo history stay: one undo step brings the
    /// previous content back (restoring a snapshot). The cursor keeps its position, within
    /// the new text. KML that is not well-formed gives the text read before the error.
    void replaceWithKml(const QString& kml);

    /// @brief Replace the document content with the same text in other KML markup, as one
    ///        edit, the cursor and the view staying at their text
    /// @param kml The KML of the same characters, one for one, as the current content, such
    ///        as the text a plain text file keeps (a line break may become the end of a
    ///        paragraph)
    ///
    /// As replaceWithKml(), but the cursor stays at its character and the text at the top of
    /// the view stays there: the text and the cursor did not change, so the view does not go
    /// to the cursor.
    void replaceMarkupWithKml(const QString& kml);

    /// @brief Whether the content differs from the saved content: the one loaded by
    ///        fromKml(), or the one marked with setUnmodified()
    ///
    /// Only the content counts, not the edits made: a letter, a sentence or a paragraph
    /// typed and deleted again, an edit undone or formatting given and taken back leave the
    /// content as it was, so it is not modified.
    [[nodiscard]] bool isModified() const;

    /// @brief Mark the content now as the saved content (after saving it)
    void setUnmodified();

    // =========================================================================
    // Content Access (New Architecture API)
    // =========================================================================

    /// @brief Get the number of paragraphs in the document
    /// @return Paragraph count from QTextDocument
    [[nodiscard]] size_t paragraphCount() const;

    /// @brief Get the plain text of a specific paragraph
    /// @param index Paragraph index (0-based)
    /// @return Plain text of the paragraph, or empty if index out of range
    [[nodiscard]] QString paragraphPlainText(size_t index) const;

    /// @brief Get the full plain text of the document
    /// @return Concatenation of all paragraph texts with newlines; no-break spaces and the
    ///         line breaks in the paragraphs (QChar::LineSeparator) stay, as in
    ///         ChapterDocument::kmlToPlainText(); an object (a horizontal line, a break) is an
    ///         empty line
    [[nodiscard]] QString plainText() const;

    /// @brief Get total character count in the document
    /// @return Characters with spaces, without the paragraph and line breaks, cached per
    ///         paragraph like wordCount()
    [[nodiscard]] size_t characterCount() const;

    /// @brief Get total word count in the document
    /// @return Word count as defined by core::countText(). Counts are cached per
    ///         paragraph, so only paragraphs edited since the last call are counted.
    [[nodiscard]] size_t wordCount() const;

    /// @brief Get character count without spaces
    /// @return Non-space character count, cached per paragraph like wordCount()
    [[nodiscard]] size_t characterCountNoSpaces() const;

    /// @brief The word, character and paragraph counts of the whole text, in one pass over
    ///        the paragraphs' cached counts
    ///
    /// The paragraphs are those with text (core::countText()); paragraphCount() counts the
    /// empty ones too.
    [[nodiscard]] core::TextCounts textCounts() const;

    /// @brief The word, character and paragraph counts of the selected text (zeros without
    ///        one)
    ///
    /// A word cut by an edge of the selection counts as a word, and a paragraph as a
    /// paragraph when the selection has some of its text, as in Word and LibreOffice.
    [[nodiscard]] core::TextCounts selectionCounts() const;

    /// @brief Set what the counts take for a word (the settings' choice)
    ///
    /// The counts follow the new rules at once, and countsChanged() says they changed.
    void setWordCountRules(const core::WordCountRules& rules);

    /// @brief What the counts take for a word
    [[nodiscard]] const core::WordCountRules& wordCountRules() const { return m_wordCountRules; }

    /// @brief Get the underlying QTextDocument (read-only for accessibility)
    /// @return Pointer to the QTextDocument, or nullptr if not initialized
    /// @note This is primarily for accessibility interfaces (screen readers)
    [[nodiscard]] QTextDocument* textDocument() const;

    // =========================================================================
    // Scrolling
    // =========================================================================

    /// @brief Get the vertical scrollbar
    /// @return Pointer to the vertical scrollbar
    [[nodiscard]] QScrollBar* verticalScrollBar() const;

    /// @brief Get the current scroll offset
    /// @return Current scroll position in pixels
    [[nodiscard]] qreal scrollOffset() const;

    /// @brief Set the scroll offset
    /// @param offset New scroll position in pixels
    ///
    /// The offset is clamped to valid range [0, maxScrollOffset].
    void setScrollOffset(qreal offset);

    /// @brief Scroll by a delta amount with optional smooth animation
    /// @param delta Amount to scroll (positive = down, negative = up)
    /// @param animated If true, use smooth scrolling animation
    void scrollBy(qreal delta, bool animated = false);

    /// @brief Scroll to a specific offset with optional smooth animation
    /// @param offset Target scroll offset
    /// @param animated If true, use smooth scrolling animation
    void scrollTo(qreal offset, bool animated = false);

    /// @brief Check if smooth scrolling is enabled
    /// @return true if smooth scrolling is enabled
    /// @note Smooth scrolling is disabled by default for stability
    [[nodiscard]] bool isSmoothScrollingEnabled() const;

    /// @brief Enable or disable smooth scrolling
    /// @param enabled true to enable smooth scrolling
    void setSmoothScrollingEnabled(bool enabled);

    /// @brief Get smooth scrolling animation duration
    /// @return Animation duration in milliseconds
    [[nodiscard]] int smoothScrollDuration() const;

    /// @brief Set smooth scrolling animation duration
    /// @param duration Animation duration in milliseconds
    void setSmoothScrollDuration(int duration);

    // =========================================================================
    // Cursor Position (Phase 3.4)
    // =========================================================================

    /// @brief Get the current cursor position
    /// @return The cursor position in the document
    [[nodiscard]] CursorPosition cursorPosition() const;

    /// @brief Set the cursor position
    /// @param position The new cursor position
    ///
    /// The position is validated against the document:
    /// - Paragraph index is clamped to valid range
    /// - Character offset is clamped to paragraph length
    /// Emits cursorPositionChanged if position changes.
    void setCursorPosition(const CursorPosition& position);

    /// @brief Check if the cursor is currently visible (blink state)
    /// @return true if cursor should be drawn
    [[nodiscard]] bool isCursorVisible() const;

    /// @brief Enable or disable cursor blinking
    /// @param enabled true to enable blinking
    void setCursorBlinkingEnabled(bool enabled);

    /// @brief Check if cursor blinking is enabled
    /// @return true if cursor blinking is enabled
    [[nodiscard]] bool isCursorBlinkingEnabled() const;

    /// @brief Get the cursor blink interval
    /// @return Blink interval in milliseconds
    [[nodiscard]] int cursorBlinkInterval() const;

    /// @brief Set the cursor blink interval
    /// @param interval Blink interval in milliseconds
    void setCursorBlinkInterval(int interval);

    /// @brief Force cursor to visible state, restart blink timer and scroll to the cursor
    ///
    /// Call this after any cursor movement to ensure the cursor
    /// is visible immediately after the user action. A page wider than the view scrolls
    /// sideways too.
    void ensureCursorVisible();

    /// @brief Reset cursor blink timer without scrolling
    ///
    /// Used when cursor position is set to the same location (click on same spot).
    /// Resets blink state to visible and restarts timer, but does not adjust scroll.
    void resetCursorBlink();

    /// @brief The height of the cursor line in the view, as a part of the view's height
    /// @return The top of the line: 0 at the top edge of the view, 1 at its bottom edge, less
    ///         or more for a line above or below the view
    [[nodiscard]] qreal cursorLineViewHeight() const;

    /// @brief Scroll the cursor line to @p height in the view (see cursorLineViewHeight())
    ///
    /// The line stays fully in the view, off its edges, and the view does not scroll past the
    /// top and the bottom of the text. With typewriter scrolling the line goes to the focus
    /// height instead. Until the view is painted first, a new size of it (the panels around a
    /// new tab settle, as the bar of a file outside the book hides) puts the line at the height
    /// again, unless the cursor moved.
    void scrollCursorLineTo(qreal height);

    // =========================================================================
    // Cursor Navigation (Phase 3.6/3.7/3.8)
    // =========================================================================

    /// @brief Move cursor one character to the left
    ///
    /// If at the start of a paragraph (offset=0) and not the first paragraph,
    /// moves to the end of the previous paragraph.
    void moveCursorLeft();

    /// @brief Move cursor one character to the right
    ///
    /// If at the end of a paragraph and not the last paragraph,
    /// moves to the start of the next paragraph.
    void moveCursorRight();

    /// @brief Move cursor one line up
    ///
    /// Attempts to maintain the same visual X position (column).
    /// If at the first line, moves to paragraph start.
    void moveCursorUp();

    /// @brief Move cursor one line down
    ///
    /// Attempts to maintain the same visual X position (column).
    /// If at the last line, moves to paragraph end.
    void moveCursorDown();

    /// @brief Move cursor to previous word boundary (Ctrl+Left)
    ///
    /// Word boundaries are defined by whitespace and punctuation.
    /// If at paragraph start, moves to end of previous paragraph.
    void moveCursorWordLeft();

    /// @brief Move cursor to next word boundary (Ctrl+Right)
    ///
    /// Word boundaries are defined by whitespace and punctuation.
    /// If at paragraph end, moves to start of next paragraph.
    void moveCursorWordRight();

    /// @brief Move cursor to the start of its line on the screen (Home)
    void moveCursorToLineStart();

    /// @brief Move cursor to the end of its line on the screen (End)
    ///
    /// A line wrapped at a space ends before that space, so the cursor stays on the line.
    void moveCursorToLineEnd();

    /// @brief Move cursor to document start (Ctrl+Home)
    void moveCursorToDocStart();

    /// @brief Move cursor to document end (Ctrl+End)
    void moveCursorToDocEnd();

    /// @brief Move cursor one view height up (Page Up)
    ///
    /// The view scrolls by the same height, so the cursor keeps its place in the view. In
    /// page mode both move by one page: the previous page shows where this one was, the
    /// cursor on the same line of it.
    void moveCursorPageUp();

    /// @brief Move cursor one view height down (Page Down)
    ///
    /// The view scrolls by the same height, so the cursor keeps its place in the view. In
    /// page mode both move by one page: the next page shows where this one was, the cursor
    /// on the same line of it.
    void moveCursorPageDown();

    /// @brief Do what a key of the text does (see text_keys.h)
    ///
    /// keyPressEvent() calls it for the keys of the system the program runs on; the action
    /// of any system works on every one.
    /// @param action What the key does
    /// @param select A move extends the selection (the key with Shift) instead of dropping
    ///        it; Left and Right without it take the cursor to the start or the end of the
    ///        selection
    void performTextKey(TextKeyAction action, bool select = false);

    // =========================================================================
    // Selection (Phase 3.10/3.12)
    // =========================================================================

    /// @brief Get the current selection
    /// @return The selection range (may be empty)
    [[nodiscard]] SelectionRange selection() const;

    /// @brief Set the selection range
    /// @param range The new selection range
    void setSelection(const SelectionRange& range);

    /// @brief Clear the current selection
    void clearSelection();

    /// @brief Check if there is an active selection
    /// @return true if selection is not empty
    [[nodiscard]] bool hasSelection() const;

    /// @brief Get the selected text
    /// @return The selected text, or empty string if no selection
    [[nodiscard]] QString selectedText() const;

    /// @brief Select all text in the document (Ctrl+A)
    void selectAll();

    /// @brief Select the word at the cursor (Edit > Select Word), as a double click does
    void selectWord();

    /// @brief Select the paragraph at the cursor (Edit > Select Paragraph), as a triple click
    ///        does
    void selectParagraph();

    // =========================================================================
    // Text Input (Phase 4.1 - 4.4)
    // =========================================================================

    /// @brief Insert text at the current cursor position
    /// @param text The text to insert
    ///
    /// If there is an active selection, it is deleted first (replace behavior).
    /// The cursor moves to the end of the inserted text.
    void insertText(const QString& text);

    /// @brief Delete the currently selected text
    /// @return true if text was deleted, false if no selection
    ///
    /// After deletion, the cursor is positioned at the start of the former selection. The
    /// annotations of the deleted text stay on its place.
    bool deleteSelectedText();

    /// @brief The text from @p at to its end as KML, with the annotations anchored in it and
    ///        its notes (Book > Chapter Break: the text of the new chapter)
    /// @return Empty when nothing follows @p at
    [[nodiscard]] QString kmlFrom(const CursorPosition& at) const;

    /// @brief Take the text from @p at to its end away, as one undo step, with the annotations
    ///        anchored in it (Book > Chapter Break: they go with it to the new chapter)
    ///
    /// At the start of a paragraph after a paragraph of text the end of that paragraph goes
    /// too, so that the text ends with it, not with an empty paragraph. The cursor ends at the
    /// end of the text.
    /// @return false in a read-only text, or when nothing follows @p at
    bool removeTextFrom(const CursorPosition& at);

    /// @brief Undo the last step, which took the text to another text (removeTextFrom()):
    ///        the text comes back, and its words are not written (movingStarted())
    void undoMovedText();

    /// @brief Take the selection away as one undo step, with the annotations anchored in it,
    ///        and leave the clipboard as it is (Edit > Cut to Clippings: the annotations go with
    ///        the text to the clipping, as Cut takes them to the clipboard)
    /// @param moved The words go to another text and are not deleted: the step, its undo and
    ///        its redo are moving (movingStarted()), as Book > Chapter Break is
    /// @return false in a read-only text or without a selection
    bool takeSelection(bool moved);

    /// @brief The level of undo of the text as it is: one for each step undo() takes back
    ///        (Edit > Cut to Clippings follows its step with it)
    [[nodiscard]] int undoLevel() const { return m_undoLevel; }

    /// @brief Whether the change being made now (contentChanged()) is the writer's own
    ///        writing, which the statistics of writing count
    ///
    /// Writing is typing (the characters, the input method, Tab, Enter), deleting with the
    /// keys, Cut, Edit > Delete, a cut to the clippings that deletes (takeSelection()), the
    /// text of a note written in its frame (HandWriting), and Undo and Redo of those steps.
    /// Nothing else is: a caption, an image, a table, a field, a clipping, a replacement, a
    /// format, a style, a version, a text loaded, nor Undo and Redo of those steps (test of
    /// 22.11: the graph of writing shows the writing only). A paste is counted apart
    /// (pastingStarted()).
    [[nodiscard]] bool isWriting() const { return m_handWriting; }

    /// @brief While it lives, the changes made to the editor are the writer's own writing
    ///        (isWriting()), and so are their undo levels: the text of a note written in its
    ///        frame, put into the text when the frame closes
    class HandWriting {
    public:
        /// @brief The writer's own writing in @p editor, until it is destroyed
        explicit HandWriting(BookEditor& editor) : m_writing(editor.m_handWriting, true) {}

    private:
        QScopedValueRollback<bool> m_writing;
    };

    /// @brief What the break of scene @p scene (from 1: the first scene break of the text) says
    ///        of its scene: its title, description... (sceneBreakAttributeNames())
    /// @return None for a break without them, or when the text has no such break
    [[nodiscard]] SceneBreakAttributes sceneAttributes(int scene) const;

    /// @brief Give the break of scene @p scene (from 1) @p attributes, as one undo step
    /// @return false in a read-only text, or when the text has no such break
    bool setSceneAttributes(int scene, const SceneBreakAttributes& attributes);

    /// @brief Put the cursor at the start of scene @p scene and show its line in the middle of
    ///        the view: 0 is the start of the text, from 1 the paragraph after a scene break
    /// @return false when the text has no such scene
    bool goToScene(int scene);

    /// @brief Insert a newline, splitting the paragraph at cursor position
    ///
    /// If there is an active selection, it is deleted first.
    /// The cursor moves to the start of the new paragraph. Without a selection autocorrect
    /// then changes the last word of the paragraph Enter ended, or the paragraph into a
    /// scene break or a line ("***", "---"), as an undo step of its own (see typeText()).
    void insertNewline();

    /// @brief Start a new line in the paragraph (Shift+Enter), as Word's line break
    ///
    /// The break is a QChar::LineSeparator in the paragraph's text (<br/> in KML), so the
    /// lines keep the paragraph's format and spacing. It replaces the selection, and the
    /// cursor goes to the start of the new line. The break and the text typed after it are
    /// one undo step, apart from the text typed before it. Autocorrect sees the break as a
    /// space that ends a word.
    void insertLineBreak();

    /// @brief Insert characters chosen by a command or a window (Insert > Special Character...,
    ///        Insert > Formatting Character), in place of the selection
    ///
    /// They are an undo step of their own, apart from the text typed before them, and
    /// autocorrect does not change them: "--" inserted stays two hyphens. Next to an object
    /// they get a paragraph of their own, as typed text does.
    void insertCharacters(const QString& characters);

    /// @brief Type text at the cursor, as the keyboard and the input methods do: the text goes
    ///        in as insertText() puts it, and autocorrect changes what was typed
    ///
    /// Each quotation mark, apostrophe, space and punctuation mark that ends a word goes in
    /// as typed alone, so autocorrect sees it with the text before it (an input method can
    /// commit several characters at once). A change of autocorrect is an undo step of its
    /// own: undoing it right after brings back the typed characters, with the cursor after
    /// them. In a paragraph whose spelling is not checked (the style Code) nothing changes.
    void typeText(const QString& text);

    /// @brief What autocorrect changes in the text as it is typed (typeText()); everything,
    ///        until it is set
    void setAutoCorrect(const AutoCorrectOptions& options);

    /// @brief What autocorrect changes in the text as it is typed
    [[nodiscard]] const AutoCorrectOptions& autoCorrect() const { return m_autoCorrect; }

    /// @brief Where the editor asks for the language of its text when autocorrect puts in
    ///        quotation marks: an ISO 639 code, with or without a country ("pl", "pl_PL").
    ///        Without it, or for an empty code, the marks are English.
    void setTextLanguage(std::function<QString()> language);

    /// @brief Delete character before cursor (Backspace)
    ///
    /// If there is a selection, deletes the selection.
    /// If at paragraph start, merges with previous paragraph.
    /// Otherwise, deletes the character before cursor.
    void deleteBackward();

    /// @brief Delete character after cursor (Delete key)
    ///
    /// If there is a selection, deletes the selection.
    /// If at paragraph end, merges with next paragraph.
    /// Otherwise, deletes the character after cursor.
    void deleteForward();

    // =========================================================================
    // Undo/Redo (Phase 4.8)
    // =========================================================================

    /// @brief Check if undo is available
    /// @return true if there are commands to undo
    [[nodiscard]] bool canUndo() const;

    /// @brief Check if redo is available
    /// @return true if there are commands to redo
    [[nodiscard]] bool canRedo() const;

    /// @brief Undo the last command
    void undo();

    /// @brief Redo the last undone command
    void redo();

    /// @brief Whether the writer's Undo (Edit > Undo, its keys) can do something: a step of
    ///        all the texts it changed (setSharedHistory()) or of this text
    bool canUndoCommand() const;

    /// @brief Whether the writer's Redo can do something, as canUndoCommand()
    bool canRedoCommand() const;

    /// @brief The writer's Undo: while the last step of this text is a step of more texts
    ///        (Replace All in Book), it is undone in all of them; else undo()
    void undoCommand();

    /// @brief The writer's Redo, as undoCommand()
    void redoCommand();

    /// @brief The steps of more texts than this one its Undo and Redo do while they are its
    ///        last (undoCommand()); nullptr: none. It is taken off before it goes
    void setSharedHistory(SharedHistory* history) { m_sharedHistory = history; }

    /// @brief The history of setSharedHistory()
    SharedHistory* sharedHistory() const { return m_sharedHistory; }

    /// @brief Undo the last step for good: it cannot be redone
    ///
    /// For a step the writer did not mean to make, e.g. an annotation added and left
    /// without text.
    void undoWithoutRedo();

    /// @brief Clear the undo stack
    void clearUndoStack();

    // =========================================================================
    // Clipboard (Phase 4.13-4.16)
    // =========================================================================

    /// @brief Copy selected content to clipboard (Ctrl+C)
    ///
    /// Copies selection as KML (native), HTML, and plain text formats.
    /// Does nothing if no selection.
    void copy() const;

    /// @brief Cut selected content to clipboard (Ctrl+X)
    ///
    /// Copies selection to clipboard and deletes it, as one undo step.
    /// Does nothing if no selection.
    void cut();

    /// @brief Paste content from clipboard (Ctrl+V)
    ///
    /// Inserts the clipboard content at the cursor, replacing the selection, as one undo
    /// step - see insertFromMimeData().
    void paste();

    /// @brief Paste the clipboard in a paste mode, whatever the setting says (Edit > Paste
    ///        with Source Formatting, Paste and Merge Formatting, Paste Text Only)
    ///
    /// As paste(), with text from other programs read as @p mode says. Without formatting
    /// (PasteMode::Text) text copied in Kalahari comes as its plain text too.
    void pasteAs(PasteMode mode);

    /// @brief The forms Edit > Paste Special... can paste MIME data in here, in their order:
    ///        the KML of text copied in Kalahari, the HTML (with the formatting of the source,
    ///        merged) and the text, where it has text to insert, and a picture or files of
    ///        pictures, where the text keeps images; none in a read-only text
    std::vector<PasteForm> pasteFormsOf(const QMimeData* source) const;

    /// @brief Edit > Paste Special...: insert MIME data in a form at the cursor, replacing
    ///        the selection, as one undo step, as the paste of that form of it alone does;
    ///        nothing in a form pasteFormsOf() does not give
    void insertInForm(const QMimeData* source, PasteForm form);

    /// @brief insertInForm() of the clipboard
    void pasteInForm(PasteForm form);

    /// @brief Clipboard content of the selection: KML (native), HTML and plain text
    /// @return New MIME data, or nullptr without a selection
    [[nodiscard]] std::unique_ptr<QMimeData> createMimeDataFromSelection() const;

    /// @brief Insert MIME data at the cursor, replacing the selection, as one undo step
    ///
    /// Kalahari content (KML) keeps its formatting. Paragraphs inserted whole keep their
    /// alignment, while the paragraph the content goes into keeps its own. Text from other
    /// programs comes as the paste mode reads its HTML (see setPasteMode()); in
    /// PasteMode::Merge and PasteMode::Text it takes the formatting of the insertion point.
    /// @param source MIME data to insert (nothing happens for nullptr)
    void insertFromMimeData(const QMimeData* source);

    /// @brief How text from other programs is pasted and dropped; PasteMode::Merge until it
    ///        is set
    void setPasteMode(PasteMode mode);

    /// @brief How text from other programs is pasted and dropped
    [[nodiscard]] PasteMode pasteMode() const { return m_pasteMode; }

    /// @brief Insert dropped MIME data at a position and select it, as one undo step
    ///
    /// The content is inserted as insertFromMimeData() does. With @p moveSelection the
    /// content is the selected text, which leaves its old place in the same undo step.
    /// @param source MIME data to insert
    /// @param position Drop point
    /// @param moveSelection Whether the selected text moves to the drop point
    /// @return false if nothing was dropped: the content cannot be inserted, or the
    ///         selection would move onto itself
    bool dropMimeData(const QMimeData* source, const CursorPosition& position, bool moveSelection);

    /// @brief Check if paste is available
    /// @return true if clipboard has compatible content
    [[nodiscard]] bool canPaste() const;

    // =========================================================================
    // Formatting (Phase 7.2)
    //
    // As in Word and LibreOffice, a character format goes on the selection; without one, on
    // the word the cursor is inside of, else on the text typed next at the cursor, until
    // the cursor moves.
    // =========================================================================

    /// @brief Toggle bold on the selection, the word with the cursor or the text typed next
    void toggleBold();

    /// @brief Toggle italic on the selection, the word with the cursor or the text typed next
    void toggleItalic();

    /// @brief Toggle underline on the selection, the word with the cursor or the text typed
    ///        next
    void toggleUnderline();

    /// @brief Toggle strikethrough on the selection, the word with the cursor or the text
    ///        typed next
    void toggleStrikethrough();

    /// @brief Whether all of the selection is bold, or the text typed at the cursor would be
    [[nodiscard]] bool isBold() const;

    /// @brief Whether all of the selection is italic, or the text typed at the cursor would be
    [[nodiscard]] bool isItalic() const;

    /// @brief Whether all of the selection is underlined, or the text typed at the cursor
    ///        would be
    [[nodiscard]] bool isUnderline() const;

    /// @brief Whether all of the selection is struck through, or the text typed at the cursor
    ///        would be
    [[nodiscard]] bool isStrikethrough() const;

    /// @brief Take off the formatting given by hand (Format > Clear Formatting), as one undo
    ///        step
    ///
    /// The selection, else the word with the cursor, loses bold, italic, underline,
    /// strikethrough, sub- and superscript, its own font and size and its colors; without
    /// either, the text typed next is without the inline formats (bold to superscript). The
    /// paragraphs of the selection or the cursor lose their own alignments and have those of
    /// their styles. The styles of the paragraphs, the annotations and the objects stay.
    void clearFormatting();

    // =========================================================================
    // Font of the selection, the word with the cursor or the text typed next. The editor's
    // own font stays: it is the one of the settings (editor.fontFamily, editor.fontSize).
    // =========================================================================

    /// @brief Set the font family of the selection, the word with the cursor or the text
    ///        typed next
    /// @param family The font family name
    void setSelectionFontFamily(const QString& family);

    /// @brief Set the font size of the selection, the word with the cursor or the text typed
    ///        next
    /// @param pointSize The font size in points
    void setSelectionFontSize(int pointSize);

    /// @brief The font family of the text typed at the cursor
    /// @return Its own family, or the editor's
    [[nodiscard]] QString currentFontFamily() const;

    /// @brief The font size of the text typed at the cursor
    /// @return Its own size in points, or the editor's
    [[nodiscard]] int currentFontSize() const;

    // =========================================================================
    // More of the character formatting (character_format.h): on the selection, the word
    // with the cursor or the text typed next, each change as one undo step
    // =========================================================================

    /// @brief Format > Superscript (Ctrl+Shift+P), toggled as bold is; it takes Subscript off
    void toggleSuperscript();
    /// @brief Format > Subscript (Ctrl+Shift+B), toggled as bold is; it takes Superscript off
    void toggleSubscript();

    /// @brief Format > Small Caps (Ctrl+Shift+K), toggled as bold is: how the letters are shown,
    ///        the text stays as typed; it takes All Caps off
    void toggleSmallCaps();
    /// @brief Format > All Caps (Ctrl+Shift+A), toggled as Small Caps is; it takes Small Caps off
    void toggleAllCaps();

    /// @brief Whether all of the selection is raised (superscript), or the text typed at the cursor
    ///        would be
    [[nodiscard]] bool isSuperscript() const;
    /// @brief Whether all of the selection is lowered (subscript), or the text typed at the cursor
    ///        would be
    [[nodiscard]] bool isSubscript() const;
    /// @brief Whether all of the selection is in small capitals, or the text typed at the cursor
    ///        would be
    [[nodiscard]] bool isSmallCaps() const;
    /// @brief Whether all of the selection is in capitals, or the text typed at the cursor would be
    [[nodiscard]] bool isAllCaps() const;

    /// @brief The character formatting of the selection, else of the text typed at the
    ///        cursor (Format > Font): a part not the same in all of the selection has no
    ///        value; the font and size are the editor's where the text has none of its own
    [[nodiscard]] CharacterFormat shownCharacterFormat() const;

    /// @brief Format > Font and the color submenus: give the parts of @p changes that have a
    ///        value to the selection, the word with the cursor or the text typed next
    void applyCharacterFormat(const CharacterFormat& changes);

    /// @brief Format > Change Case: the letters of the selection, else of the word with the
    ///        cursor, in another case; their formats and annotations stay
    void changeCase(CaseChange change);

    /// @brief Format > Copy Formatting: remember the character formatting of the start of
    ///        the selection, else of the text typed at the cursor, and the style, own
    ///        formatting and alignment of its paragraph, for all the editors
    void copyFormatting();

    /// @brief Whether Copy Formatting has remembered formatting
    static bool hasCopiedFormatting();

    /// @brief Format > Paste Formatting: the selection, the word with the cursor or the text
    ///        typed next gets the remembered character formatting in place of its own; the
    ///        paragraphs the selection holds whole get the remembered paragraph formatting
    void pasteFormatting();

    // =========================================================================
    // Paragraph Alignment
    // =========================================================================

    /// @brief Set left alignment on current paragraph
    void setAlignLeft();

    /// @brief Set center alignment on current paragraph
    void setAlignCenter();

    /// @brief Set right alignment on current paragraph
    void setAlignRight();

    /// @brief Set justify alignment on current paragraph
    void setAlignJustify();

    /// @brief Get the alignment the current paragraph is shown with
    /// @return Its own alignment, else the one of its style, else DEFAULT_PARAGRAPH_ALIGNMENT
    [[nodiscard]] Qt::Alignment currentAlignment() const;

    // =========================================================================
    // Paragraph styles and the objects of the text (a horizontal line, the scene and page
    // breaks)
    // =========================================================================

    /// @brief Give every paragraph of style @p from the style @p to, as one undo step that
    ///        brings back the cursor (a style of the book deleted: its paragraphs go to its
    ///        base style)
    /// @return The number of paragraphs that changed; 0 changes nothing and makes no step
    int replaceParagraphStyle(const QString& from, const QString& to);

    /// @brief How many paragraphs of the text are in each style (Normal: NORMAL_STYLE_ID), as
    ///        paragraphStyleCounts() counts them in KML
    [[nodiscard]] QHash<QString, int> paragraphStyleCounts() const;

    /// @brief The formatting the paragraph at the cursor has of its own, over its style, as
    ///        the properties of a style (paragraph_styles.h): its own indents, spacing, line
    ///        spacing (a multiple), breaks and alignment, and the font, size, bold, italic and
    ///        underline all of its text has of its own; the size in the points of the styles
    /// @return Nothing at an object or without a text
    [[nodiscard]] QVariantMap ownStyleProperties() const;

    /// @brief Give the paragraphs of the cursor or the selection the style @p styleId without
    ///        their own formatting of the properties @p taken, as one undo step: a new style
    ///        took that formatting from the paragraph at the cursor (ownStyleProperties()), so
    ///        the style gives it to them now
    void applyNewParagraphStyle(const QString& styleId, const QStringList& taken);

    /// @brief Set the styles of the book (of its type package and its own): every paragraph is
    ///        shown in its style, and Enter at the end of one starts the style that follows it;
    ///        paragraphStylesChanged() tells of a change
    void setParagraphStyles(const ParagraphStyleSet& styles);

    /// @brief The styles of the book
    [[nodiscard]] const ParagraphStyleSet& paragraphStyles() const { return m_paragraphStyles; }

    /// @brief The style of the paragraph at the cursor: the id its format has (also of a
    ///        style the book does not have); empty at an object
    [[nodiscard]] QString currentParagraphStyle() const;

    /// @brief Put the paragraph at the cursor, or the selected ones, in a style, as one undo
    ///        step; the objects among them stay as they are
    void applyParagraphStyle(const QString& styleId);

    /// @brief The style of the selected paragraphs when they all have it, else empty
    ///
    /// Without a selection the style of the paragraph at the cursor (currentParagraphStyle()).
    /// The objects among the paragraphs do not count; a selection of objects only has none.
    [[nodiscard]] QString selectedParagraphStyle() const;

    // =========================================================================
    // Tab guides (tab_guides.h): dashed lines down the text that a Tab aligns it to
    // =========================================================================

    /// @brief The tab guides of the text: millimetres from its left edge, in order
    [[nodiscard]] std::vector<double> tabGuides() const;

    /// @brief Give the text its tab guides (normalizedTabGuides()) as one undo step, which
    ///        changes the text (isModified()); refused in a text only read
    /// @return Whether they changed
    bool setTabGuides(const std::vector<double>& guides);

    /// @brief Where the cursor is: millimetres from the left edge of the text; nothing without
    ///        a text
    [[nodiscard]] std::optional<double> cursorMillimetres() const;

    /// @brief Format > Align Text > Set or Remove Tab Guide: the guide at the cursor (closer than
    ///        TAB_GUIDE_MIN_GAP_MM) taken away, or else a new one there, on a step
    TabGuideOutcome toggleTabGuideAtCursor();

    /// @brief Format > Align Text > Move Tab Guide Left / Right: the guide nearest the cursor
    ///        @p steps steps (TAB_GUIDE_STEP_MM) right, left when negative, not past the
    ///        guides beside it (TAB_GUIDE_MIN_GAP_MM) nor the edges of the text. While the
    ///        cursor stays, the next move takes the same guide, though another one is nearer.
    TabGuideOutcome moveTabGuide(int steps);

    /// @brief Format > Align Text > Remove All Tab Guides
    TabGuideOutcome clearTabGuides();

    /// @brief The object at the cursor (a horizontal line, a break); None in a paragraph of
    ///        text
    [[nodiscard]] TextObject currentObject() const;

    /// @brief Insert an object at the cursor, replacing the selection, as one undo step
    ///
    /// It gets a paragraph of its own; the cursor goes after it (see insertObject()).
    void insertTextObject(TextObject object);

    // =========================================================================
    // Lists and the indents of paragraphs (text_lists.h, paragraph_format.h)
    //
    // Each change is one undo step that brings back the cursor and selection it was made
    // with; the objects among the paragraphs stay as they are.
    // =========================================================================

    /// @brief Format > Numbering (F12) and Bullets (Shift+F12): make the paragraph at the
    ///        cursor, or the selected ones, items of a list of the kind, or take them out of
    ///        their lists
    ///
    /// When all of them are items of the kind with numbers or bullets, they leave their
    /// lists. Otherwise they all become items: of the list of the kind one of them is in,
    /// else of the list of the kind right before or after them, else of a new one (with the
    /// formats of newListDefinition()). An item keeps its level.
    void toggleList(ListKind kind);

    /// @brief The formats a new list of a kind gets (F12, Shift+F12, a list started by
    ///        autocorrect): the default set of the kind (Settings > Editor > Lists)
    [[nodiscard]] const ListDefinition& newListDefinition(ListKind kind) const;

    /// @brief Give the new lists of a kind these formats
    void setNewListDefinition(ListKind kind, const ListDefinition& definition);

    /// @brief The kind of the list item at the cursor; nothing outside a list and for an
    ///        item without a number or bullet
    [[nodiscard]] std::optional<ListKind> currentListKind() const;

    /// @brief The list item at the cursor (also one without a number); nothing outside a list
    [[nodiscard]] std::optional<ListItem> currentListItem() const;

    /// @brief The number of the list item at the cursor; -1 outside a list and for an item
    ///        without a number
    [[nodiscard]] int currentListNumber() const;

    /// @brief Format > Increase Indent: the list items go one level down (Tab), the other
    ///        paragraphs a step of the indent (1.25 cm) to the right
    void increaseIndent();

    /// @brief Format > Decrease Indent: the list items go one level up (Shift+Tab), the other
    ///        paragraphs a step of the indent to the left (not past the edge of the text)
    void decreaseIndent();

    /// @brief Restart at 1: the item at the cursor gets the first number of its level, the
    ///        next ones go on from it
    void restartNumbering();

    /// @brief Continue Numbering: the item at the cursor loses its own number; the first item
    ///        of a list joins its list with the list of the kind before it
    void continueNumbering();

    /// @brief Whether Continue Numbering changes the item at the cursor
    [[nodiscard]] bool canContinueNumbering() const;

    /// @brief Set Numbering Value: the item at the cursor gets the number, the next ones go
    ///        on from it
    void setNumberingValue(int value);

    /// @brief Format > Bullets and Numbering: the lists of the selected paragraphs get the
    ///        formats of the levels; a paragraph outside a list becomes an item of the first
    ///        of them, or of a new list
    void applyListDefinition(const ListDefinition& definition);

    /// @brief The formatting the paragraph at the cursor is shown with, in points: its own
    ///        over its style's (Format > Paragraph)
    [[nodiscard]] ParagraphFormat shownParagraphFormat() const;

    /// @brief Format > Paragraph: give the parts of @p changes that have a value to the
    ///        paragraph at the cursor, or the selected ones, and the alignment, if given
    ///
    /// A part equal to the one the paragraph's style gives it is not kept as its own.
    void applyParagraphFormat(const ParagraphFormat& changes,
                              std::optional<Qt::Alignment> alignment = std::nullopt);

    // =========================================================================
    // Links (text_link.h)
    // =========================================================================

    /// @brief What Insert > Link (Ctrl+K) changes at the cursor
    ///
    /// The link the cursor is on (linkAtPosition()) or the one the selection lies in: the
    /// dialog edits it. Else the selection, which becomes a link; its text can be changed
    /// only within one paragraph and without objects. Without either, a new link goes in at
    /// the cursor.
    [[nodiscard]] LinkTarget linkTarget() const;

    /// @brief Make the text of a target a link to an address, as one undo step
    ///
    /// Text the target cannot change, or that stays as it is, keeps its place and formatting.
    /// Else the new text takes the place of the target's, in the format of its first
    /// character (at the cursor, of the text typed there); an empty one is the address as
    /// written. The cursor goes after the link.
    /// @param target What linkTarget() gave
    /// @param text The text the link shows
    /// @param address The address as written (normalizedLinkAddress() makes it the link's)
    /// @return false for an empty address, or in a read-only text (changeRefused())
    bool setLink(const LinkTarget& target, const QString& text, const QString& address);

    /// @brief Take the links off the text of a target, as one undo step; the text stays
    /// @return false when it has none, or in a read-only text (changeRefused())
    bool removeLink(const LinkTarget& target);

    /// @brief The link of the character under a point of the widget
    [[nodiscard]] std::optional<TextLink> linkAt(const QPointF& widgetPos) const;

    // =========================================================================
    // Notes: footnotes and endnotes (text_footnotes.h, book_editor_notes.cpp)
    // =========================================================================

    /// @brief Insert > Footnote (Alt+Shift+F), Endnote (Alt+Shift+E): a new note's number at
    ///        the cursor (after the selection), its text empty, as one undo step
    ///
    /// The cursor goes after the number. The text written in the note's frame joins the step
    /// (setNoteContent() with joinInsertion), and Esc on the new note undoes it
    /// (cancelNewNote()).
    /// @return The new note's id; empty when none was inserted (a read-only text)
    QString insertNote(NoteKind kind);

    /// @brief The note with an id at its place (std::nullopt: none)
    [[nodiscard]] std::optional<NotePlace> noteOf(const QString& id) const;

    /// @brief The number a note shows ("3", "ii"); empty: no note with the id
    [[nodiscard]] QString noteNumber(const QString& id) const;

    /// @brief The note whose number is at the cursor: just before it, or selected alone
    ///        (std::nullopt: none)
    [[nodiscard]] std::optional<NotePlace> noteAtCursor() const;

    /// @brief The note whose number or text is at a point of the widget (std::nullopt: none)
    [[nodiscard]] std::optional<NotePlace> noteAt(const QPointF& widgetPos) const;

    /// @brief The place of a note's text under a point of the widget, as a range of no length
    ///        (std::nullopt: none there, or the text of another text's endnote)
    [[nodiscard]] std::optional<NoteRange> notePlaceAt(const QPointF& widgetPos) const;

    /// @brief Give a note the text written in its frame (KML of its paragraphs), as one undo
    ///        step
    /// @param joinInsertion true: the text joins the step of the note's insertion, when
    ///        nothing was done since (insertNote()); the note is no longer new after it
    /// @return false without the note, or in a read-only text; true also when the text stays
    bool setNoteContent(const QString& id, const QString& content, bool joinInsertion = false);

    /// @brief Esc on a new note: its insertion undone, and not redone; the note goes anyway
    ///        when something was done since
    void cancelNewNote(const QString& id);

    /// @brief Undo in the frame of a new note past what is written in it: its insertion undone
    ///        as a step of Undo, which Redo does again (as in Word and LibreOffice); the note
    ///        goes anyway when something was done since
    void undoNewNote(const QString& id);

    /// @brief Make a footnote an endnote, or an endnote a footnote, as one undo step
    bool setNoteKind(const QString& id, NoteKind kind);

    /// @brief Delete a note, its number with its text, as one undo step
    bool removeNote(const QString& id);

    /// @brief Where a note's text is in the editor: under its paragraph (or table) or after
    ///        the last paragraph in the continuous views, at the bottom of its page or after
    ///        the last line in the page view (its first part); empty when it is not laid out
    [[nodiscard]] QRectF noteRect(const QString& id) const;

    /// @brief The frame over a note in the continuous views makes room for itself: the note
    ///        takes @p height pixels of the editor under its paragraph; 0: its own height
    void setNoteFrameRoom(const QString& id, qreal height);

    /// @brief Scroll a note's text into view (its frame), the cursor's line kept in view when
    ///        both fit
    void scrollToNote(const QString& id);

    /// @brief The cursor after a note's number, in view (an endnote of another text clicked at
    ///        the end of the book)
    /// @return false without the note
    bool goToNote(const QString& id);

    /// @brief Select a range of a note's text: the note's number is selected in the text and
    ///        the range shown selected in the note's text, scrolled into view (a match of the
    ///        search, a misspelled word gone to); a selection other than the number takes it
    ///        away
    /// @return false without the note
    bool selectNoteRange(const NoteRange& range);

    /// @brief The range of a note's text shown selected (selectNoteRange()); std::nullopt: none
    [[nodiscard]] const std::optional<NoteRange>& noteSelection() const { return m_noteSelection; }

    /// @brief Put @p text in the place of a range of a note's text (a word chosen for a
    ///        misspelled one), in the formatting of its first character, as one undo step
    /// @return false without the note or the range, or in a read-only text
    bool replaceInNote(const NoteRange& range, const QString& text);

    /// @brief The font a note's text is written in, in its frame: the text's, as tall as the
    ///        editor shows it now
    [[nodiscard]] QFont noteFrameFont() const;

    /// @brief The name of a note with its number, in its frame, its tooltip and its menu
    ///        ("Footnote 3", "Endnote ii")
    static QString noteTitle(NoteKind kind, const QString& number);

    /// @brief What the numbers of the notes depend on outside the text: the book's numbering,
    ///        the notes before it, the endnotes of the book after its last paragraph
    ///        (FootnoteCoordinator)
    void setFootnoteContext(const FootnoteContext& context);

    /// @brief What setFootnoteContext() gave (by default: 1, 2, 3 and i, ii, iii from 1)
    [[nodiscard]] const FootnoteContext& footnoteContext() const;

    /// @brief The notes of the text, in text order (notesChanged())
    [[nodiscard]] std::vector<Footnote> noteList() const;

    // =========================================================================
    // Images (text_images.h, image_store.h)
    //
    // An image's file is named relative to the book's main folder; a new image is copied
    // into the book's folder of images. Each change is one undo step, which brings back the
    // cursor and selection it was made with.
    // =========================================================================

    /// @brief Set the book's main folder: the files of the images are found in it, and new
    ///        images go into its folder of images; empty: none (every image is shown as a
    ///        missing file, and none can be inserted). Set it before the content.
    void setImagesFolder(const QString& folder);

    /// @brief The book's main folder of the images; empty: none
    [[nodiscard]] QString imagesFolder() const;

    /// @brief The text is saved in another folder (Save As of a file): the files of its images
    ///        are copied into that folder's folder of images, which the images name from now
    ///        on (where a name there is taken by another picture, the image names the copy's)
    void moveImagesFolder(const QString& folder);

    /// @brief The files of the images: their sizes and pictures
    [[nodiscard]] const std::shared_ptr<ImageStore>& imageStore() const { return m_imageStore; }

    /// @brief Whether an image can be inserted: the text can be changed and has a folder
    ///        for its images
    [[nodiscard]] bool canInsertImage() const;

    /// @brief Insert > Image...: copy a file into the folder of images and insert its image
    ///        at the cursor, replacing the selection, as one undo step
    ///
    /// The image gets its file's own width (never wider than the line), or the width of the
    /// settings (NewImageOptions); a file with more dots per inch at that width than the
    /// settings allow is copied smaller. The image goes in a paragraph of its own, aligned as
    /// the settings say, and is selected.
    /// @param caption Its caption, as the writer chose it at Insert > Image... (not shown:
    ///        none); std::nullopt: the numbered caption of the settings
    ///        (NewImageOptions::captionLabel), or none
    /// @return false when the file could not be copied or is not an image, without a folder
    ///         of images, or in a read-only text (changeRefused())
    bool insertImageFile(const QString& path,
                         const std::optional<ImageCaption>& caption = std::nullopt);

    /// @brief The width in pixels of the copy of a file inserted at the cursor now: fewer than
    ///        the file's when it has more dots per inch at its width in the text than
    ///        NewImageOptions::maxDpi; 0: the file as it is (no limit, a drawing, a file that
    ///        is not an image, a text not laid out yet)
    [[nodiscard]] int newImageCopyWidth(const QString& path) const;

    /// @brief Insert a picture (pasted, a screenshot) saved as a PNG file in the folder of
    ///        images, as insertImageFile() inserts a file
    bool insertPicture(const QImage& picture);

    /// @brief Insert an image of the book's folder at the cursor, as insertImageFile() does,
    ///        with its caption as insertImageFile() gives it
    bool insertImage(const ImageProperties& image,
                     const std::optional<ImageCaption>& caption = std::nullopt);

    /// @brief The image the selection is (exactly one image): its position in the document
    [[nodiscard]] std::optional<int> selectedImage() const;

    /// @brief The image under a point of the widget: its position in the document
    [[nodiscard]] std::optional<int> imagePositionAt(const QPointF& widgetPos) const;

    /// @brief Select the image at a position of the document (its character)
    void selectImage(int position);

    /// @brief The rectangle of the image at a position, in the widget (laid out, in view or
    ///        not); std::nullopt: no image there
    [[nodiscard]] std::optional<QRectF> imageRect(int position) const;

    /// @brief Give the image at a position other properties, as one undo step
    /// @return false when there is no image there, nothing changes, or in a read-only text
    bool setImageProperties(int position, const ImageProperties& image);

    /// @brief Original Size: the image at a position gets its file's own width
    bool setImageOriginalSize(int position);

    /// @brief Resize the image at a position as a dragged handle does: @p width wide in the
    ///        layout's pixels (its height in proportion), kept in its own unit
    ///        (KalahariTextDocumentLayout::imageOfWidth()), as one undo step
    bool setImageLayoutWidth(int position, qreal width);

    /// @brief Image > Rotate: turn the image at a position by quarter turns, clockwise for
    ///        a positive number, as one undo step; an image of its own height turns its
    ///        shape with it (its height becomes its width)
    bool rotateImage(int position, int quarters);

    /// @brief Image > Rotate > Flip Horizontally or Vertically: mirror the image at a
    ///        position as it is shown, as one undo step
    bool flipImage(int position, Qt::Orientation orientation);

    /// @brief Image > Filter: the filter of the image at a position, as one undo step
    bool setImageFilter(int position, ImageFilter filter);

    /// @brief Whether the text can flow around the image at a position: it is alone in its
    ///        paragraph, outside a table (holdsImageAlone())
    bool canWrapImage(int position) const;

    /// @brief Image > Wrap Text: how the text flows around the image at a position, as one
    ///        undo step (canWrapImage(); ImageWrap::Inline any image)
    bool setImageWrap(int position, ImageWrap wrap);

    /// @brief Image > Filter > Same Filter for All Images...: every image of the text in a
    ///        filter (with Black and White its threshold), as one undo step
    /// @return How many images changed; 0 also in a read-only text
    int setAllImagesFilter(ImageFilter filter, int threshold);

    /// @brief Ctrl+] and Ctrl+[: the image at a position larger or smaller by a part of its
    ///        width (IMAGE_KEY_RESIZE), in proportion, in its own unit and within its line,
    ///        as one undo step; a label beside it shows its new width for a moment
    /// @param larger true: larger; false: smaller
    bool resizeImageByStep(int position, bool larger);

    /// @brief Image > Crop: marks at the sides and corners of the image at a position, which
    ///        cut its sides off where they are dragged; the cut parts show faint around it
    ///
    /// Enter, or a click outside the image, crops it as one undo step (the rest of the
    /// picture as large as it was: the image gets smaller), Esc leaves it as it was.
    /// @return false without the picture of its file, or in a read-only text
    bool startImageCrop(int position);

    /// @brief Whether the image at a position can be cropped in the text (startImageCrop()):
    ///        the picture of its file is there and the text can be changed
    [[nodiscard]] bool canCropImage(int position) const;

    /// @brief The crop of the sides, as the image is shown, that the marks set while the
    ///        image is being cropped in the text; std::nullopt: none is
    [[nodiscard]] std::optional<ImageCrop> imageCropInProgress() const;

    /// @brief Stop cropping in the text
    /// @param crop true: the image gets the crop of the marks (Enter); false: it stays as
    ///        it was (Esc)
    void finishImageCrop(bool crop);

    /// @brief Change Image...: the image at a position shows another file, copied into the
    ///        folder of images; its width and alternative text stay
    /// @return false when the file is not a picture or could not be copied, or in a
    ///         read-only text; true also when the image showed that file already
    bool changeImageFile(int position, const QString& path);

    /// @brief Add Caption: the cursor goes into the caption of the image at a position, the
    ///        paragraph after the image's in the style Caption; without one, a new empty one
    ///        (one undo step)
    bool addImageCaption(int position);

    /// @brief The caption of the image at a position: the text of the paragraph after the
    ///        image's in the style Caption; std::nullopt without one
    [[nodiscard]] std::optional<QString> imageCaption(int position) const;

    /// @brief The file of the image at a position, a path on the disk; empty: none
    [[nodiscard]] QString imageFilePath(int position) const;

    /// @brief What the window Image Properties shows of the image at a position: its
    ///        properties, its file and the widths it is measured against;
    ///        std::nullopt: no image there
    [[nodiscard]] std::optional<ImagePropertiesData> imagePropertiesData(int position) const;

    /// @brief Give the image the properties of the window Image Properties, as one undo
    ///        step: with a new file, the file copied into the folder of images (and without
    ///        keepSizeAndCrop, its file's own size, uncropped)
    /// @return false when the new file is not a picture or could not be copied, or in a
    ///         read-only text; true also when the image had these properties already (no
    ///         step of Undo then)
    bool setImagePropertiesData(const ImagePropertiesData& propertiesData);

    /// @brief How a new image goes into the text (Settings > Editor > Images): in a paragraph
    ///        of its own, never into a paragraph's text
    struct NewImageOptions {
        Qt::Alignment alignment = Qt::AlignHCenter;  ///< Of its paragraph
        ImageWrap wrap = ImageWrap::Inline;  ///< How the text flows around it (unless it has
                                             ///< a wrap of its own)
        int widthPercent = 0;  ///< Of the width of its lines; 0: its file's own (at most theirs)
        /// The room it keeps from the text above it, below it and beside it, in points (unless
        /// it has a room of its own)
        double spaceAbove = DEFAULT_IMAGE_SPACE_ABOVE;
        double spaceBelow = DEFAULT_IMAGE_SPACE_BELOW;    ///< Below it
        double spaceBeside = DEFAULT_IMAGE_SPACE_BESIDE;  ///< Beside it
        QString captionLabel;  ///< A numbered caption of this label under it; empty: none
        /// The copy of a file with more dots per inch at the image's width in the text is made
        /// smaller to these; 0: the copy is the file itself
        int maxDpi = 0;
        bool operator==(const NewImageOptions&) const = default;
    };

    /// @brief Set how a new image goes into the text
    void setNewImageOptions(const NewImageOptions& options) { m_newImageOptions = options; }
    /// @brief How a new image goes into the text
    [[nodiscard]] const NewImageOptions& newImageOptions() const { return m_newImageOptions; }

    /// @brief How a new table goes into the text (Insert > Table..., Text to Table...)
    struct NewTableOptions {
        /// The room it keeps from the text above it and below it, in points
        double spaceAbove = DEFAULT_TABLE_SPACE_ABOVE;
        double spaceBelow = DEFAULT_TABLE_SPACE_BELOW;  ///< Below it
        bool operator==(const NewTableOptions&) const = default;
    };

    // =========================================================================
    // Captions, cross-references and the list of figures
    // =========================================================================

    /// @brief Set what the numbers of the captions depend on outside the text: the book around
    ///        it (CaptionContext); the fields and the lists of figures that show something else
    ///        then are drawn anew
    void setCaptionContext(const CaptionContext& context);
    /// @brief What the numbers of the captions depend on outside the text
    [[nodiscard]] const CaptionContext& captionContext() const;

    /// @brief The numbers of the text's fields in the book around it
    [[nodiscard]] const CaptionNumbers& captionNumbers() const;

    /// @brief The numbered captions of the text, in text order (captionsChanged())
    [[nodiscard]] std::vector<CaptionEntry> captionEntries() const;

    /// @brief The image a caption command acts on: the selected one, the one just before the
    ///        cursor, or the one whose caption the cursor is in; std::nullopt: none
    [[nodiscard]] std::optional<int> captionTargetImage() const;

    /// @brief The caption of the image at a position (ImageCaption::shown false without one);
    ///        std::nullopt: no image there
    [[nodiscard]] std::optional<ImageCaption> imageCaptionOf(int position) const;

    /// @brief Insert Caption: give the image at a position this caption, as one undo step; a
    ///        numbered caption keeps the id of its number (its cross-references stay) and its
    ///        text keeps its formatting when it stays; the cursor goes to the caption's end
    /// @return false without an image there, a caption to remove whose cross-references the
    ///         confirmation keeps (setCaptionRemovalConfirmation()), or in a read-only text;
    ///         true also when the caption was so already
    bool setImageCaption(int position, const ImageCaption& caption);

    /// @brief The number a caption of a label has, or would get, at the image at a position
    ///        ("3", "2.3"): the hint of the windows
    [[nodiscard]] QString captionNumberAt(int position, const QString& label) const;

    /// @brief The table a caption command acts on: the one the cursor is in, or the one whose
    ///        caption the cursor is in (a position in it: of its first cell); std::nullopt: none
    [[nodiscard]] std::optional<int> captionTargetTable() const;

    /// @brief The caption of the table at a position (ImageCaption::shown false without one):
    ///        the paragraph in the style Caption right before it (above it) or after it;
    ///        std::nullopt: no table there
    [[nodiscard]] std::optional<ImageCaption> tableCaptionOf(int position) const;

    /// @brief Insert Caption for a table: give the table at a position this caption, as
    ///        setImageCaption() gives an image its own
    bool setTableCaption(int position, const ImageCaption& caption);

    /// @brief The number a caption of a label has, or would get, at the table at a position
    [[nodiscard]] QString tableCaptionNumberAt(int position, const QString& label) const;

    /// @brief Insert > Cross-Reference: a cross-reference at the cursor, in place of the
    ///        selection, as one undo step
    bool insertCrossReference(const CrossReference& reference);

    /// @brief Insert > List of Figures: the captions of the book in a paragraph of its own at
    ///        the cursor, after a heading @p title when the paragraph before it is not a heading
    ///        (empty: none), as one undo step
    bool insertFigureList(const QString& title);

    /// @brief Go to the image of a numbered caption of the text (selected and in view; a
    ///        caption without an image: its number)
    bool goToCaption(const QString& id);

    /// @brief Where Ctrl+click on a cross-reference or a row of a list of figures goes
    struct CaptionLink {
        QString captionId;  ///< The id of the caption's number
        QString elementId;  ///< The text it is in; empty: this one
        bool operator==(const CaptionLink&) const = default;
    };

    /// @brief Where Ctrl+click goes at a point of the widget; std::nullopt: no cross-reference
    ///        that is a link there, nor a row of a list of figures
    [[nodiscard]] std::optional<CaptionLink> captionLinkAt(const QPointF& widgetPos) const;

    /// @brief Asks before a numbered caption that cross-references may name goes (with its
    ///        image, or taken off it); gets the ids of its numbers, true lets it go
    using CaptionRemovalConfirmation = std::function<bool(const QStringList& ids)>;

    /// @brief Set what asks before a numbered caption goes; none: it goes without asking
    void setCaptionRemovalConfirmation(CaptionRemovalConfirmation confirm) {
        m_confirmCaptionRemoval = std::move(confirm);
    }

    /// @brief The cross-references of the text that name a caption of these ids
    [[nodiscard]] int crossReferenceCount(const QSet<QString>& ids) const;

    // =========================================================================
    // Fields: the book's title, its author, the text's title, the page, the words, the date
    // =========================================================================

    /// @brief Set what the fields show of the book and the text (text_fields.h); the fields
    ///        that show something else then are drawn anew. A context without a time gets the
    ///        time it is set: the dates are those of when the text was opened or came to the
    ///        front last
    void setFieldContext(const FieldContext& context);
    /// @brief What the fields show of the book and the text
    const FieldContext& fieldContext() const { return m_fieldContext; }

    /// @brief Insert > Field..., Date && Time...: a field at the cursor, in place of the
    ///        selection, as one undo step
    /// @return false in a read-only text
    bool insertField(const TextField& field);

    /// @brief Show the fragments linked to the points of a text for publishers as @p look
    ///        says (text_points.h)
    void setTemplatePointLook(const TemplatePointLook& look);

    /// @brief How the fragments linked to the points show
    [[nodiscard]] const TemplatePointLook& templatePointLook() const { return m_pointLook; }

    /// @brief The fragments of each point of a text for publishers, in the order of the text
    [[nodiscard]] QHash<QString, QList<PointFragment>> templatePointFragments() const;

    /// @brief The points of the selected characters; without a selection, of the characters
    ///        next to the cursor
    [[nodiscard]] QStringList templatePointsAtCursor() const;

    /// @brief Tools > Texts for Publishers > Link to a Point: link the selection to the point
    ///        @p id, or take the link away (@p linked false); without a selection, take away
    ///        the fragment of the point at the cursor; one undo step
    /// @return false in a read-only text, and when no character changed
    bool linkToTemplatePoint(const QString& id, bool linked);

    /// @brief Take the point @p id away from the whole text, as one undo step
    /// @return false in a read-only text, and when the text has no fragment of it
    bool unlinkTemplatePointEverywhere(const QString& id);

    /// @brief Put the cursor at the start of fragment @p index of the point @p id and show it
    /// @return false when the point has no such fragment
    bool goToTemplatePointFragment(const QString& id, int index);

    /// @brief The field the field commands act on (of text_fields.h): the one selected alone,
    ///        else the one just before the cursor, else the one just after it; std::nullopt:
    ///        none
    std::optional<int> fieldAtCursor() const;

    /// @brief The field of text_fields.h at a position; std::nullopt: none there
    std::optional<TextField> textFieldAt(int position) const;

    /// @brief The text the field at a position shows, of any kind (a caption's number too);
    ///        empty: no field there
    QString fieldTextAt(int position) const;

    /// @brief Edit Field: the field at a position shows something else or in another format,
    ///        as one undo step
    /// @return false without such a field there, in a read-only text, or when it is so already
    bool setTextFieldAt(int position, const TextField& field);

    /// @brief Convert to Text: the field at a position becomes the text it shows, in its
    ///        formatting, as one undo step
    /// @return false without a field of text_fields.h there or in a read-only text
    bool convertFieldToText(int position);

    /// @brief The own fields of the id @p key (text_fields.h) become the text they show of
    ///        @p value, in their format and formatting; with @p asText false they stay fields
    ///        with the name of @p value (shown once the book has no such field). One undo step.
    /// @return How many it changed; 0 without such fields or in a read-only text
    int changeCustomFields(const QString& key, const CustomFieldValue& value, bool asText);

    /// @brief The field of any kind under a point of the widget (its character); std::nullopt:
    ///        none there
    std::optional<int> fieldAt(const QPointF& widgetPos) const;

    // =========================================================================
    // Annotations: comments, TODOs and notes
    // =========================================================================

    /// @brief The annotations of the chapter, in text order (by where they end)
    [[nodiscard]] std::vector<AnnotationPlace> annotations() const;

    /// @brief Anchor a new annotation to the selection, or to the cursor's place without one
    ///
    /// One undo step. The selection stays.
    /// @param kind What it is
    /// @param text Its text
    /// @param author Who makes it
    /// @return The new annotation, with its id and the time it was made
    Annotation addAnnotation(AnnotationKind kind, const QString& text, const QString& author);

    /// @brief Anchor a new annotation to a range of the text, or to a place when it is empty
    ///
    /// One undo step; the cursor and the selection stay.
    /// @param from Where the range starts (a position in the document)
    /// @param to Where it ends
    /// @param kind What it is
    /// @param text Its text
    /// @param author Who makes it
    /// @return The new annotation, with its id and the time it was made
    Annotation addAnnotation(int from, int to, AnnotationKind kind, const QString& text,
                             const QString& author);

    /// @brief The selection, or the cursor's place without one, as a cursor of the document
    /// (a null cursor without a document)
    [[nodiscard]] QTextCursor selectionCursor() const;

    /// @brief Where a place of the text is in the editor: a caret's rectangle, as tall as
    /// the place's line
    /// @param position The place (a position in the document)
    /// @param afterText true: the place ends the text before it (as a fragment's end): at
    ///        the end of a wrapped line it is there, not at the start of the next line
    [[nodiscard]] QRectF placeRect(int position, bool afterText) const;

    /// @brief The text column in the editor: from the text's left edge to its right edge,
    /// as tall as the editor
    /// @param y A widget y: the column of the page there (mirror margins shift the text of
    ///        every other page)
    [[nodiscard]] QRectF textColumnRect(double y) const;

    /// @brief The annotation whose mark is at a point of the editor
    /// @return Its id; empty when no mark is there
    [[nodiscard]] QString annotationMarkAt(const QPointF& point) const;

    /// @brief Show marks of one kind beside paragraphs, in the left margin of the page: the
    /// paperclips of the materials linked with them and the signs of the kinds of the cards
    /// linked with them, or the scissors of the clippings cut from them
    ///
    /// A mark stays with its paragraph while the text is edited; a new text drops the marks.
    /// A click on a paperclip or a sign of cards, or its item in the context menu of the
    /// paragraph, chooses a material or a card it names (paragraphMarkClicked()); one on the
    /// scissors, or their item in the context menu, shows a clipping (paragraphMarkClicked())
    /// or restores it there (clippingRestoreRequested()). The marks of the other kind stay.
    /// The marks of one paragraph go from the text to the left: the paperclip and the signs of
    /// the cards in their order, then the scissors.
    /// @param marks The marks, all of kind @p kind; one past the end of the text is left out
    /// @param icon What they show (the paperclips, the scissors), in the color of the text
    /// @param kind What they stand for: the marks of this kind shown before go
    /// @param cardIcons Of the materials: the signs of the cards, by ParagraphMark::icon, in
    ///        the color of the text too
    void setParagraphMarks(const QList<ParagraphMark>& marks, const QIcon& icon,
                           ParagraphMarkKind kind = ParagraphMarkKind::Materials,
                           const QHash<QString, QIcon>& cardIcons = {});

    /// @brief The marks beside the paragraphs, with the paragraphs they are at now, in the
    /// order of the text: beside one paragraph the paperclip, one for each sign of the cards,
    /// then the scissors
    [[nodiscard]] QList<ParagraphMark> paragraphMarks() const;

    /// @brief The mark beside a paragraph at a point of the editor
    /// @return std::nullopt when no mark is there
    [[nodiscard]] std::optional<ParagraphMark> paragraphMarkAt(const QPointF& point) const;

    /// @brief Give an annotation new data (kind, text, state...), one undo step
    /// @param annotation The annotation's new data; its id says which one it is
    /// @param joinPreviousStep true: the change joins the last undo step instead of making
    ///        its own (typing an annotation's text makes one step of it all)
    /// @return false when the chapter has no annotation with its id
    bool updateAnnotation(const Annotation& annotation, bool joinPreviousStep = false);

    /// @brief Take an annotation off the text, one undo step
    /// @return false when the chapter has no annotation with this id
    bool removeAnnotation(const QString& id);

    /// @brief Go to an annotation: select its fragment, or put the cursor on its place
    /// @return false when the chapter has no annotation with this id
    bool goToAnnotation(const QString& id);

    /// @brief Whether annotations can be anchored to the text
    ///
    /// A plain text file keeps none: no annotation is added to it, and text pasted or
    /// dropped into it comes without them. A read-only text (isReadOnly()) keeps its
    /// annotations, but takes no new ones and does not change them.
    [[nodiscard]] bool annotationsAllowed() const;

    /// @brief Let the text take annotations or not (see annotationsAllowed())
    ///
    /// It holds for content loaded later too. The annotations the text already has stay.
    void setAnnotationsAllowed(bool allowed);

    // =========================================================================
    // Annotations: the cards under the paragraphs
    // =========================================================================

    /// @brief Whether the annotations have cards under their paragraphs now
    ///
    /// As the settings say (EditorAppearance::annotationCards), in the continuous view, and in
    /// Distraction-Free when the settings show them there. The page view shows the marks
    /// only. Without cards a click on a mark opens the annotation's frame at its place; with
    /// them it collapses or expands the card, and the frame lies over the card.
    [[nodiscard]] bool showsAnnotationCards() const;

    /// @brief Whether an annotation of a kind has a card now (the kinds of the settings)
    [[nodiscard]] bool showsAnnotationCard(AnnotationKind kind) const;

    /// @brief Whether an annotation's card is collapsed: its mark alone, or a line
    [[nodiscard]] bool isAnnotationCollapsed(const QString& id) const;

    /// @brief Collapse or expand an annotation's card
    void setAnnotationCollapsed(const QString& id, bool collapsed);

    /// @brief Collapse or expand the cards of all the annotations, also those made later
    void setAllAnnotationsCollapsed(bool collapsed);

    /// @brief Where an annotation's card is in the editor
    /// @param id The annotation; empty: the room of a new one written in the frame
    /// @return Empty when it has no card shown (collapsed to its mark, or no cards)
    [[nodiscard]] QRectF annotationCardRect(const QString& id) const;

    /// @brief An annotation is written on its card: the card stays, with its header, and the
    ///        frame lies over its text, which is as high as the text written; a new one's card
    ///        comes among the cards of the paragraph of its mark, in the order of its place.
    ///        The card comes into view.
    /// @param id The annotation; empty: a new one
    /// @param kind Its kind
    /// @param start Where its fragment starts (a position in the document)
    /// @param end Where it ends: its mark
    /// @param height The height of the text written, in pixels of the editor
    /// @param author A new one: who it is by, in its card's header
    void setAnnotationCardWriting(const QString& id, AnnotationKind kind, int start, int end,
                                  qreal height, const QString& author = {});

    /// @brief The text written on the card is of another height (pixels of the editor)
    void setAnnotationCardWritingHeight(qreal height);

    /// @brief Where the text of the card written on is in the editor (the frame lies over
    ///        it); empty: none
    QRectF annotationCardWritingTextRect() const;

    /// @brief The font of the cards' text as the editor shows it now (zoomed)
    QFont annotationCardTextFont() const;

    /// @brief The height of a line of the cards' text as the editor shows it now (pixels)
    qreal annotationCardLineHeight() const;

    /// @brief No annotation is written in the frame over its card any more
    void clearAnnotationCardWriting();

    /// @brief Whether the text can only be read: a chapter of a book open read-only
    ///
    /// It is read, selected, copied and searched, but nothing changes it: typing, deleting,
    /// pasting, dropping, undoing, the formats, the alignments, the annotations and the
    /// replacements (Find and Replace, the words of the spelling and of the grammar) do
    /// nothing or are greyed out, Find and Replace opens as Find, and dragged text is copied,
    /// not moved. A change the writer asks for says that it was refused (changeRefused()).
    /// Content loaded with fromKml() shows as it is.
    [[nodiscard]] bool isReadOnly() const { return m_readOnly; }

    /// @brief Whether what is inserted goes into a cell of a table: the cursor, or the start
    ///        of the selection, is in one. A cell holds only text: the objects of the Insert
    ///        menu and tables are not inserted there.
    [[nodiscard]] bool isInTable() const;

    /// @brief The most columns of a table Insert > Table makes
    static constexpr int MAX_INSERTED_TABLE_COLUMNS = 20;
    /// @brief The most rows of a table Insert > Table makes
    static constexpr int MAX_INSERTED_TABLE_ROWS = 100;

    /// @brief Insert > Table: a table as wide as the text, with equal columns and empty cells,
    ///        in place of the selection or at the cursor, as one undo step
    ///
    /// In the middle of a paragraph the table splits it in two; an empty paragraph it would
    /// leave next to it goes (where the table does not need it, at the start or the end of
    /// the text), so in an empty paragraph the table takes its place. The cursor goes to the
    /// first cell. Nothing happens in a read-only text or in a table (isInTable()).
    /// @param columns 1 to MAX_INSERTED_TABLE_COLUMNS
    /// @param rows 1 to MAX_INSERTED_TABLE_ROWS
    /// @param headerRow The first row is a header row
    /// @param options The room the table keeps from the text (Settings > Editor > Tables);
    ///        without them the default room
    void insertTable(int columns, int rows, bool headerRow, const NewTableOptions& options);
    /// @brief Insert a table as insertTable() above does, with the default room from the text
    void insertTable(int columns, int rows, bool headerRow);

    // =========================================================================
    // The Table menu (book_editor_table_commands.cpp; Sort... in book_editor_sorting.cpp)
    // =========================================================================
    // Each change is one undo step: undone, it brings back the cursor and the selection it
    // was made with. Nothing changes in a read-only text (isReadOnly()).

    /// @brief The cells the selection selects: its ends in two cells of one table, the
    ///        rectangle between them with every merged cell in it whole; std::nullopt for a
    ///        selection of text (in one cell, or not in one table)
    ///
    /// Such a selection is shown as its cells; Delete and Backspace clear them, typing and
    /// pasting clear them and go into the first one, and copying copies them as a table.
    [[nodiscard]] std::optional<TableCellRange> selectedCellRange() const;

    /// @brief The cells the Table menu changes: the selected ones (selectedCellRange()), else
    ///        the cell of the cursor (of the start of the selection); std::nullopt outside a
    ///        table
    [[nodiscard]] std::optional<TableCellRange> tableCells() const;

    /// @brief Table > Insert > Rows Above, Rows Below: as many rows as the cells are high,
    ///        of the cells of the first or the last of their rows; the cursor stays
    void insertTableRows(bool below);

    /// @brief Table > Insert > Columns to the Left, to the Right: as many columns as the cells
    ///        are wide, as wide as the first or the last of their columns (the others get
    ///        narrower: the table keeps its width)
    void insertTableColumns(bool right);

    /// @brief Table > Delete > Rows: the rows of the cells; all of them, the table
    void deleteTableRows();

    /// @brief Table > Delete > Columns: the columns of the cells; all of them, the table
    void deleteTableColumns();

    /// @brief Table > Delete > Table: the table of the cursor; the cursor goes to the
    ///        paragraph after it
    void deleteTable();

    /// @brief What Table > Select selects
    enum class TablePart {
        Cell,    ///< The cell of the cursor
        Row,     ///< The rows of the cells chosen
        Column,  ///< The columns of the cells chosen
        Table    ///< The whole table
    };

    /// @brief Table > Select > Cell, Row, Column, Table: the text of the cursor's cell, or
    ///        the cells of the rows or the columns of the cells, or of the whole table
    void selectTablePart(TablePart part);

    /// @brief Whether Table > Merge Cells merges: more than one cell is selected
    [[nodiscard]] bool canMergeTableCells() const;

    /// @brief Table > Merge Cells: the selected cells become one, with their paragraphs
    void mergeTableCells();

    /// @brief Whether Table > Split Cells... splits: in a table, a selection of cells to
    ///        merge first or the cursor's cell
    [[nodiscard]] bool canSplitTableCells() const;

    /// @brief The paragraphs of the cell Table > Split Cells... splits, which can go into
    ///        the new cells: of the cursor's cell, or (@p mergeFirst) of the selected cells
    ///        merged, an empty cell adding none
    [[nodiscard]] int splitCellParagraphs(bool mergeFirst) const;

    /// @brief Table > Split Cells...: the cursor's cell into @p columns by @p rows cells
    ///        (1 to MAX_SPLIT_CELLS); with @p mergeFirst the selected cells merged first
    /// @param distribute The paragraphs of the cell go into the new cells in turn
    void splitTableCells(int columns, int rows, bool mergeFirst, bool distribute);

    /// @brief Table > Distribute Rows Evenly: the rows of a selection of cells, else all of
    ///        the table, get the least height of the highest of them
    void distributeTableRows();

    /// @brief Table > Distribute Columns Evenly: the columns of a selection of cells, else
    ///        all of the table, get equal widths, together as wide as before
    void distributeTableColumns();

    /// @brief Whether Table > Repeat Header Rows is checked: the rows of the cells are header
    ///        rows, repeated at the top of each page the table goes on to
    [[nodiscard]] bool isTableHeader() const;

    /// @brief Whether Table > Repeat Header Rows can change: the first row of the cells is a
    ///        header row or the first row after them (header rows are the first rows)
    [[nodiscard]] bool canChangeTableHeader() const;

    /// @brief Table > Repeat Header Rows: the rows of the cells, and those above them, become
    ///        header rows (@p header), or they and the rows below them stop being
    void setTableHeader(bool header);

    /// @brief What Table > Sort... sorts
    struct SortSubject {
        bool tableRows = false;   ///< The rows of a table; else paragraphs
        QStringList columns;      ///< The names of the columns: the texts of the last
                                  ///< header row, empty for a table without a header
        int count = 0;            ///< The rows or paragraphs sorted
        bool header = false;      ///< The table has header rows, which stay at the top
    };

    /// @brief What Table > Sort... sorts: in a table, the selected rows (of more than one),
    ///        else the rows under its header; outside a table, the selected paragraphs, else
    ///        the items of the cursor's list
    /// @return std::nullopt when there is nothing to sort (see sortRefusal())
    [[nodiscard]] std::optional<SortSubject> sortSubject() const;

    /// @brief Why Table > Sort... is greyed out; empty when it is not
    [[nodiscard]] QString sortRefusal() const;

    /// @brief Table > Sort...: sort what sortSubject() names, by the options; the language
    ///        is the text's (setTextLanguage()) when the options have none
    void sortSelection(SortOptions options);

    /// @brief Move the rows of the cells, or the paragraphs of the selection or the cursor's
    ///        paragraph outside a table, one place up or down (Alt+Shift+Up, Alt+Shift+Down);
    ///        the selection moves with them
    /// @return false when they stay: at the start or the end of the table or the text, a
    ///         header row next to a row under the header, or rows with cells spanning rows
    bool moveParagraphsOrRows(bool down);

    /// @brief The texts of the paragraphs Table > Convert > Text to Table... turns into a
    ///        table: the selected ones, else the cursor's; empty in a table, or with an
    ///        object among them
    [[nodiscard]] QStringList paragraphsForTable() const;

    /// @brief Whether there are paragraphs for Text to Table... (paragraphsForTable()), without
    ///        taking their texts
    [[nodiscard]] bool canConvertTextToTable() const;

    /// @brief Table > Convert > Text to Table...: the paragraphs of paragraphsForTable()
    ///        become a table (textToTable()) keeping the room of @p options from the text; the
    ///        cursor goes to its first cell
    void convertTextToTable(QChar separator, int columns, bool headerRow,
                            const NewTableOptions& options);
    /// @brief Make a table of paragraphs as convertTextToTable() above does, with the default room
    ///        from the text
    void convertTextToTable(QChar separator, int columns, bool headerRow);

    /// @brief The texts of the cells of the cursor's table by row, a cell's paragraphs
    ///        separated by line breaks (QChar::LineSeparator), for Table to Text...
    [[nodiscard]] std::vector<QStringList> tableTexts() const;

    /// @brief Table > Convert > Table to Text...: the cursor's table becomes paragraphs
    ///        (tableToText()); the cursor goes to the first of them
    void convertTableToText(QChar separator);

    /// @brief What Table > Table Properties... shows: the cursor's table, its rows, columns
    ///        and the cells (tableCells()); std::nullopt outside a table
    [[nodiscard]] std::optional<TablePropertiesData> tablePropertiesData() const;

    /// @brief Table > Table Properties...: give the table, its rows and columns the
    ///        properties, and the cells their own when they changed (cellChanged)
    void setTablePropertiesData(const TablePropertiesData& properties);

    /// @brief Set the left edge of a column by dragging it: @p column (1 to the columns - 1)
    ///        and the one before it divide their width at @p x (layout coordinates), each
    ///        at least MIN_COLUMN_WIDTH wide
    void setColumnEdge(QTextTable& table, int column, qreal x);

    /// @brief Let the text be changed or not (see isReadOnly())
    void setReadOnly(bool readOnly);

    /// @brief Why the text can only be read ("The book is open read-only"): the tooltip and
    ///        the status tip of the items its context menu greys out (the words of the spelling
    ///        and of the grammar, the editor's own Cut and Paste)
    void setReadOnlyReason(const QString& reason);

    /// @brief Go to the next to-do not done yet, after the cursor
    /// @return Its id; empty when there is none after the cursor
    QString goToNextTodo();

    /// @brief Go to the previous to-do not done yet, before the cursor
    /// @return Its id; empty when there is none before the cursor
    QString goToPreviousTodo();

    /// @brief Actions the text's context menu offers after the editing ones
    ///
    /// The application's commands, e.g. adding a comment; the editor only shows them.
    /// Null entries are left out.
    void setContextMenuActions(const QList<QAction*>& actions);

    /// @brief A kind of card that Create Card on the context menu offers (setCardKinds())
    struct CardKindChoice {
        QString kind;  ///< What createCardAsked() gives for it: "kalahari.base:character"
        QString text;  ///< Its item, with its access key: "&Character..."
        QIcon icon;    ///< Its icon
    };

    /// @brief The kinds of cards Create Card offers on the context menu of a misspelled word
    ///        and of a selection in one paragraph (createCardAsked()); none: no Create Card
    void setCardKinds(const QList<CardKindChoice>& kinds);

    /// @brief The kinds of cards Create Card offers (setCardKinds())
    [[nodiscard]] const QList<CardKindChoice>& cardKinds() const { return m_cardKinds; }

    /// @brief The application's commands of the cards in the text (setContextMenuCardActions())
    struct ContextMenuCardActions {
        QAction* link = nullptr;  ///< Book > Link Paragraph with Card...: also greyed out
        QAction* open = nullptr;  ///< Book > Open Card at Cursor: only while it can work
    };

    /// @brief The commands of the cards the context menu shows after Create Card, with their
    ///        icons and keys: Link Paragraph with Card... always, enabled as in the Book menu,
    ///        and Open Card at Cursor where it can open a card; none: neither of them
    void setContextMenuCardActions(const ContextMenuCardActions& actions);

    /// @brief The application's Cut, Copy, Paste and Select All, and its Insert > Link
    ///        (setContextMenuEditActions())
    struct ContextMenuEditActions {
        QAction* cut = nullptr;        ///< Edit > Cut
        QAction* copy = nullptr;       ///< Edit > Copy
        QAction* paste = nullptr;      ///< Edit > Paste
        QAction* selectAll = nullptr;  ///< Edit > Select All
        QAction* link = nullptr;       ///< Insert > Link, whose keys Edit Hyperlink of a link shows
        /// Edit > Cut to Clippings, under Cut, and Insert > Clipping, under Paste: items of
        /// their own names, with the icons, the keys and the state of the commands
        QAction* cutToClippings = nullptr;
        QAction* insertClipping = nullptr;  ///< Insert > Clipping (see cutToClippings)
        /// The items of the submenu Paste Special under Paste: the forms of Edit > Paste
        /// Special... (the application's); without it the menu has none
        std::function<void(QMenu& submenu, BookEditor& text)> pasteSpecial{};
    };

    /// @brief The commands of the Edit menu the text's context menu shows as its editing
    ///        items, with their icons and keys
    ///
    /// They take the places of the editor's own Cut, Copy, Paste and Select All (Cut and
    /// Copy only with a selection) and are enabled as in the Edit menu. They work on the
    /// element with the keys, the editor whose menu is open: a right click gives it the keys,
    /// and the keyboard opens the menu of the editor that has them. An item without a
    /// command is the editor's own. The application keeps the commands while the editor
    /// lives.
    void setContextMenuEditActions(const ContextMenuEditActions& actions);

    /// @brief The application's commands of the Table menu (setContextMenuTableActions())
    struct ContextMenuTableActions {
        QList<QAction*> insert;    ///< Rows Above, Rows Below, Columns to the Left and Right
        QList<QAction*> remove;    ///< Rows, Columns, Table
        QList<QAction*> select;    ///< Cell, Row, Column, Table
        QList<QAction*> commands;  ///< Merge Cells... Table Properties...; a null: a line
    };

    /// @brief The commands of the Table menu the context menu of a cell shows above its
    ///        editing items: Insert, Delete and Select as its own submenus, then the others,
    ///        enabled as in the Table menu
    void setContextMenuTableActions(const ContextMenuTableActions& actions);

    /// @brief The application's commands of the Image menu (setContextMenuImageActions())
    struct ContextMenuImageActions {
        QList<QAction*> top;     ///< Image Properties..., Add Caption, Alternative Text...
        QList<QAction*> rotate;  ///< The submenu Rotate; a null: a line
        QList<QAction*> filter;  ///< The submenu Filter; a null: a line
        QList<QAction*> bottom;  ///< Crop... Save as Image...; a null: a line
        QList<QAction*> wrap;    ///< The submenu Wrap Text (after top); a null: a line
    };

    /// @brief The commands of the Image menu the context menu of an image shows above its
    ///        editing items, Wrap Text, Rotate and Filter as its own submenus, enabled as in
    ///        the Image menu (the click selects the image they work on); without them the menu
    ///        has the editor's own items of an image
    void setContextMenuImageActions(const ContextMenuImageActions& actions);

    /// @brief Show the text's context menu under the cursor, as the menu key and Shift+F10
    ///        do: for a misspelled word at the cursor it offers what to put in its place
    void showContextMenuAtCursor();

    /// @brief Show the context menu of an issue where it is asked for (the card of the issue
    ///        in the Spelling and Grammar panel): the menu a right click on its wave shows
    ///
    /// The cursor and the keys stay where they are.
    /// @param issue A misspelled word or a grammar issue of textIssues()
    /// @param globalPos Where the menu opens, on the screen
    /// @return false when the text there is not the issue's any more (no menu)
    bool showIssueMenu(const TextIssue& issue, const QPoint& globalPos);

    /// @brief The application's command going to the next spelling or grammar issue
    ///
    /// Its keys (F7) work in the text's context menu too: the menu closes and the command
    /// runs, so the writer goes from one issue's menu to the next without closing each one
    /// first. The application keeps the command while the editor lives; without it the menu
    /// leaves the keys alone.
    void setNextIssueAction(QAction* action);

    // =========================================================================
    // View Mode (Phase 5.1)
    // =========================================================================

    /// @brief Get the current view mode
    /// @return Current view mode
    [[nodiscard]] ViewMode viewMode() const;

    /// @brief Set the view mode
    /// @param mode The new view mode
    ///
    /// Every view has the page's width, so the line breaks stay; the cursor line keeps its
    /// place on the screen while it is in the view. Emits viewModeChanged if mode changes.
    /// Triggers repaint.
    void setViewMode(ViewMode mode);

    /// @brief Whether typewriter scrolling is on (in any view mode)
    [[nodiscard]] bool isTypewriterEnabled() const;

    /// @brief Turn typewriter scrolling on or off
    ///
    /// While it is on, the line with the cursor stays at the focus height of the view
    /// (appearance().typewriter.focusPosition) as the text is typed or the cursor moved
    /// with the keyboard. The text still starts at the top of the view: the first lines
    /// stay above the focus height. Mouse clicks and manual scrolling leave the view where
    /// it is.
    /// Emits typewriterChanged if the state changes.
    void setTypewriterEnabled(bool enabled);

    /// @brief Whether Focus is on (in any view mode)
    [[nodiscard]] bool isFocusModeEnabled() const;

    /// @brief Turn Focus on or off
    ///
    /// While it is on, every paragraph but the one with the cursor is dimmed, and the
    /// bright paragraph follows the cursor. The view mode, its pages and the layout stay
    /// as they are.
    /// Emits focusModeChanged if the state changes.
    void setFocusModeEnabled(bool enabled);

    /// @brief Whether Distraction-Free writing is on (in any view mode)
    [[nodiscard]] bool isDistractionFree() const;

    /// @brief Turn Distraction-Free writing on or off
    ///
    /// A toggle on top of the view mode, like Focus: the view mode, its pages and the
    /// layout stay as they are. While it is on, the scroll bars are hidden, the sides of
    /// the view darken toward its edges, and the word count and the clock (if appearance()
    /// shows them) appear at the edges of the view: at first and whenever the mouse comes
    /// near an edge, fading out after appearance().distractionFree.uiFadeTimeout. The
    /// middle of the top edge stays free for the window's menus.
    /// The window around the editor hides its own parts.
    /// Emits distractionFreeModeChanged if the state changes.
    /// @param enabled true to turn it on
    void setDistractionFree(bool enabled);

    // =======================================================================
    // Zoom Control
    // =======================================================================

    /// @brief Get current zoom factor
    /// @return Zoom factor (1.0 = 100%)
    [[nodiscard]] double zoomFactor() const;

    /// @brief Set zoom factor
    /// @param factor Zoom factor (1.0 = 100%, range 0.25-4.0)
    void setZoomFactor(double factor);

    /// @brief Widget pixels per layout pixel at zoom 100%, in every view. With the screen's
    ///        paperScaleOf(), 100% shows the page at its size on paper; 1 (the default)
    ///        gives the size of the system's display scaling.
    void setPaperScale(double scale);

    /// @brief Widget pixels per layout pixel at zoom 100% (setPaperScale())
    [[nodiscard]] double paperScale() const;

    /// @brief The paper scale of a screen: its physical DPI over its logical DPI (the one
    ///        the text is laid out with), or 1 where its reported size gives no likely ratio
    static double paperScaleOf(const QScreen* screen);

    /// @brief The paper scale for a physical and a logical DPI (see paperScaleOf())
    static double paperScaleFor(double physicalDpi, double logicalDpi);

    /// @brief Zoom the page (the pages, or the endless page of the continuous views) to
    ///        fill the width of the view
    void zoomToPageWidth();

    /// @brief Zoom so that a whole page fits the view: the Page Layout view shows the
    ///        cursor's page, the continuous views take the same zoom
    void zoomToWholePage();

    /// @brief Zoom out to the page's width when the editor is first shown, if the page is
    ///        wider than the view
    ///
    /// A page that fits the width of the view keeps the zoom of the settings
    /// (appearance().pageLayout.zoomLevel, 100%); a wider one takes the zoom of
    /// zoomToPageWidth(). Until the editor is first painted, a new size, text, appearance
    /// or paper scale applies it again; after that, or once a zoom is asked for, the zoom
    /// changes only when asked for.
    void shrinkToPageWidthOnFirstShow();

    /// @brief Keep the page at the width of the view, as zoomToPageWidth() zooms it, so the
    ///        view never scrolls sideways (a preview)
    ///
    /// Each new size of the view, new text, appearance or paper scale zooms the page to the
    /// width again; a zoom asked for stays until then.
    void setKeepsPageWidth(bool keeps);

    /// @brief Whether the page keeps the width of the view (setKeepsPageWidth())
    [[nodiscard]] bool keepsPageWidth() const;

    /// @brief Zoom in by one step (+10%)
    void zoomIn();

    /// @brief Zoom out by one step (-10%)
    void zoomOut();

    /// @brief Reset zoom to 100%
    void zoomReset();

    // =========================================================================
    // Page Navigation (Phase 5.3-5.5)
    // =========================================================================

    /// @brief Get the current page number (1-based)
    /// @return Current page number, or 0 if no document
    [[nodiscard]] int currentPage() const;

    /// @brief Get the total number of pages
    /// @return Total page count, or 0 if no document
    [[nodiscard]] int totalPages() const;

    /// @brief The number its first page shows: 1, or its page in the whole book
    ///        (PageLayout::firstPageNumber); page n shows this number + n - 1
    [[nodiscard]] int firstPageNumber() const { return m_appearance.pageLayout.firstPageNumber; }

    /// @brief Navigate to a specific page
    /// @param page The page number (1-based)
    void goToPage(int page);

    /// @brief Navigate to the next page
    void nextPage();

    /// @brief Navigate to the previous page
    void previousPage();

    // =========================================================================
    // Edit > Go To...
    // =========================================================================

    /// @brief Edit > Go To..., Go: the place of a kind with a number, or on or back from the
    ///        place of the cursor (placeNumberOf())
    ///
    /// "5" is page 5, the fifth heading, image, table or annotation of the text, and the note
    /// that shows 5 (a note's number also as it shows it: "iii", "*"). "+2" and "-1" count from
    /// the place of the cursor: its page, or the last place at or before it. The place comes
    /// into view: the cursor at a heading's paragraph or in a table's first cell, after a
    /// note's number, an image or an annotation's fragment selected.
    GoToOutcome goToPlace(PlaceKind kind, const QString& number);

    /// @brief Edit > Go To..., Next and Previous: the place after or before the cursor (the
    ///        next page, the page before), as goToPlace() goes to it
    GoToOutcome goToAdjacentPlace(PlaceKind kind, bool next);

    /// @brief The places of a kind, in text order: where Go To puts the cursor (where its
    ///        selection starts); none for the pages
    std::vector<int> placePositions(PlaceKind kind) const;

    // =========================================================================
    // Appearance (Phase 5.1)
    // =========================================================================

    /// @brief Get the current appearance settings
    /// @return Current editor appearance configuration
    [[nodiscard]] const EditorAppearance& appearance() const;

    // =========================================================================
    // Spelling
    // =========================================================================

    /// @brief Check the text's spelling with a dictionary
    ///
    /// The editor checks its paragraphs itself, in short turns while it is shown: those in
    /// view first, then the others. A paragraph is checked again after it is edited, and
    /// every one after the dictionary changes (SpellCheckService::wordsChanged()). A
    /// misspelled word gets a wave under it, but the word being typed: it gets one when the
    /// cursor leaves it.
    /// @param service The dictionary (not owned); nullptr, or one not active: no waves
    void setSpellCheckService(SpellCheckService* service);

    /// @brief The dictionary the spelling is checked with, or nullptr
    [[nodiscard]] SpellCheckService* spellCheckService() const;

    /// @brief Check the text with the dictionary of its book too, while the spelling is checked
    ///
    /// The names of the book with their forms and the words of the book are right. A place
    /// written otherwise than a spelling rule of the book wants gets a wave of its own
    /// (HighlightKind::BookRule) in place of a misspelling's, unless the writer chose to
    /// ignore it (Ignore All: SpellCheckService::ignoreWord()); its context menu offers the
    /// rule's form. A name written small gets its own spelling as the first suggestion. The
    /// chapters of the book get it (SpellingCoordinator), not the documents outside it. The
    /// editor checks its text again when it gets another dictionary; after the dictionary
    /// changes, requestSpellCheck() checks it again.
    /// @param dictionary The book's dictionary (not owned); nullptr: none
    /// @param editable Whether the context menu offers to change it: to add a word
    ///        (addToBookDictionaryAsked()) and to remove a rule (removeBookRuleAsked())
    void setBookDictionary(const core::BookDictionary* dictionary, bool editable);

    /// @brief The dictionary of the book the text is checked with too, or nullptr
    const core::BookDictionary* bookDictionary() const { return m_bookDictionary; }

    /// @brief Whether the context menu offers to change the book's dictionary
    ///        (setBookDictionary())
    bool isBookDictionaryEditable() const { return m_bookDictionaryEditable; }

    /// @brief Mark the places written otherwise than the spelling rules of the book's
    ///        dictionary want, or not (the setting; they are marked by default); the text is
    ///        checked again when it changes
    void setBookRulesMarked(bool marked);

    /// @brief Whether the places breaking the spelling rules of the book are marked
    bool areBookRulesMarked() const { return m_bookRulesMarked; }

    /// @brief Check the spelling of every paragraph again
    ///
    /// The waves stay until their paragraphs are checked.
    void requestSpellCheck();

    /// @brief Whether a turn of the spelling check is due (it runs while the editor is shown)
    [[nodiscard]] bool isSpellCheckPending() const;

    /// @brief A property of the context menu (bool) true while the words to put in place of a
    ///        misspelled word are being found: they come in its submenu Suggestions once they
    ///        are, the submenu's only item, Loading..., saying so until then; the menu itself
    ///        stays as it opened
    static constexpr const char* SUGGESTIONS_PENDING_PROPERTY = "kalahariSuggestionsPending";

    /// @brief What goToNextIssue() did
    enum class IssueSearch {
        Found,     ///< The issue is selected
        NotFound,  ///< The text has none, or nothing is checked
        Searching, ///< The grammar of the paragraphs further on is being checked: the search
                   ///< goes on, issueSearchFinished() tells how it ended
        Cancelled  ///< (issueSearchFinished()) Broken off: the text was edited, the cursor
                   ///< moved, the checking changed or another search started
    };
    Q_ENUM(IssueSearch)

    /// @brief Select the next misspelled word or grammar issue: the one the cursor is in or
    ///        the first after it (with a selection, the first that starts after the
    ///        selection's start), from the start of the text after its end
    ///
    /// The spelling of the paragraphs not checked yet is checked on the way and the word
    /// being typed counts. So is the grammar while it is checked: a paragraph whose grammar
    /// is not known yet is sent to the server and the search waits for its answer
    /// (IssueSearch::Searching). Where both start at one place, the misspelled word comes
    /// first.
    IssueSearch goToNextIssue();

    /// @brief Whether a search of goToNextIssue() waits for the grammar of a paragraph
    [[nodiscard]] bool isSearchingIssue() const { return m_issueSearch.active; }

    // =========================================================================
    // Grammar
    // =========================================================================

    /// @brief Check the text's grammar on the writer's LanguageTool server
    ///
    /// While it is shown, the editor sends the paragraphs in view and a few around them:
    /// when its text is shown or scrolled, and a moment after the writer stops typing. An
    /// issue gets a wave under it, but one that applies only to a finished sentence while
    /// its sentence is unfinished. The waves an edit leaves untouched stay until the
    /// paragraph is checked again.
    /// @param service The checking (not owned); nullptr, or one not active: no waves
    void setGrammarCheckService(GrammarCheckService* service);

    /// @brief The checking of the grammar, or nullptr
    [[nodiscard]] GrammarCheckService* grammarCheckService() const;

    /// @brief Check the grammar of the paragraphs again
    ///
    /// The waves stay until their paragraphs are checked.
    void requestGrammarCheck();

    /// @brief Whether the grammar check has paragraphs to send or answers to wait for
    [[nodiscard]] bool isGrammarCheckPending() const;

    /// @brief Check the grammar of the whole text, not only of the paragraphs in view and
    ///        around them
    ///
    /// For a list of all the text's issues (the Spelling and Grammar panel): the paragraphs
    /// in view and around them go first, then those after them and those from the start of
    /// the text, a few at a time. Off, those further away are not sent again; the issues
    /// found in them stay.
    void setWholeTextGrammar(bool whole);

    /// @brief Whether the grammar of the whole text is checked (setWholeTextGrammar())
    [[nodiscard]] bool isWholeTextGrammar() const { return m_wholeTextGrammar; }

    // =========================================================================
    // Issues: the misspelled words and the grammar issues together
    // =========================================================================

    /// @brief The misspelled words and grammar issues the waves show, in the order of the
    ///        text
    ///
    /// Where a misspelled word and a grammar issue start at one place, the word comes first,
    /// as goToNextIssue() goes. issuesChanged() tells when the list changes.
    [[nodiscard]] std::vector<TextIssue> textIssues() const;

    /// @brief How much of the text is checked: its paragraphs with text, and how many of
    ///        them have their spelling checked and their grammar known
    struct CheckProgress {
        int paragraphs = 0;       ///< Paragraphs with text (blank ones have nothing to check)
        int spellingChecked = 0;  ///< Of them, checked since their text or the words changed
        int grammarChecked = 0;   ///< Of them, those whose grammar is known
    };

    /// @brief How much of the text is checked (see CheckProgress)
    [[nodiscard]] CheckProgress checkProgress() const;

    /// @brief Select an issue in the text, with the cursor at its end, and scroll to it
    /// @return false when the text there is not the issue's any more
    bool selectIssue(const TextIssue& issue);

    /// @brief Put a text in the place of an issue, as one undo step, as the words of the
    ///        context menu do (its annotations stay)
    /// @return false when the text there is not the issue's any more, or when the text is
    ///         read-only (it says so: changeRefused())
    bool replaceIssue(const TextIssue& issue, const QString& replacement);

    // =========================================================================
    // Reading Aloud
    // =========================================================================

    /// @brief Highlight the word being read aloud
    /// @param paragraph Paragraph of the word
    /// @param offset First character of the word in the paragraph
    /// @param length Length of the word; 0 clears the highlight
    void setSpokenWord(int paragraph, int offset, int length);

    // =========================================================================
    // Repeated Words
    // =========================================================================

    /// @brief Mark the repeated words in the text, as the Repetitions panel finds them
    /// @param marks The words; none clears the marks
    /// @param style A background under each word or a wave under it; the words of the
    ///        repetition chosen in the panel are framed as well
    void setRepetitionMarks(const std::vector<RepetitionMark>& marks,
                            RepetitionMarkStyle style = RepetitionMarkStyle::Background);

    /// @brief The repeated words marked in the text (setRepetitionMarks())
    [[nodiscard]] const std::vector<RepetitionMark>& repetitionMarks() const {
        return m_repetitionMarks;
    }

    // =========================================================================
    // Find/Replace (Phase 9.4-9.6)
    // =========================================================================

    /// @brief Get the search engine for find/replace operations
    /// @return Pointer to the SearchEngine
    [[nodiscard]] SearchEngine* searchEngine() const;

    /// @brief Show the find bar (find-only mode)
    ///
    /// Text selected within one paragraph becomes the search text.
    void showFind();

    /// @brief Show the find/replace bar
    ///
    /// Text selected within one paragraph becomes the search text.
    void showFindReplace();

    /// @brief Navigate to the next search match
    ///
    /// After the bar was closed, it shows again with its text and the search goes on, while
    /// the keys stay in the text; without a search text, the bar opens to type one.
    void findNext();

    /// @brief Navigate to the previous search match (as findNext())
    void findPrevious();

    /// @brief Hide the find/replace bar and clear search highlights
    void hideFindReplace();

    /// @brief What the selection gives to search for: the text selected within one
    ///        paragraph, without a line break, or the range of a note's text selected (a
    ///        match in it); empty for none
    [[nodiscard]] QString searchTextFromSelection() const;

    /// @brief Select a match of a search made outside the editor (Find in Book): in the text,
    ///        or in the text of a note, its number selected, as Find Next selects it there
    /// @return False when the text does not have the match there (it changed since)
    bool goToSearchMatch(const SearchMatch& match);

    /// @brief Replace every match of a search in the text, as Replace All of the find bar
    ///        does: one undo step after aboutToReplaceAll(), the cursor at the end of the last
    ///        replacement; the find bar's search stays its own
    /// @param searchText What is searched for, with @p options
    /// @param replaceText What the matches become
    /// @param options How it is searched for
    /// @return The number of matches replaced (none in a read-only text)
    int replaceAllInText(const QString& searchText, const QString& replaceText,
                         const SearchOptions& options);

    /// @brief Set the appearance settings
    /// @param appearance The new appearance configuration
    ///
    /// Emits appearanceChanged if appearance changes. Triggers repaint.
    void setAppearance(const EditorAppearance& appearance);

    /// @brief Toggle editor color mode between light and dark
    ///
    /// Switches the editor's color mode independently from the application theme.
    /// Emits editorColorModeChanged signal.
    void toggleEditorColorMode();

    /// @brief Set editor color mode
    /// @param mode The color mode to set (Light or Dark)
    void setEditorColorMode(EditorColorMode mode);

    /// @brief Get current editor color mode
    /// @return Current color mode
    [[nodiscard]] EditorColorMode editorColorMode() const { return m_appearance.colorMode; }

    // =========================================================================
    // Size Hints
    // =========================================================================

    /// @brief Get minimum size hint
    /// @return Minimum recommended size for the widget
    ///
    /// Returns a reasonable minimum size that allows basic text display
    /// (approximately 200x100 pixels).
    [[nodiscard]] QSize minimumSizeHint() const override;

    /// @brief Get preferred size hint
    /// @return Preferred size for the widget
    ///
    /// Returns a comfortable editing size (approximately 600x400 pixels).
    [[nodiscard]] QSize sizeHint() const override;

signals:
    /// @brief The writer tried to change a read-only text (isReadOnly()): typed or deleted in
    /// it, pasted, cut, undid, redid, formatted or aligned it; nothing changed
    void changeRefused();

    /// @brief The gear of the find bar asks for the colors of the hits (Settings > Editor >
    /// Colors)
    void searchColorsRequested();

    /// @brief The writer undid a change of autocorrect right after it, one an exception list
    ///        can keep from (AutoCorrection::learns): as in Word, the list may get it
    /// @param list The list: the abbreviations, or the words with two capitals
    /// @param exception What the list gets: "godz.", "PCs"
    void autoCorrectionUndone(kalahari::editor::LearnedException list, const QString& exception);

    /// @brief Autocorrect changed a word typed with Caps Lock on by mistake ("wIELKI" to
    ///        "Wielki"); Caps Lock is still on
    void capsLockCorrected();

    /// @brief Set Numbering Value... of the context menu of a list item: the window that asks
    ///        for the number (setNumberingValue())
    void numberingValueAsked();

    /// @brief Bullets and Numbering... of the context menu of a list item: the window of the
    ///        formats of the list (applyListDefinition())
    void bulletsAndNumberingAsked();

    /// @brief Edit Link... of the context menu of a link: the window of Insert > Link
    ///        (linkTarget(), setLink())
    void linkDialogAsked();

    /// @brief The writer asked for the properties of the selected image (a double click on
    ///        it, its context menu): the application opens Image Properties
    /// @param position The image's character
    /// @param page The page of the window shown first (gui::dialogs::ImagePropertiesDialog::
    ///        Page): 0 Image, 1 Size and Rotation, 4 Colors, 5 Description
    void imagePropertiesAsked(int position, int page);

    /// @brief The writer asked to change the file of the image at a position (its context
    ///        menu): the application asks for one and calls changeImageFile()
    void imageFileAsked(int position);

    /// @brief The writer asked to save the image at a position as a file of its own (its
    ///        context menu): the application asks where
    void imageSaveAsked(int position);

    /// @brief A link was Ctrl+clicked, or Open Link chosen in its context menu
    /// @param address The link's address; the program opens only some (isOpenableLinkAddress())
    void linkOpenAsked(const QString& address);

    /// @brief The numbered captions of the text changed: one added, taken out or moved, of
    ///        another label or with another text (captionEntries()); the book counts its
    ///        numbers again
    void captionsChanged();

    /// @brief Ctrl+click on a cross-reference or a row of a list of figures naming a caption of
    ///        another text: the application opens it and goes to the caption (goToCaption())
    void captionOpenAsked(const QString& elementId, const QString& captionId);

    /// @brief Insert Caption... of the context menu of an image: the window of Insert Caption
    void imageCaptionAsked(int position);

    /// @brief Replace All of the Find/Replace bar is about to replace @p count matches of
    /// @p found with @p replacement; the text is still as it was (toKml())
    ///
    /// The book keeps the text as a version first (ChapterVersions).
    void aboutToReplaceAll(const QString& found, const QString& replacement, int count);

    /// @brief Emitted when the document content changes
    ///
    /// This signal is emitted whenever text is inserted, deleted, or modified.
    /// Use this to track content changes (e.g., for statistics, auto-save).
    void contentChanged();

    /// @brief Text is about to be pasted or dropped, or a paste is about to be undone or
    /// redone: the change that follows is not typed by hand (pastingFinished() follows it)
    void pastingStarted();

    /// @brief The change pastingStarted() announced is made (contentChanged() came before
    /// it)
    /// @param level The undo level of the paste: the same when it is undone and redone
    /// (text typed right after a paste may join its level, and goes and comes back with it)
    /// @param undoOrRedo A paste was undone or redone
    void pastingFinished(int level, bool undoOrRedo);

    /// @brief Text is about to go to another text, or to come back from it (Book > Chapter
    /// Break and its Undo): the change that follows is not writing (movingFinished() follows
    /// it)
    void movingStarted();

    /// @brief The change movingStarted() announced is made (contentChanged() came before it)
    void movingFinished();

    /// @brief Emitted when the content starts or stops differing from the saved content
    ///        (see isModified())
    ///
    /// A content as long as the saved one is compared with it when the editing pauses; until
    /// then isModified() gives the answer.
    void modifiedChanged(bool modified);

    /// @brief The book's paragraph styles changed (setParagraphStyles()): a style was added,
    ///        changed or removed
    void paragraphStylesChanged();

    /// @brief Emitted when the word and character counts change while the text stays the
    ///        same (they follow new rules of setWordCountRules())
    void countsChanged();

    /// @brief Emitted when the document reference changes
    ///
    /// This signal is emitted whenever the document reference changes
    /// (not when document content changes).
    void documentChanged();

    /// @brief Emitted when scroll offset changes
    /// @param offset New scroll offset in pixels
    void scrollOffsetChanged(qreal offset);

    /// @brief Emitted when cursor position changes
    /// @param position The new cursor position
    void cursorPositionChanged(const CursorPosition& position);

    /// @brief Emitted when selection changes
    void selectionChanged();

    /// @brief A search of goToNextIssue() that waited for the grammar ended
    /// @param result IssueSearch::Found (the issue is selected), NotFound or Cancelled
    void issueSearchFinished(kalahari::editor::BookEditor::IssueSearch result);

    /// @brief The misspelled words or grammar issues changed (textIssues()), or more of the
    ///        text was checked (checkProgress()); once for the changes made together
    void issuesChanged();

    /// @brief The writer chose Add to Book Dictionary on the context menu of a misspelled word
    ///        (setBookDictionary())
    void addToBookDictionaryAsked(const QString& word);

    /// @brief The writer chose Remove Rule on the context menu of a place breaking a spelling
    ///        rule of the book (setBookDictionary())
    void removeBookRuleAsked(const QString& ruleId);

    /// @brief The writer chose Add Name... on the context menu of a misspelled word: the
    ///        word is to be a name of the book's dictionary (setBookDictionary())
    void addNameAsked(const QString& word);

    /// @brief The writer chose a kind of Create Card on the context menu of a misspelled word
    ///        or of a selection (setCardKinds()): @p text is to be the name of a new card of
    ///        kind @p kind
    void createCardAsked(const QString& text, const QString& kind);

    /// @brief The writer chose Edit Rule... on the context menu of a place breaking a spelling
    ///        rule of the book (setBookDictionary())
    void editBookRuleAsked(const QString& ruleId);

    /// @brief Emitted when view mode changes
    /// @param mode The new view mode
    void viewModeChanged(ViewMode mode);

    /// @brief Emitted when typewriter scrolling is turned on or off
    void typewriterChanged(bool enabled);

    /// @brief Emitted when Focus is turned on or off
    void focusModeChanged(bool enabled);

    /// @brief Emitted when zoom factor changes
    void zoomChanged(double factor);

    /// @brief Emitted when appearance settings change
    void appearanceChanged();

    /// @brief Emitted when editor color mode changes (light/dark toggle)
    /// @param mode The new color mode
    void editorColorModeChanged(EditorColorMode mode);

    /// @brief Emitted when the current page changes (Page Mode)
    /// @param page The new current page number (1-based)
    void currentPageChanged(int page);

    /// @brief Emitted when the total page count changes (Page Mode)
    /// @param pages The new total page count
    void totalPagesChanged(int pages);

    /// @brief Emitted when Distraction-Free writing is turned on or off
    /// @param enabled true if it is now on
    void distractionFreeModeChanged(bool enabled);

    /// @brief Emitted when the mark of an annotation is clicked (the cursor stays)
    /// @param id The annotation's id
    void annotationMarkClicked(const QString& id);

    /// @brief Emitted when the card of an annotation is clicked: its fragment is selected,
    ///        or the cursor goes to its place
    /// @param id The annotation's id
    void annotationCardClicked(const QString& id);

    /// @brief Emitted when the writer asks to edit the text of an annotation: a double click
    ///        on its card, Edit Annotation in a menu
    /// @param id The annotation's id
    void annotationEditRequested(const QString& id);

    /// @brief Emitted when the text of an annotation's card is clicked: it is written there,
    ///        from where it was clicked
    /// @param id The annotation's id
    /// @param inText Where it was clicked, from the top left corner of the card's text, in
    ///        pixels of the editor
    void annotationCardTextPressed(const QString& id, const QPointF& inText);

    /// @brief The writer asks to write a note's text in its frame: a click on its text, a
    /// double click on its number, Edit Footnote in the menu
    void noteEditRequested(const QString& id);

    /// @brief The writer asks for the window of the field at a position: Edit Field... in the
    /// menu, a double click on it
    void fieldEditRequested(int position);

    /// @brief The notes of the text changed: one added, taken out, moved, of the other kind or
    ///        with another text (noteList()); the book numbers them again
    void notesChanged();

    /// @brief A click on an endnote of another text shown after the last paragraph (the
    ///        endnotes at the end of the book): the application opens that text and the note
    void bookEndnoteOpenAsked(const QString& elementId, const QString& id);

    /// @brief Emitted for Card Appearance and Colors... in the menu of a card
    void annotationCardSettingsRequested();

    /// @brief Emitted when the cards under the paragraphs come or go (showsAnnotationCards())
    /// @param shown Whether they are shown now
    void annotationCardsShownChanged(bool shown);

    /// @brief Emitted when a material or a card is chosen at the mark beside a paragraph: a
    /// click on the mark (a menu first when it names several), or its item in the context
    /// menu
    /// @param id What the mark names (ParagraphMark::ids)
    void paragraphMarkClicked(const QString& id);

    /// @brief Emitted when Restore Here is chosen at the scissors beside a paragraph: in the
    /// menu of a click on them, or in the context menu of the paragraph
    /// @param id The clipping, cut from the paragraph (ParagraphMark::ids)
    void clippingRestoreRequested(const QString& id);

    /// @brief Emitted when a paragraph is modified (text inserted/deleted)
    /// @param paragraphIndex Index of the modified paragraph
    void paragraphModified(int paragraphIndex);

    /// @brief Emitted when a new paragraph is inserted (after newline)
    /// @param paragraphIndex Index of the newly inserted paragraph
    void paragraphInserted(int paragraphIndex);

    /// @brief Emitted when a paragraph is removed (merged with adjacent)
    /// @param paragraphIndex Index of the removed paragraph
    void paragraphRemoved(int paragraphIndex);

protected:
    // =========================================================================
    // Event Handlers
    // =========================================================================

    /// @brief Takes the keys of the text before the window's shortcuts and Tab before the
    ///        focus chain (takeTabKey(), overridesShortcut()), shows the tooltips of the text
    ///        (showToolTip()), and places the find/replace bar again when its rows change (a
    ///        longer count of the matches)
    bool event(QEvent* event) override;

    /// @brief Paint event handler
    /// @param event The paint event
    ///
    /// The render pipeline draws the view (background, pages, text, cursor, selection and
    /// highlights); the distraction-free overlay is drawn on top.
    void paintEvent(QPaintEvent* event) override;

    /// @brief Resize event handler
    /// @param event The resize event
    ///
    /// Updates the layout width and viewport height when the widget resizes.
    void resizeEvent(QResizeEvent* event) override;

    /// @brief Focus in event handler
    /// @param event The focus event
    ///
    /// Triggers repaint to show cursor when editor gains focus.
    void focusInEvent(QFocusEvent* event) override;

    /// @brief Focus out event handler
    /// @param event The focus event
    ///
    /// Triggers repaint to hide cursor when editor loses focus.
    void focusOutEvent(QFocusEvent* event) override;

    /// @brief The spelling and grammar checks, which wait while the editor is hidden, go on
    void showEvent(QShowEvent* event) override;

    /// @brief Mouse wheel event handler
    /// @param event The wheel event
    ///
    /// Handles mouse wheel scrolling. Uses smooth scrolling if enabled.
    void wheelEvent(QWheelEvent* event) override;

    /// @brief Key press event handler
    /// @param event The key event
    ///
    /// The keys of the text (text_keys.h) for the system the program runs on, and typed
    /// characters. The shortcuts of the commands never come here: the window's actions take
    /// them first.
    void keyPressEvent(QKeyEvent* event) override;

    /// @brief Ctrl let go: the pointer over a link is the I-beam again
    void keyReleaseEvent(QKeyEvent* event) override;

    /// @brief Mouse press event handler (Phase 3.9/3.11)
    /// @param event The mouse event
    ///
    /// Handles click to position cursor, double-click to select word,
    /// triple-click to select paragraph. A press on the selected text may start
    /// dragging it (see mouseMoveEvent()).
    void mousePressEvent(QMouseEvent* event) override;

    /// @brief Mouse move event handler (Phase 3.10)
    /// @param event The mouse event
    ///
    /// Extends the selection while the button is held, scrolling when the mouse is
    /// beyond the top or bottom edge; starts dragging the selected text once the mouse
    /// moves far enough from a press on it. Without a button, shows an arrow over the
    /// selected text and an I-beam elsewhere.
    void mouseMoveEvent(QMouseEvent* event) override;

    /// @brief Mouse release event handler (Phase 3.10)
    /// @param event The mouse event
    void mouseReleaseEvent(QMouseEvent* event) override;

    /// @brief Mouse double-click event handler (Phase 3.11)
    /// @param event The mouse event
    ///
    /// Handles double-click to select word.
    void mouseDoubleClickEvent(QMouseEvent* event) override;

    /// @brief The mouse left the editor: no card is under it
    void leaveEvent(QEvent* event) override;

    /// @brief Accepts dragged content the editor can insert (Kalahari text or plain text)
    void dragEnterEvent(QDragEnterEvent* event) override;

    /// @brief Shows where dragged text would land; scrolls near the top and bottom edges
    void dragMoveEvent(QDragMoveEvent* event) override;

    /// @brief Hides the drop caret when the drag leaves the editor
    void dragLeaveEvent(QDragLeaveEvent* event) override;

    /// @brief Inserts dropped text at the drop point and selects it
    ///
    /// Text moved within the editor leaves its old place in the same undo step.
    void dropEvent(QDropEvent* event) override;

    /// @brief Context menu event handler (Phase 6.9)
    /// @param event The context menu event
    ///
    /// Shows context menu with spell check suggestions if over a misspelled word,
    /// otherwise shows default editing menu. From the keyboard it is the menu of the
    /// cursor's place (showContextMenuAtCursor()).
    void contextMenuEvent(QContextMenuEvent* event) override;

    /// @brief Input method event handler (Phase 4.5/4.6)
    /// @param event The input method event
    ///
    /// Handles IME composition and commit for CJK input.
    void inputMethodEvent(QInputMethodEvent* event) override;

    // The parts of the events of the keys, the input method and the mouse
    // (book_editor_input.cpp)

    /// @brief Tab and Shift+Tab: in a table to the next or the previous cell, at the start of
    ///        list items a level down or up, in the text a tab character (keyPressEvent());
    ///        elsewhere they go on from field to field, as in every program
    /// @return Whether the key was taken
    bool takeTabKey(QKeyEvent* event);

    /// @brief The keys of the text are the text's, before the shortcuts of the window: Edit >
    ///        Delete shows Delete, as word processors do, and the key deletes here as in any
    ///        text; so are the keys of an image being cropped or selected
    [[nodiscard]] bool overridesShortcut(const QKeyEvent& event) const;

    /// @brief A key taken by what is being worked on: Esc lets go of the edge of columns being
    ///        dragged; an image being cropped takes all keys (Enter crops it, Esc leaves it);
    ///        Esc leaves the selected image, Ctrl+] and Ctrl+[ resize it
    /// @return Whether the key was taken
    bool takeObjectKey(const QKeyEvent& event);

    /// @brief Type the character of a key (typesText()); Caps Lock is on when a letter comes
    ///        small with Shift or capital without it
    /// @return Whether it typed
    bool typeKeyCharacter(const QKeyEvent& event);

    /// @brief The text composed so far (m_preeditString) leaves the document; nothing is being
    ///        composed then
    void removePreeditText();

    /// @brief The text being composed goes into the document at the cursor, the cursor after
    ///        it (nothing without text)
    void insertPreeditText(const QString& preedit);

    /// @brief A press of the left button, without Shift, on what a click opens with the
    ///        cursor staying: an annotation's card or mark, the mark beside a paragraph, a
    ///        note's text, an endnote of another text
    /// @return Whether the press was on one
    bool pressMark(const QMouseEvent& event);

    /// @brief A Ctrl+click on a link, which opens, or on a cross-reference, which goes to its
    ///        caption's image
    /// @return Whether the press was on one
    bool pressLink(const QPointF& pos);

    /// @brief A press on the edge between two columns of a table starts dragging it
    /// @return Whether the press was on one
    bool pressColumnEdge(const QPointF& pos);

    /// @brief Count a click: one soon after the last, near it, is a double or triple click
    ///        (m_clickCount)
    /// @return Whether it is one of several
    bool countClick(const QPointF& pos);

    /// @brief A click in the text: a triple click selects the paragraph, a double click the
    ///        word; a press on the selected text may drag it; Shift+click extends the
    ///        selection; a click places the cursor and starts selecting with the mouse
    void placeClick(const QMouseEvent& event, bool multiClick);

    /// @brief The pointer's shape at a widget point (updatePointerShape())
    Qt::CursorShape pointerShapeAt(const QPointF& pos, Qt::KeyboardModifiers modifiers);

    /// @brief The pointer over what is dragged to set a size: the edge between two columns of a
    ///        table, a handle of the selected image; none elsewhere
    [[nodiscard]] std::optional<Qt::CursorShape> sizePointerAt(const QPointF& pos) const;

    /// @brief A double click on an annotation's card edits the annotation
    /// @return Whether it was on a card
    bool doubleClickCard(const QPointF& pos);

    /// @brief A double click on an image opens its properties; on a field, its window; on a
    ///        note, its text
    /// @return Whether it was on one
    bool doubleClickObject(const QPointF& pos);

public:
    /// @brief Input method query handler (Phase 4.7)
    /// @param query The query type
    /// @return Value for the queried property
    ///
    /// Provides information to IME about cursor position, selection, etc.
    [[nodiscard]] QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

private slots:
    /// @brief Handle scrollbar value change
    /// @param value New scrollbar value
    void onScrollBarValueChanged(int value);

    /// @brief Handle scroll animation value change
    /// @param value Current animation value
    void onScrollAnimationValueChanged(const QVariant& value);

    /// @brief Handle cursor blink timer timeout
    void onCursorBlinkTimeout();

private:
    /// @brief Setup internal components
    void setupComponents();

    /// @brief Whether a change the writer asked for is refused, as the text is read-only
    /// (isReadOnly()); then it says so (changeRefused())
    bool refusesChange();

    /// @brief The document and the view take tab guides (setTabGuidesOf()), without an undo
    ///        step: setTabGuides() and its undo and redo
    void applyTabGuides(const std::vector<double>& guides);

    /// @brief The width of the text, in millimetres; 0 before it has one
    [[nodiscard]] double textWidthMillimetres() const;

    /// @brief The guide of @p guides moveTabGuide() moves: the one it moved last, while the
    ///        cursor stays, else the one nearest the cursor; none without guides
    [[nodiscard]] std::optional<size_t> tabGuideToMove(const std::vector<double>& guides) const;

    /// @brief An item of the context menu that changes the text: greyed out while the text is
    /// only read, with the reason as its tooltip and its status tip (setReadOnlyReason())
    void disableWhileReadOnly(QAction* action) const;

    /// @brief Put the editor's cursor where an edit of the document ended, show it, and
    /// report the change
    void finishEdit(const QTextCursor& cursor);

    /// @brief insertFromMimeData() with text from other programs read as @p mode says
    void insertMimeDataAs(const QMimeData* source, PasteMode mode);

    /// @brief Go To: the place @p index of @p places (placePositions()), and the outcome
    GoToOutcome goToPlaceAt(PlaceKind kind, const std::vector<int>& places, int index);

    /// @brief Go To: the page of the number @p wanted, its own or on or back from the page of
    ///        the cursor
    GoToOutcome goToPageNumber(const PlaceNumber& wanted);

    /// @brief Go To: page @p page; @p beyond when the text has no such page
    GoToOutcome goToPageAt(int page, GoToResult beyond);

    /// @brief Go To: the note that shows the number @p shown ("iii", "*") among @p places
    GoToOutcome goToNoteNumber(const std::vector<int>& places, const QString& shown);

    /// @brief Whether the cursor is still where Go To left it at a place of @p places
    bool atLastPlace(PlaceKind kind, const std::vector<int>& places) const;

    /// @brief The index in @p places of the next place (@p next) or the one before: on from
    ///        the place Go To went to while the cursor stays there, else from the cursor
    int adjacentPlace(PlaceKind kind, const std::vector<int>& places, bool next) const;

    /// @brief The place of the cursor for Go To: where the selection starts, else the cursor
    int placeOfCursor() const;

    /// @brief How many of the places are before the cursor, which is the index of the next
    ///        one: an image or an annotation the cursor is at but which is not selected is
    ///        still ahead
    int placesBeforeCursor(PlaceKind kind, const std::vector<int>& places) const;

    /// @brief Remove the selected text
    /// @param keepAnnotations true: its annotations stay on its place; false: they go with
    ///        it (to the clipboard)
    /// @return false without a selection
    bool removeSelection(bool keepAnnotations);

    /// @brief Align the paragraph at the cursor, or the selected ones, as one undo step
    void setParagraphAlignment(Qt::Alignment alignment);

    /// @brief The paragraphs of text (not the objects) of the selection, or the one at the
    ///        cursor
    [[nodiscard]] std::vector<QTextBlock> selectedTextBlocks() const;

    /// @brief Give blocks new formats as one undo step that brings back the cursor and
    ///        selection it was made with; nothing to change, no step
    void setBlockFormats(const std::vector<std::pair<QTextBlock, QTextBlockFormat>>& formats);

    /// @brief List items among the selected paragraphs go @p direction levels down (Tab) or
    ///        up; with @p otherParagraphs the other paragraphs a step of the indent
    void changeIndent(int direction, bool otherParagraphs);

    /// @brief Whether Tab and Shift+Tab change the levels of list items here: at the start of
    ///        an item, or with a selection of paragraphs that are all list items
    [[nodiscard]] bool tabChangesListLevel() const;

    /// @brief Enter in an empty list item: the item goes one level up, or out of its list
    /// @return false where Enter starts a new paragraph
    bool endListAtEmptyItem();

    /// @brief Backspace at the start of a list item: its number or bullet goes, then the item
    ///        leaves its list
    /// @return false where Backspace deletes
    bool removeListMarkAtCursor();

    /// @brief Autocorrect: "* " starting a paragraph makes it a bulleted item, "1. " or "1) "
    ///        a numbered one
    /// @return Whether the paragraph became an item
    bool autoCorrectList(const QTextBlock& block);

    /// @brief Put back the cursor and selection the undo step just undone or redone
    /// recorded: the ones a step that changes no text (a paragraph format step, a step of
    /// annotations) was made with; for a replacement those before it when it is undone,
    /// the end of the replaced text when it is redone
    void restoreStepCursor();

    /// @brief What an undo level is besides a change of the text
    struct LevelKind {
        bool pasting = false;  ///< A paste (m_pasteLevels)
        bool moving = false;   ///< Words moved, not written (m_movedLevels)
        bool writing = false;  ///< The writer's own writing (m_writingLevels, isWriting())
    };

    /// @brief Announce that undo or redo changes level @p level: pastingStarted() for a paste,
    ///        movingStarted() for words moved
    LevelKind announceLevel(int level);

    /// @brief The end of the change of level @p level of @p kind: pastingFinished(),
    ///        movingFinished()
    void finishLevel(int level, LevelKind kind);

    // The cards of the annotations under the paragraphs (book_editor_cards.cpp)

    /// @brief Install the room under the paragraphs and the drawing of the cards in the
    ///        layout of a new document and in the render pipeline
    void setUpAnnotationCards();

    /// @brief Draw after a paragraph's text, in its coordinates: its notes (the continuous
    ///        views), the cards of its annotations under them
    void decorateParagraph(QPainter* painter, int paragraph);

    /// @brief The cards as the settings, the colors, the view and Distraction-Free say now;
    ///        the room under the paragraphs follows
    void updateAnnotationCards();

    /// @brief The layout asks again for the room under paragraphs (all: @p first 0, @p last
    ///        -1), and the view is painted again
    void updateAnnotationCardRoom(int first = 0, int last = -1);

    /// @brief Where the cards of a paragraph start, in its coordinates: under its text and
    ///        its spacing (-1: it has no cards)
    [[nodiscard]] qreal annotationCardsTop(const QTextBlock& block) const;

    /// @brief The room of the frame over a card follows its height in pixels at the zoom now
    void fitAnnotationCardWriting();

    /// @brief The paragraph whose cards an annotation's card is among (empty id: a new one
    ///        written in the frame; invalid: none)
    [[nodiscard]] QTextBlock annotationCardBlock(const QString& id) const;

    /// @brief The card at a point of the editor, and its part
    [[nodiscard]] std::optional<AnnotationCardHit> annotationCardAt(const QPointF& point) const;

    /// @brief The mouse moved: the card under it shows its menu button, and its fragment is
    ///        highlighted (as the settings say)
    /// @return Whether it is over a card
    bool hoverAnnotationCard(const QPointF& point);

    /// @brief A press of the left button on a card: what its part does
    /// @return Whether it was on a card
    bool pressAnnotationCard(const QPointF& point);

    /// @brief The tooltip of the part of a card at a point (empty: none)
    [[nodiscard]] QString annotationCardToolTip(const QPointF& point) const;

    /// @brief Scroll a card into view (as much of it as the view shows; its top first)
    void scrollToAnnotationCard(const QString& id);

    /// @brief The annotation not done whose fragment or place is at a place of the text: the
    ///        shortest one around it (empty: none)
    [[nodiscard]] QString annotationAt(const CursorPosition& position) const;

    /// @brief The items of an annotation, in the text's menu or a card's
    /// @param forCard The menu of its card: also Card Appearance and Colors...
    void addAnnotationActions(QMenu& menu, const QString& id, bool forCard);

    /// @brief Show the menu of an annotation's card
    void showAnnotationCardMenu(const QString& id, const QPoint& globalPos);

    /// @brief An annotation done or resolved, one undo step (Mark as Done, Mark as Resolved)
    void markAnnotationDone(const QString& id);

    /// @brief Start an undo step of annotations, or join the last undo step
    ///
    /// Such a step changes no text: undoing or redoing it brings back the cursor and
    /// selection it was made with (see restoreStepCursor()). End it with
    /// QTextCursor::endEditBlock().
    void beginAnnotationStep(QTextCursor& step, bool joinPreviousStep);

    /// @brief Update scroll manager viewport from widget size
    void updateViewport();

    /// @brief Setup the vertical scrollbar
    void setupScrollBar();

    /// @brief Update scrollbar range based on content height
    void updateScrollBarRange();

    /// @brief Show the horizontal scrollbar while the zoomed pages are wider than the view
    void updateHorizontalScrollBar();

    /// @brief Scroll the pages sideways (page mode; clamped to the pipeline's range)
    void setHorizontalScrollOffset(double x);

    /// @brief Move the cursor and the view by about one view height (-1 up, 1 down), the
    ///        cursor's line staying in its row of the view; in page mode by one page, the
    ///        cursor to the same line of the next (previous) page
    void moveCursorByViewHeight(double direction);

    /// @brief Zoom to a factor, keeping the document point under a widget point in place
    void applyZoom(double factor, const QPointF& fixedPoint);

    /// @brief The zoom at which the page with the gap on both sides fills the width left
    ///        of the scroll bar; 0 while the page has no size
    [[nodiscard]] double pageWidthZoom() const;

    /// @brief Apply setKeepsPageWidth(), and shrinkToPageWidthOnFirstShow() while it waits
    ///        for the first paint
    void applyPageWidthZoom();

    /// @brief Put the cursor line at the height of scrollCursorLineTo() again while it waits
    ///        for the first paint
    void applyFirstShowCursorLine();

    /// @brief Give the pipeline the page size, margins, gap and page numbers
    void applyPageLayout();

    /// @brief Give the pipeline the typewriter state, keeping the text in place on the
    ///        screen, and put the cursor line at the focus height when it is on and the
    ///        cursor line is in the view
    void applyTypewriter();

    /// @brief Emit currentPageChanged / totalPagesChanged when the numbers change
    void updatePageInfo();

    /// @brief Scroll so that a page's sheet starts at the top of the view (1-based page)
    void scrollToPageTop(int page);

    /// @brief Sync scrollbar value with scroll manager (without triggering signals)
    void syncScrollBarValue();

    /// @brief Sync pipeline state from BookEditor (Phase 12.3)
    ///
    /// Updates the render pipeline with current BookEditor state:
    /// - Text source (the QTextDocument)
    /// - Scroll position
    /// - Viewport size
    /// - Cursor position and selection
    /// - Appearance settings (colors, font, view mode)
    void syncPipelineState();
    void syncPipelineCursor();  ///< Lightweight cursor-only sync

    /// @brief Setup text source when document changes
    /// Call this ONCE when a new document is created
    void setupPipelineTextSource();

    /// @brief Update only scroll position (lightweight)
    void updatePipelineScroll();

    /// @brief Scroll room above and below the text, in document units
    /// @return {topPadding, bottomPadding}, as computed by the render pipeline
    [[nodiscard]] std::pair<double, double> getScrollPadding() const;

    /// @brief Start smooth scroll animation to target offset
    /// @param targetOffset Target scroll offset
    /// @param durationMs Animation length; the smooth scrolling duration when negative
    void startScrollAnimation(qreal targetOffset, int durationMs = -1);

    /// @brief Stop any running scroll animation
    void stopScrollAnimation();

    /// @brief Scroll the cursor line fully into the view, off its top and bottom edges
    ///
    /// The first line scrolls to the top of the document, showing the page's top margin.
    void scrollToCursorLine();

    /// @brief Scroll a page wider than the view sideways to show the cursor
    void scrollSidewaysToCursor();

    /// @brief Whether the cursor line is in the view, a part of it at least
    ///
    /// The view goes to the cursor for what is done at the cursor (typing, the keys, a search,
    /// going to a place). A change of the view or of a setting moves a cursor line that is in
    /// the view at most (typewriter scrolling, a view mode): a cursor scrolled out of the view
    /// stays out of it.
    [[nodiscard]] bool isCursorLineInView() const;

    /// @brief Scroll so that the line of @p position has its top at @p top of the view
    ///        (widget coordinates)
    ///
    /// Placing the line can bring paragraphs with estimated heights into view, and laying
    /// them out moves it, so a few rounds.
    void placeLineAt(const CursorPosition& position, double top);

    /// @brief The scroll position that shows the end of the text: the last line with the
    ///        page's bottom margin below it
    ///
    /// At the end of a long text in the continuous view the page ends there, as the scroll
    /// range does. Below a text shorter than a page, and on a last page the text does not
    /// fill, the range goes on over blank paper: the position stops short of it, at the start
    /// of the document when the text with its margins fits in the view.
    [[nodiscard]] qreal textEndScrollPosition() const;

    /// @brief Scroll the line with the cursor to the typewriter focus height
    /// @param animate Animate a short scroll (when smooth typewriter scrolling is on); a
    ///        jump of more than a view height is never animated
    void updateTypewriterScroll(bool animate = true);

    /// @brief Get the Y coordinate of the cursor in document coordinates
    /// @return The Y position of the cursor line in the document
    [[nodiscard]] qreal getCursorDocumentY() const;

    /// @brief Validate and clamp cursor position to valid range
    /// @param position The position to validate
    /// @return Validated position within document bounds
    [[nodiscard]] CursorPosition validateCursorPosition(const CursorPosition& position) const;

    /// @brief Repaint the area of the text cursor (the whole widget in Page Mode)
    void updateCursorArea();

    /// @brief Setup cursor blink timer
    void setupCursorBlinkTimer();

    /// @brief The document point under a widget point, through the same mapping as the
    ///        painting (the layout has the lines on their pages in page mode); a point in a
    ///        copy of a table's header rows, at the top of a page the table goes on to, is in
    ///        the header itself
    [[nodiscard]] QPointF documentPointAt(const QPointF& widgetPos) const;

    /// @brief The cursor position nearest to a widget point (documentPointAt(), the layout's
    ///        fuzzy hit test)
    [[nodiscard]] CursorPosition positionFromPoint(const QPointF& widgetPos) const;

    // Drag and drop of text (stage 3)

    /// @brief Whether a widget point is over the selected text (a press there may drag it)
    [[nodiscard]] bool isOverSelectedText(const QPointF& widgetPos) const;

    /// @brief The pointer's shape at a widget point, the mouse buttons up: a hand over an
    ///        annotation's mark and, with Ctrl, over a link; an arrow over the selected text
    void updatePointerShape(const QPointF& pos, Qt::KeyboardModifiers modifiers);

    /// @brief An edge between two columns of a table: the table, by the position where it
    ///        starts, and the column right of it
    struct ColumnEdge {
        int tableStart = -1;
        int column = 0;
    };

    /// @brief The table of the edge being dragged, found again by where it starts: nullptr
    ///        without a drag, or once the text has no table starting there
    [[nodiscard]] QTextTable* columnDragTable() const;

    /// @brief The edge between two columns at a widget point, within a few pixels of it, in a
    ///        text that can change (dragging it sets the widths of the two columns)
    [[nodiscard]] std::optional<ColumnEdge> columnEdgeAt(const QPointF& widgetPos) const;

    /// @brief The edge being dragged follows the mouse, between the edges next to it
    void dragColumnEdge(const QPointF& widgetPos);

    /// @brief Draw the line where the edge being dragged goes
    void paintColumnGuide(QPainter& painter) const;

    // Images: selected, resized by the handles in their corners
    // (book_editor_image_selection.cpp)

    /// @brief A corner of an image, with a handle when the image is selected
    enum class ImageCorner { TopLeft, TopRight, BottomLeft, BottomRight };

    /// @brief An image being resized by a handle
    struct ImageResize {
        int position = 0;                               ///< The image's character
        ImageCorner corner = ImageCorner::BottomRight;  ///< The handle dragged
        QRectF start;                                   ///< The image in the widget, pressed
        QPointF pressed;                                ///< Where the handle was pressed
        QRectF preview;                                 ///< Where the image goes
    };

    /// @brief The handle of the selected image at a widget point, in a text that can change
    [[nodiscard]] std::optional<ImageCorner> imageHandleAt(const QPointF& widgetPos) const;

    /// @brief The handle of a corner of an image's rectangle, in the widget
    static QRectF imageHandleRect(const QRectF& image, ImageCorner corner);

    /// @brief A press of the left button on an image or the handle of the selected one: a
    ///        handle starts resizing, an image is selected (dragged, it moves as selected
    ///        text does)
    /// @return Whether the press was on one
    bool pressImage(const QPointF& widgetPos);

    /// @brief The image being resized follows the handle, in proportion, within its line
    void dragImageHandle(const QPointF& widgetPos);

    /// @brief The handle let go: the image gets the size of the preview (one undo step)
    void finishImageResize();

    /// @brief What the label beside a resized image says: its new width in its unit
    [[nodiscard]] QString imageWidthLabel(int position, qreal widgetWidth) const;

    /// @brief The size of a label beside an image: the width of an image being resized,
    ///        what the keys of cropping do
    [[nodiscard]] QSizeF imageLabelSize(const QString& label) const;

    /// @brief Draw a label beside an image at a widget point (its top left corner), moved
    ///        inside the view where it would leave it; nothing for an empty label
    void paintImageLabel(QPainter& painter, const QString& label, const QPointF& at) const;

    /// @brief An image being cropped in the text (startImageCrop())
    struct ImageCropping {
        int position = 0;       ///< The image's character
        ImageProperties image;  ///< The image as it was when the cropping began
        ImageCrop crop;         ///< The crop of its sides as shown, as the marks set it
        unsigned sides = 0U;    ///< The sides whose mark is dragged (bits, left first); 0: none
        QPointF pressed;        ///< Where that mark was pressed
        ImageCrop pressedCrop;  ///< The crop then
    };

    /// @brief The image being cropped as it still is in the text: std::nullopt (and the
    ///        cropping dropped) when it has changed or gone
    [[nodiscard]] const ImageCropping* imageCropping() const;

    /// @brief The whole picture of the image being cropped (its crop taken off) and the part
    ///        of it the marks keep, in the widget
    [[nodiscard]] std::optional<std::pair<QRectF, QRectF>> imageCropRects() const;

    /// @brief The sides whose mark is at a widget point (a corner's: two of them); 0: none
    [[nodiscard]] unsigned imageCropSidesAt(const QPointF& widgetPos) const;

    /// @brief The pointer over the image being cropped: arrows over a mark, the arrow over
    ///        the picture; std::nullopt elsewhere or with no image being cropped
    [[nodiscard]] std::optional<Qt::CursorShape> imageCropPointerAt(const QPointF& widgetPos) const;

    /// @brief A press of the left button while an image is being cropped: on a mark it
    ///        starts dragging it, elsewhere on the image it does nothing, outside the image
    ///        it crops it
    /// @return Whether the press was taken (outside the image it goes on to the text)
    bool pressImageCrop(const QPointF& widgetPos);

    /// @brief The mark being dragged follows the mouse, leaving some of the picture
    void dragImageCrop(const QPointF& widgetPos);

    /// @brief Draw the image being cropped: its cut parts faint around it, the marks and
    ///        what the keys do
    void paintImageCropping(QPainter& painter) const;

    /// @brief Esc on the selected image: back to the text, the cursor after the image
    /// @return Whether an image was selected
    bool leaveSelectedImage();

    /// @brief Whether a key is Ctrl+] (true: larger) or Ctrl+[ (false: smaller), the keys of
    ///        the size of the selected image
    static std::optional<bool> imageResizeKey(const QKeyEvent& event);

    /// @brief Draw the selected image's frame and handles, the preview of a resize and its
    ///        label, and the selection's color over the images among selected text
    void paintImageSelection(QPainter& painter) const;

    /// @brief Draw the selection's color over the images among selected text, in the
    ///        paragraphs in view
    void paintSelectedTextImages(QPainter& painter) const;

    /// @brief Draw the selected image's frame and handles, and the preview of its resize or
    ///        the label of its width resized by the keys
    /// @param position The image's character
    void paintSelectedImage(QPainter& painter, int position) const;

    /// @brief Draw the frame of the selected image in the selection's color, and a handle in
    ///        each corner where it can be resized
    /// @param image The image in the widget
    void paintImageFrame(QPainter& painter, const QRectF& image) const;

    /// @brief Draw the outline of the new size of an image being resized, and a label with
    ///        its width beside the handle
    void paintImageResize(QPainter& painter, const ImageResize& resize) const;

    /// @brief Add the items of the selected image to a context menu: Image Properties...,
    ///        Add Caption, Change Image..., Original Size, Save as Image...
    void addImageActions(QMenu& menu, int position);

    /// @brief Add the application's commands of the Image menu to a context menu
    ///        (setContextMenuImageActions()), with the Image menu's submenus
    void addImageMenuCommands(QMenu& menu) const;

    /// @brief Add the editor's own items of an image to a context menu, where the
    ///        application gives no commands of the Image menu
    /// @param position The image's character
    /// @param image The image
    void addOwnImageActions(QMenu& menu, int position, const ImageProperties& image);

    /// @brief Add the items of a note to a context menu: Edit Footnote, Convert to Endnote (or
    ///        Footnote), Delete Footnote
    void addNoteActions(QMenu& menu, const NotePlace& note);

    /// @brief The items of the context menu for a field of text_fields.h at a position: Edit
    ///        Field..., Convert to Text
    void addFieldActions(QMenu& menu, int position);

    /// @brief The word count fields show the words of the text as they are now
    void refreshFieldWords();

    /// @brief The tooltip of the field of text_fields.h at a position: what it shows, and for
    ///        the page in a view without pages where it is shown
    QString fieldToolTip(int position) const;

    /// @brief The note whose text is at a point of the widget: its id; empty: none (or an
    ///        endnote of another text: bookEndnoteAt())
    [[nodiscard]] QString noteTextAt(const QPointF& widgetPos) const;

    // The tooltips of the text (book_editor_tooltips.cpp)

    /// @brief Show the tooltip of what is at the pointer of a tooltip event; with nothing
    ///        there, hide it and ignore the event
    void showToolTip(QHelpEvent& help);

    /// @brief The tooltip of a point of the view: an annotation's card or mark, the mark
    ///        beside a paragraph, a field, a note's number, a link; empty over anything else
    [[nodiscard]] QString toolTipAt(const QPointF& point) const;

    /// @brief The tooltip of a note's number: its name and its text, as the frame shows them
    [[nodiscard]] QString noteToolTip(const Footnote& note) const;

    /// @brief The endnote of another text whose text is at a point of the widget: its text and
    ///        its id there (std::nullopt: none)
    [[nodiscard]] std::optional<std::pair<QString, QString>> bookEndnoteAt(
        const QPointF& widgetPos) const;

    /// @brief Compare the notes with the ones announced, once the edits of a step are done
    ///        (notesChanged())
    void checkNotesSoon();

    /// @brief A new note taken out (cancelNewNote(), undoNewNote()): its insertion undone,
    ///        which Redo does again when @p redoable; removed when something was done since
    void takeOutNewNote(const QString& id, bool redoable);

    /// @brief Whether a position lies in the selection, its ends included
    [[nodiscard]] bool isInSelection(const CursorPosition& position) const;

    /// @brief Whether insertFromMimeData() can insert the content: Kalahari's text, text, and
    ///        with a folder of images a picture or files of pictures
    bool canInsertFromMimeData(const QMimeData* source) const;

    /// @brief Insert the pictures of MIME data at the cursor: the files of pictures (dropped
    ///        from a folder), or a picture alone (a screenshot) saved as a PNG file
    /// @return Whether the data was pictures (inserted, or not where the text has no folder of
    ///         images); false for Kalahari's text and for text
    bool insertPicturesOf(const QMimeData& source);

    /// @brief The images of text pasted from another book's folder (MIME_IMAGES_FOLDER),
    ///        between @p from and the cursor's position: their files copied into this one's
    ///        folder of images, the images naming the copies, in the paste's undo step
    void adoptPastedImages(const QMimeData& source, int from, const QTextCursor& cursor);

    /// @brief Drag the selected text (copy or move)
    ///
    /// Text moved to another widget or program is removed here once dropped; a move
    /// within the editor is done by dropEvent().
    void startTextDrag();

    /// @brief Extend the mouse selection to a point (past the top or bottom edge: to the
    /// first or last visible line)
    void extendMouseSelection(const QPointF& widgetPos);

    /// @brief Scroll while the mouse is beyond the top or bottom edge during selection,
    /// or near it while text is dragged over the editor
    void updateAutoScroll(const QPointF& widgetPos, bool forDrop);

    /// @brief Stop scrolling started by updateAutoScroll()
    void stopAutoScroll();

    /// @brief Pixels to scroll at the last mouse position (negative: up; 0: none)
    [[nodiscard]] double autoScrollStep() const;

    /// @brief Scroll one step and follow the mouse with the selection or the drop caret
    void onAutoScrollTimeout();

    /// @brief Update paragraph layouts with current selection state
    void updateSelectionInLayouts();

    /// @brief Whether the spelling and grammar of a block are checked: a paragraph of text in a
    ///        style with checking (not Code, not an object)
    [[nodiscard]] bool isCheckedParagraph(const QTextBlock& block) const;

    /// @brief Check the spelling and grammar of paragraphs again, as their style changed
    void checkParagraphsAgain(const std::vector<QTextBlock>& blocks);

    /// @brief Delete next to an object with Backspace or Delete, the object being one
    ///        character: it goes whole, and an empty paragraph next to it goes; the cursor
    ///        goes over the paragraph break between an object and text
    /// @return false when the cursor is not next to an object: the key deletes as in text
    bool deleteAtObject(bool backward);

    // --- Tables (book_editor_tables.cpp) ---

    /// @brief Tab and Shift+Tab in a table: the cursor goes to the start of the next or the
    ///        previous cell; Tab in the last cell adds a row first (not in a read-only text)
    /// @return false outside a table
    bool moveToCell(bool back);

    /// @brief Add a row to the end of a table, as one undo step
    void appendTableRow(QTextTable& table);

    /// @brief The format of the paragraph of a new cell: in the style of a table row when the
    ///        book has the styles of tables (cellParagraphFormat() gives a header row its
    ///        own), else Normal
    [[nodiscard]] QTextBlockFormat tableCellFormat() const;

    /// @brief The paragraph Up or Down goes to from the first or the last line of @p block
    ///        where a table is next to it: the cell above or below in the column under
    ///        @p x (layout coordinates), or the paragraph before or after the table
    /// @return std::nullopt where it goes to the paragraph before or after @p block
    [[nodiscard]] std::optional<int> verticalNeighbourInTable(const QTextBlock& block, bool up,
                                                              qreal x) const;

    /// @brief Backspace or Delete at a break at a table: cells do not join, nor a cell and
    ///        the paragraph next to the table; an empty paragraph next to a table goes
    ///        (where the table does not need it), and the cursor goes into the table
    /// @return false where the break next to the cursor is not at a table
    bool deleteAtTableEdge(bool backward);

    /// @brief The selection as a cursor for an edit that removes or replaces it
    ///
    /// A selection going into, out of or across a table loses its text first, the cells
    /// staying (removeKeepingTables(), an undo step of its own): the cursor is at its
    /// start then, without a selection.
    QTextCursor selectionToReplace();

    // --- Captions (book_editor_captions.cpp) ---

    /// @brief Compare the captions with the ones announced, once the edits of a step are done
    ///        (captionsChanged())
    void checkCaptionsSoon();

    /// @brief The format of the character at a position
    [[nodiscard]] QTextCharFormat captionNumberCharFormat(int position) const;

    /// @brief Whether a caption's numbers may go: none, or the confirmation lets them
    bool confirmCaptionRemoval(const QTextBlock& caption);

    /// @brief Whether an image's caption may change into the one wanted: when its number goes
    ///        (cross-references name it), as the confirmation says
    bool mayChangeCaption(int position, const ImageCaption& caption, const ImageCaption& wanted);

    /// @brief Another picture of an image (setImagePropertiesData()): its file copied in, its
    ///        own size unless the size and the crop stay
    /// @return false when the file is not a picture or could not be copied
    bool takeNewPicture(const ImagePropertiesData& propertiesData, ImageProperties& image);

    /// @brief Change an image and its caption in one step of Undo (none: it stays); the image
    ///        selected after
    /// @return Whether it was done
    bool changeImage(int position, const std::optional<ImageProperties>& image,
                     const std::optional<ImageCaption>& caption);

    /// @brief A new empty caption's block next to an image's (before it when @p above), aligned
    ///        as the image, the cursor in it
    static QTextBlock newCaptionBlock(QTextCursor& cursor, const QTextBlock& imageBlock,
                                      bool above);

    /// @brief A new caption's block next to an image's (before it when @p above), the
    ///        cursor in it
    static QTextBlock insertCaptionBlock(QTextCursor& cursor, const QTextBlock& imageBlock,
                                         const QTextBlockFormat& format,
                                         const QTextCharFormat& charFormat, bool above);

    /// @brief The caption of a caption's block, as the windows show it (shown false for an
    ///        invalid block)
    [[nodiscard]] ImageCaption captionOfBlock(const QTextBlock& block) const;

    /// @brief The number a caption of a label has in a caption's block (invalid: none), or
    ///        would get at a place of the document
    [[nodiscard]] QString captionNumberIn(const QTextBlock& caption, int place,
                                          const QString& label) const;

    /// @brief Give the image (@p table false) or the table at a position the caption, as one
    ///        undo step (setImageCaption(), setTableCaption())
    bool setCaptionOf(int position, bool table, const ImageCaption& caption);

    /// @brief Change the caption of the image (@p table false) or the table at @p position to
    ///        @p wanted as one undo step; @p block is its caption's block now (invalid: none)
    void replaceCaption(int position, bool table, const QTextBlock& block,
                        const ImageCaption& wanted, const ImageCaption& current);

    /// @brief The caption's block of a shown caption (replaceCaption()): @p block when it is on
    ///        the side @p above asks for, else moved there with its text and formatting, or a
    ///        new one when there is none; @p target follows the image or the table
    QTextBlock shownCaptionBlock(QTextCursor& cursor, const QTextCursor& target,
                                 const QTextBlock& block, bool table, bool above);

    /// @brief A new caption's block on its side (@p above) of the image or the table that
    ///        @p target follows, the cursor in it; invalid when the table is not there
    QTextBlock insertCaptionBlockAt(QTextCursor& cursor, const QTextCursor& target, bool table,
                                    const QTextBlockFormat& format,
                                    const QTextCharFormat& charFormat, bool above);

    /// @brief A new caption's block right before a table (@p above) or right after it, the
    ///        cursor in it: an empty paragraph the table needs there (at the start of the text,
    ///        between two tables) becomes the caption
    static QTextBlock insertTableCaptionBlock(QTextCursor& cursor, const QTextTable& table,
                                       const QTextBlockFormat& format,
                                       const QTextCharFormat& charFormat, bool above);

    /// @brief Write a caption into its block: the text after its number when it changed, and
    ///        the label and the number before it (a number keeps its id)
    void writeCaption(QTextCursor& cursor, const QTextBlock& block, const ImageCaption& wanted,
                      const ImageCaption& current);

    /// @brief Delete or Backspace at an image with a caption: both go, as one undo step,
    ///        after asking when cross-references may name the caption
    /// @return false when the image has no caption (it goes as any character)
    bool removeImageWithCaption(int position);

    /// @brief Ctrl+click: go to the caption (of another text: captionOpenAsked())
    void followCaptionLink(const CaptionLink& link);

    /// @brief Pasted numbers whose ids the book has already get ids of their own
    void renewPastedCaptionIds(int from, int to);

    /// @brief The pasted notes in [from, to) whose ids the text has elsewhere get ids of their
    ///        own, in the paste's undo step (a note cut and pasted keeps its id: it is gone)
    void renewPastedNoteIds(int from, int to);

    // --- The Table menu (book_editor_table_commands.cpp, book_editor_sorting.cpp) ---

    /// @brief Start an undo step of a change of a table: undone, it brings back the cursor
    ///        and the selection it was made with
    void beginTableStep(QTextCursor& cursor);

    /// @brief End the step: redone, it brings back the cursor at @p position with the
    ///        selection from @p anchor (none: the same place), which the editor gets now
    void endTableStep(QTextCursor& cursor, int position, int anchor = -1);

    /// @brief A change of a table in one undo step (beginTableStep(), endTableStep()), the
    ///        cursor and the selection staying at their text
    void changeTableInPlace(const std::function<void(QTextCursor&)>& change);

    /// @brief Move the rows of the cells past the row next to them (moveParagraphsOrRows())
    bool moveTableRows(const TableCellRange& cells, bool down);

    /// @brief Move the selected paragraphs, outside a table, past the paragraph, the object or
    ///        the table next to them (moveParagraphsOrRows())
    bool moveSelectedParagraphs(bool down);

    /// @brief Clear the selected cells (one undo step); the cursor goes to the first one
    /// @return false without a selection of cells
    bool clearSelectedCells(bool keepAnnotations);

    /// @brief The blocks of the paragraphs the selection covers (a selection ending at the
    ///        start of a paragraph does not cover it), or the cursor's: the first and the last
    [[nodiscard]] std::pair<int, int> selectedBlockRange() const;

    /// @brief The paragraphs outside tables Table > Sort... sorts: the selected ones (more
    ///        than one), else the items of the cursor's list; std::nullopt for none, or with
    ///        an object or a table among them
    [[nodiscard]] std::optional<std::pair<int, int>> sortedParagraphs() const;

    /// @brief The rows of a table Table > Sort... sorts, all its columns (see sortSubject());
    ///        std::nullopt for fewer than two, or rows with cells spanning rows
    [[nodiscard]] std::optional<TableCellRange> sortedRows() const;

    /// @brief Sort the rows sortedRows() names, as one undo step; the cursor goes to the
    ///        start of the sorted rows, the selected cells stay selected
    void sortTableRows(const SortOptions& options);

    /// @brief Sort the paragraphs sortedParagraphs() names by their texts, as one undo step;
    ///        the sorted paragraphs stay selected (the cursor's list: the cursor at its start)
    void sortParagraphs(SortOptions options);

    /// @brief Select word at cursor position (Phase 3.11)
    void selectWordAtCursor();

    /// @brief Select paragraph at cursor position (Phase 3.11)
    void selectParagraphAtCursor();

    /// @brief Find word boundaries at given position
    /// @param paraIndex Paragraph index
    /// @param offset Character offset within paragraph
    /// @return Pair of (start, end) offsets for the word
    [[nodiscard]] std::pair<int, int> findWordBoundaries(int paraIndex, int offset) const;

    /// @brief Extend selection with shift key (Phase 3.12)
    /// @param newCursor The new cursor position
    void extendSelection(const CursorPosition& newCursor);

    // =========================================================================
    // The keys of the text (text_keys.h)
    // =========================================================================

    /// @brief Do what a key of the text does to the text or the view (performTextKey())
    /// @return false for a key moving the cursor: nothing done
    bool editByTextKey(TextKeyAction action);

    /// @brief Move the cursor as a key of the text does (performTextKey())
    void moveByTextKey(TextKeyAction action, bool select);

    /// @brief Delete to the start of the line on the screen; at its start, the character
    ///        before it, as Backspace
    void deleteToLineStart();

    /// @brief Where a move of the keys of the text by words, lines on the screen or
    ///        paragraphs takes the cursor from a position (the position itself for any
    ///        other action)
    [[nodiscard]] CursorPosition textKeyTarget(TextKeyAction action,
                                               const CursorPosition& from) const;

    /// @brief The start of the line on the screen a position is on
    [[nodiscard]] CursorPosition lineStartOf(const CursorPosition& position) const;

    /// @brief The end of the line on the screen a position is on (before the space a
    ///        wrapped line breaks at)
    [[nodiscard]] CursorPosition lineEndOf(const CursorPosition& position) const;

    /// @brief The height of the view below the find/replace bar over its top, in document
    ///        units (the whole view while the bar is closed)
    [[nodiscard]] double viewHeightBelowBar() const;

    /// @brief Scroll the view by its height below the find/replace bar (-1 up, 1 down); the
    ///        cursor stays
    void scrollByViewHeight(double direction);

    /// @brief Scroll the cursor's line to the middle of the view below the find/replace bar
    void centerCursorInView();

    /// @brief Delete from the cursor to a position, or the selection when there is one
    ///
    /// The annotations of the deleted text stay on its place.
    void deleteTo(const CursorPosition& position);

    /// @brief Delete the last mark of the character before the cursor (é becomes e), or
    ///        the character when it has none
    void deleteDiacritic();

    /// @brief Delete to the end of the paragraph, or the paragraph break at its end, and
    ///        keep the text for yank(); presses in a row keep all they deleted
    void killToParagraphEnd();

    /// @brief Type the text the last presses of killToParagraphEnd() deleted
    void yank();

    /// @brief Swap the characters on both sides of the cursor and go past them; at the end
    ///        of a paragraph swap the two before it
    void transposeCharacters();

    // =========================================================================
    // Distraction-Free writing
    // =========================================================================

    /// @brief Paint the Distraction-Free overlay (while it is on)
    /// @param painter The painter to draw with
    ///
    /// Darkens the sides of the view toward its edges and draws the word count at the
    /// bottom center, the hint at the top center and the optional clock at the top right.
    /// The texts fade with m_uiOpacity.
    void paintDistractionFreeOverlay(QPainter& painter);

    /// @brief Start UI fade animation
    ///
    /// Sets m_uiOpacity to 1.0 and starts the fade timer.
    /// When timer fires, opacity gradually fades to 0.
    void startUiFade();

    /// @brief In Distraction-Free, the texts at the edges come back when the mouse nears an
    ///        edge (as the settings say)
    void revealUiNearEdge(const QPointF& pos);

    // =========================================================================
    // Formatting Helpers (Phase 7.2)
    // =========================================================================

    /// @brief Inline formatting the commands of the Format menu toggle
    enum class InlineFormat {
        Bold,
        Italic,
        Underline,
        Strikethrough,
        Superscript,
        Subscript,
        SmallCaps,
        AllCaps
    };

    /// @brief Toggle an inline format on the selection, the word with the cursor or the text
    ///        typed next
    ///
    /// On text, the format goes when all of it has it, else all of it gets it. For the text
    /// typed next the format is relative to the one the text there has: given twice, it is
    /// as without it.
    void toggleFormat(InlineFormat formatType);

    /// @brief Whether all of the selection has an inline format, or the text typed at the
    ///        cursor would have it
    [[nodiscard]] bool hasFormat(InlineFormat formatType) const;

    /// @brief Whether every character of a range has an inline format
    [[nodiscard]] bool rangeHasFormat(const SelectionRange& range, InlineFormat formatType) const;

    /// @brief Whether a character format has an inline format
    static bool formatHas(const QTextCharFormat& format, InlineFormat formatType);

    /// @brief The name of an inline format (for the log)
    static const char* formatName(InlineFormat formatType);

    /// @brief A format with an inline format on (true), off (false), or without it (nullopt:
    ///        as the text's place gives it)
    static QTextCharFormat withFormat(QTextCharFormat format, InlineFormat formatType,
                                      std::optional<bool> on);

    /// @brief Turn an inline format of a format on or off
    static void turnFormat(QTextCharFormat& format, InlineFormat formatType, bool on);

    /// @brief The pending format that turns off the inline formats, the capitals and the
    ///        letter spacing the place's format @p place has (clearFormatting())
    static QTextCharFormat formattingTurnedOff(const QTextCharFormat& place);

    /// @brief The text a character format given now goes on: the selection, or the word the
    ///        cursor is inside of (not at its start or end)
    /// @return None elsewhere: the format goes on the text typed next
    [[nodiscard]] std::optional<SelectionRange> formatRange() const;

    /// @brief Merge a character format into a range, as one undo step
    ///
    /// Undoing or redoing it brings back the cursor and selection it was made with.
    void applyCharFormat(const SelectionRange& range, const QTextCharFormat& format);

    /// @brief The format given without a selection for the text typed next, while the
    ///        cursor is at its place with no selection (else an empty format)
    [[nodiscard]] QTextCharFormat pendingFormat() const;

    /// @brief Make a format the one of the text typed next at the cursor's place
    void setPendingFormat(const QTextCharFormat& format);

    /// @brief The format the cursor's place gives typed text (insertionFormat())
    [[nodiscard]] QTextCharFormat placeFormat() const;

    /// @brief The format of the text typed at the cursor: the place's with the pending one
    [[nodiscard]] QTextCharFormat typingFormat() const;

    /// @brief The font family text with a format shows: its own, or the editor's
    [[nodiscard]] QString fontFamilyOf(const QTextCharFormat& format) const;

    /// @brief The font size text with a format shows: its own, or the editor's
    [[nodiscard]] int fontSizeOf(const QTextCharFormat& format) const;

    /// @brief The font size text with a format shows, in points with their fraction
    [[nodiscard]] qreal fontPointSizeOf(const QTextCharFormat& format) const;

    /// @brief The character formatting text with a format shows (shownCharacterFormat())
    [[nodiscard]] CharacterFormat characterFormatOf(const QTextCharFormat& format) const;

    /// @brief A piece of text with the format it gets; of an empty paragraph, the format
    ///        typed text gets there (its block's character format)
    struct FormatPiece {
        int from = 0;
        int to = 0;
        QTextCharFormat format;
        bool emptyParagraph = false;
    };

    /// @brief The pieces of a range whose formats @p change changes, objects aside, with
    ///        their changed formats; the empty paragraphs in it are pieces too
    std::vector<FormatPiece> changedFormatPieces(
        const SelectionRange& range, const std::function<void(QTextCharFormat&)>& change) const;

    /// @brief The pieces of a paragraph's text (objects aside), and the end of an empty
    ///        paragraph, that lose properties of their formats @p cleared, with their formats
    ///        without them (applyNewParagraphStyle())
    static std::vector<FormatPiece> piecesWithout(const QTextBlock& block,
                                                  const QList<int>& cleared);

    /// @brief Give pieces of text and blocks their formats as one undo step that brings back
    ///        the cursor and selection it was made with; nothing to change, no step
    void setFormats(const std::vector<FormatPiece>& pieces,
                    const std::vector<std::pair<QTextBlock, QTextBlockFormat>>& blocks = {});

    /// @brief Change the format of the selection or the word with the cursor (one undo
    ///        step), else of the text typed next
    void changeCharFormat(const std::function<void(QTextCharFormat&)>& change);

    /// @brief The pending format with which the text typed at the cursor has @p wanted: the
    ///        parts in which it differs from the place's
    [[nodiscard]] QTextCharFormat pendingFor(const QTextCharFormat& wanted) const;

    QScrollBar* m_verticalScrollBar = nullptr;              ///< Vertical scrollbar
    QScrollBar* m_horizontalScrollBar = nullptr;            ///< Horizontal scrollbar (zoomed pages)
    int m_lastCurrentPage = -1;                             ///< Page number last emitted
    int m_lastTotalPages = -1;                              ///< Page count last emitted
    QVariantAnimation* m_scrollAnimation = nullptr;         ///< Smooth scroll animation
    bool m_pointerMovesCursor = false;                      ///< A mouse or drop event moves the cursor
                                                            ///< (typewriter scrolling leaves the view)

    /// @brief Default smooth scroll duration in milliseconds
    static constexpr int DEFAULT_SMOOTH_SCROLL_DURATION = 150;
    /// @brief Default cursor blink interval in milliseconds
    static constexpr int DEFAULT_CURSOR_BLINK_INTERVAL = 500;

    bool m_smoothScrollingEnabled = false;                  ///< Enable smooth scrolling; disabled
                                                            ///< by default for stability in tests
    /// Smooth scroll animation duration (ms)
    int m_smoothScrollDuration = DEFAULT_SMOOTH_SCROLL_DURATION;
    bool m_updatingScrollBar = false;                       ///< Flag to prevent scroll signal loops
    bool m_paintingWholeView = false;                       ///< A paint of the whole view runs
    bool m_shrinkOnFirstShow = false;                       ///< shrinkToPageWidthOnFirstShow() waits
                                                            ///< for the first paint
    bool m_keepsPageWidth = false;                          ///< setKeepsPageWidth()
    qreal m_cursorLineHeightOnFirstShow = -1.0;             ///< scrollCursorLineTo() waits for the
                                                            ///< first paint (none below 0)

    // The guide moveTabGuide() moved last, and the cursor it was moved from
    std::optional<double> m_movedTabGuide;
    CursorPosition m_movedTabGuideCursor;

    // Cursor state (Phase 3.4 + 3.5)
    CursorPosition m_cursorPosition;                            ///< Current cursor position
    QTimer* m_cursorBlinkTimer = nullptr;                       ///< Timer for cursor blinking
    bool m_cursorVisible = true;                                ///< Current blink state
                                                                ///< (visible/hidden)
    bool m_cursorBlinkingEnabled = true;                        ///< Enable cursor blinking
    int m_cursorBlinkInterval = DEFAULT_CURSOR_BLINK_INTERVAL;  ///< Blink interval in milliseconds

    // Cursor navigation state (Phase 3.6/3.7/3.8)
    qreal m_preferredCursorX = 0.0;                         ///< Preferred X position for vertical movement
    bool m_preferredCursorXValid = false;                   ///< Is m_preferredCursorX valid?
    CursorPosition m_preferredCursorXPosition;              ///< Cursor position the last vertical move gave
                                                            ///< (m_preferredCursorX holds only there)

    /// @brief A Page Up/Down move: where it found the cursor, and the cursor's row then (how
    /// far below the top of the view its line starts, in document units)
    struct PageMove {
        CursorPosition cursor;
        double row = 0.0;
        int pageLine = 0;  ///< Page mode: the cursor's line on its page, from 0
    };
    class PageKeyMove;  ///< One press of Page Up or Page Down (book_editor_page_keys.cpp)
    std::vector<PageMove> m_pageMoves;                      ///< Page Up/Down moves in a row, one way
    double m_pageMovesDirection = 0.0;                      ///< Their way: 1 down, -1 up
    CursorPosition m_pageMoveCursor{.paragraph = -1,
                                    .offset = -1};  ///< Cursor position the last of them gave

    // killToParagraphEnd() presses in a row: the cursor and the document's revision the
    // last of them left
    CursorPosition m_killCursor{.paragraph = -1, .offset = -1};
    int m_killRevision = -1;

    // Selection state (Phase 3.10)
    SelectionRange m_selection;                             ///< Current selection range
    CursorPosition m_selectionAnchor;                       ///< Anchor point for selection
    bool m_isDragging = false;                              ///< Is mouse drag selection in progress?

    // Click tracking for double/triple click (Phase 3.11)
    QTimer* m_clickTimer = nullptr;                         ///< Timer for click counting
    int m_clickCount = 0;                                   ///< Number of consecutive clicks
    QPointF m_lastClickPos;                                 ///< Position of last click
    static constexpr int MULTI_CLICK_INTERVAL = 400;        ///< Max interval between clicks (ms)
    static constexpr qreal MULTI_CLICK_DISTANCE = 5.0;      ///< Max distance for multi-click

    // Drag and drop of text (stage 3)
    bool m_textDragPending = false;     ///< Press on the selection: drags once the mouse moves far enough
    std::optional<ColumnEdge> m_columnDrag;  ///< The edge of columns being dragged
    std::optional<ImageResize> m_imageResize;  ///< The image whose handle is dragged
    mutable std::optional<ImageCropping> m_imageCropping;  ///< The image cropped in the text
    int m_keyResizedImage = -1;  ///< The image resized by Ctrl+] or Ctrl+[: its label shows
    QTimer* m_keyResizeLabelTimer = nullptr;  ///< Hides that label
    bool m_imagePressed = false;  ///< The press selected an image: let go, it stays selected
    qreal m_columnDragX = 0.0;               ///< Where it goes, in the document
    QPointF m_textDragStartPos;         ///< Where that press was
    QTimer* m_autoScrollTimer = nullptr;  ///< Scrolls while selecting or dragging near the edges
    QPointF m_autoScrollPos;            ///< Last mouse position for automatic scrolling
    bool m_autoScrollForDrop = false;   ///< Scrolling for dragged text (else: for a mouse selection)
    bool m_draggingText = false;        ///< The selected text is being dragged (startTextDrag())
    QList<QAction*> m_contextMenuActions;  ///< The application's commands in the context menu
    QList<CardKindChoice> m_cardKinds;     ///< What Create Card offers in the context menu
    ContextMenuCardActions m_contextMenuCardActions;  ///< The commands of the cards in it

    /// @brief A mark beside a paragraph, held by a cursor at the start of the paragraph: it
    /// moves with the text
    struct AnchoredMark {
        QTextCursor anchor;
        ParagraphMark mark;
    };
    std::vector<AnchoredMark> m_paragraphMarks;  ///< setParagraphMarks()
    QMap<ParagraphMarkKind, QIcon> m_paragraphMarkIcons;  ///< What the marks of each kind show
    QHash<QString, QIcon> m_paragraphCardIcons;  ///< The signs of the cards
    ContextMenuEditActions m_contextMenuEditActions;  ///< The Edit menu's commands in it
    ContextMenuTableActions m_contextMenuTableActions;  ///< The Table menu's, in a cell
    ContextMenuImageActions m_contextMenuImageActions;  ///< The Image menu's, on an image
    QAction* m_nextIssueAction = nullptr;  ///< Its keys go on to the next issue from the menu
    bool m_annotationsAllowed = true;   ///< The text takes annotations (annotationsAllowed())

    /// @brief The note inserted last, while nothing else was done since: its text and Esc
    ///        join or undo its step (insertNote())
    struct InsertedNote {
        QString id;
        int undoSteps = 0;  ///< The document's undo steps right after the insertion
    };
    std::optional<InsertedNote> m_insertedNote;
    FootnoteContext m_footnoteContext;   ///< What the numbers depend on outside the text
    std::vector<Footnote> m_shownNotes;  ///< As notesChanged() last announced them
    bool m_notesCheckPending = false;    ///< The notes wait to be compared
    std::optional<NoteRange> m_noteSelection;  ///< selectNoteRange()
    /// What the texts of the notes have marked as they are drawn, by the notes' ids (matches
    /// of the search, misspelled words, grammar issues: updateNoteMarks())
    QHash<QString, std::vector<TextHighlight>> m_noteMarks;
    /// The misspelled words and grammar issues of the notes' texts, gathered again when they
    /// change (noteIssuesChanged())
    QHash<QString, std::vector<TextHighlight>> m_noteIssueMarks;
    bool m_noteIssueMarksStale = true;

    /// @brief Gather the marks of the notes' texts before the view is drawn
    void updateNoteMarks();

    /// @brief Gather the misspelled words and grammar issues of the notes' texts again
    ///        (m_noteIssueMarks), when they changed
    void updateNoteIssueMarks();

    /// @brief Whether the selection is the number of a note alone
    [[nodiscard]] bool isNoteNumberSelected(const QString& id) const;

    /// @brief Scroll a rectangle of the widget into view, the cursor's line kept in view when
    ///        both fit (a note's text, a range of it)
    void scrollToShow(const QRectF& rect);
    AnnotationCards m_annotationCards;  ///< The cards of the annotations under the paragraphs
    qreal m_cardWritingHeight = 0.0;    ///< The frame over a card: its height (editor pixels)
    QString m_pressedCard;              ///< The card the last press went to (a double click edits it)
    QTextCursor m_selectedCard;         ///< The fragment of the card gone to: its outline goes
                                        ///< when the cursor leaves it
    bool m_readOnly = false;            ///< The text can only be read (isReadOnly())
    SharedHistory* m_sharedHistory = nullptr;  ///< setSharedHistory()
    QString m_readOnlyReason;           ///< Why (setReadOnlyReason())

    // IME composition state (Phase 4.5/4.6/4.7)
    QString m_preeditString;                                ///< Current IME preedit/composition string
    CursorPosition m_preeditStart;                          ///< Start position of preedit text
    bool m_hasComposition = false;                          ///< Is composition in progress?

    // Undo/Redo: QTextDocument's native undo is the single source of truth
    // (text AND formatting) — see undo()/redo(). No separate QUndoStack.

    // A format given without a selection outside a word, for the text typed next at its
    // place: typing there and Enter keep it, moving the cursor, selecting, undo, redo and
    // another text drop it (see pendingFormat())
    QTextCharFormat m_pendingFormat;   ///< Only the properties given
    CursorPosition m_pendingFormatAt;  ///< The cursor's place when it was given

    // Autocorrect: the changes of the text as it is typed (typeText())
    AutoCorrectOptions m_autoCorrect;          ///< What is changed
    /// The formats of a new numbered and a new bulleted list (newListDefinition())
    std::array<ListDefinition, 2> m_newLists{ListDefinition::numbered(), ListDefinition::bulleted()};
    std::function<QString()> m_textLanguage;  ///< The language of the text (setTextLanguage())

    PasteMode m_pasteMode = PasteMode::Merge;  ///< How text from other programs is pasted

    /// @brief The place Go To went to last, with the cursor it left: while the cursor stays
    ///        there, Next and Previous go on from it, also past places at the same position
    struct LastPlace {
        PlaceKind kind = PlaceKind::Page;
        int index = -1;   ///< Of placePositions()
        int cursor = -1;  ///< The cursor and the anchor of the selection it left
        int anchor = -1;
    };
    LastPlace m_lastPlace;

    /// The levels of undo below the text as it is: one for each step undo() takes back
    int m_undoLevel = 0;
    /// The levels of undo that pasted or dropped text: undoing and redoing them is pasting too
    QSet<int> m_pasteLevels;
    /// The levels of undo that took text to another text (takeSelection()): undoing and
    /// redoing them is moving too
    QSet<int> m_movedLevels;
    /// The levels of undo made by the writer's own writing (isWriting()): undoing and
    /// redoing them is writing too
    QSet<int> m_writingLevels;
    /// The change being made now is the writer's own writing (isWriting(), HandWriting)
    bool m_handWriting = false;

    /// @brief The last level of undo pasted or dropped text: pastingFinished()
    void finishPasting();

    /// @brief Whether the letters typed last showed Caps Lock on: a small one typed with
    ///        Shift, or a capital without it (the program is not told the state of the key)
    bool m_capsLockOn = false;

    /// @brief A change of autocorrect an exception list can keep from, when it is undone
    ///        right after it (autoCorrectionUndone())
    struct LearnableChange {
        LearnedException list = LearnedException::None;
        QString exception;
        int undoSteps = 0;  ///< The undo steps right after the change
    };
    std::optional<LearnableChange> m_learnableChange;

    /// @brief What autocorrect changes, with the abbreviations of the text's language
    [[nodiscard]] AutoCorrectOptions autoCorrectForText() const;

    /// @brief Make the change autocorrect has for the character typed right before the
    ///        cursor, as an undo step of its own (see typeText())
    void autoCorrectTyped();

    /// @brief Make the change autocorrect has for the end of a paragraph, as an undo step of
    ///        its own, after Enter split it: in its last word, or the whole paragraph a scene
    ///        break or a line ("***", "---")
    /// @param paragraph The paragraph Enter ended, its text the text before the cursor
    /// @param atEnd Whether Enter was pressed at the end of the paragraph
    void autoCorrectEndedParagraph(int paragraph, bool atEnd);

    /// @brief Make a change of autocorrect in a block, as an undo step of its own: undone, it
    ///        brings back the typed text with the cursor at @p typed
    void applyAutoCorrection(const QTextBlock& block, const AutoCorrection& change,
                             const CursorPosition& typed);

    /// @brief Make the Internet address that ends at @p end of a block a link, as an undo
    ///        step of its own (autoLink()); text that is a link already stays as it is
    /// @return Whether it made one
    bool autoLinkTyped(const QTextBlock& block, int end);

    // View Mode and Appearance (Phase 5.1)
    ViewMode m_viewMode{ViewMode::Continuous};              ///< Current view mode
    EditorAppearance m_appearance;                          ///< Visual appearance configuration
    ParagraphStyleSet m_paragraphStyles;                    ///< The styles of the book
    std::shared_ptr<ImageStore> m_imageStore{std::make_shared<ImageStore>()};  ///< Of the images
    NewImageOptions m_newImageOptions;  ///< How a new image goes into the text
    CaptionContext m_captionContext;    ///< What the numbers depend on outside the text
    FieldContext m_fieldContext;        ///< What the fields show of the book and the text
    QTimer* m_fieldWordsTimer{nullptr};  ///< Counts the words for the fields when typing pauses
    CaptionRemovalConfirmation m_confirmCaptionRemoval;  ///< Asked before a caption goes
    bool m_captionRemovalAsked = false;  ///< The writer was asked already (Image Properties)
    std::vector<CaptionEntry> m_shownCaptions;  ///< As captionsChanged() last announced them
    bool m_captionsCheckPending = false;        ///< The captions wait to be compared
    core::WordCountRules m_wordCountRules;                  ///< What the counts take for a word

    // Phase 13.5: Pagination moved to EditorRenderPipeline - see editor_render_pipeline.h

    // Distraction-Free writing (a toggle on top of the view mode)
    bool m_distractionFree{false};                          ///< Distraction-Free is on
    qreal m_uiOpacity{0.0};                                 ///< Opacity for UI overlay elements
    QTimer* m_uiFadeTimer{nullptr};                         ///< Timer for UI fade effect

    // Spelling
    SpellCheckService* m_spellCheckService{nullptr};  ///< The dictionary (not owned)
    const core::BookDictionary* m_bookDictionary{nullptr};  ///< Of the book (not owned)
    bool m_bookDictionaryEditable{false};  ///< Its menu items change it (setBookDictionary())
    bool m_bookRulesMarked{true};  ///< The places breaking its rules are marked
    QTimer* m_spellTimer{nullptr};                    ///< Runs the next turn of the check
    int m_spellNext{0};             ///< The paragraph the next turn goes on from (not in view)
    int m_spellTyping{-1};          ///< Where the cursor stands after typing (-1: not typing)
    bool m_spellTypingEdit{false};  ///< The writer is typing (a character, Backspace, Delete)

    /// @brief Run a turn of the spelling check after @p delayMs, unless one is due sooner
    void scheduleSpellCheck(int delayMs);

    /// @brief A turn of the spelling check: the paragraphs due, those in view first, for a
    ///        few milliseconds; another turn follows while any is due
    void runSpellCheck();

    /// @brief Check a paragraph's spelling, and the texts of its notes
    /// @return Whether its waves changed
    bool checkSpelling(const QTextBlock& block);

    /// @brief Check a paragraph's spelling (checkSpelling()) if it is due for it; the view is
    ///        painted again when the waves of a paragraph in view change
    /// @param inView The first and last paragraph in view
    /// @return Whether it was due
    bool checkSpellingIfDue(const QTextBlock& block, std::pair<size_t, size_t> inView);

    /// @brief Keep the spelling results of the words an edit left as they were, moved with
    ///        the text; the paragraphs it changed are due to be checked
    void adjustSpellingToEdit(int from, int charsRemoved, int charsAdded);

    /// @brief The dictionary changed or went: check every paragraph again, or drop the waves
    void onSpellingWordsChanged();

    /// @brief The dictionary was destroyed
    void onSpellCheckServiceDestroyed();

    /// @brief The cursor moved: when it left the place it was typing at, the word typed
    ///        there is checked
    void onSpellingCursorMoved();

    /// @brief Note where typing left the cursor (after an edit while m_spellTypingEdit)
    void noteSpellingTyping();

    /// @brief The writer stopped typing: the word typed is checked
    void endSpellingTyping();

    /// @brief The word typed last counts and the paragraph of the cursor is checked now when
    ///        it is due: the menu asked for from the keyboard knows a misspelled word at the
    ///        cursor before its wave shows
    void checkSpellingAtCursor();

    /// @brief Drop every spelling result
    void clearSpelling();

    /// @brief Show the context menu of a place of the text
    /// @param pos The place: what is offered is for the misspelled word there
    /// @param globalPos Where the menu opens, on the screen
    /// @param fromMouse A right click: outside the selection it puts the cursor at @p pos
    /// @param kind Only a misspelled word or only a grammar issue there (none: either, the
    ///        word first)
    /// @brief Hold marks beside the paragraphs at the paragraphs of their numbers, with those
    /// held already
    void anchorParagraphMarks(const QList<ParagraphMark>& marks);

    /// @brief Give the render pipeline the marks at the paragraphs they are at now
    /// @param always Also when they are where they were (a new icon)
    void syncParagraphMarks(bool always = false);

    /// @brief Give the render pipeline the marks of the fragments linked to the points, after
    ///        the text and m_pointLook
    void syncTemplatePointMarks();

    /// @brief Link the characters from @p from to @p to to the point @p id, or take the link
    ///        away, as one undo step that brings back the cursor and the selection
    bool changeTemplatePointLink(int from, int to, const QString& id, bool linked);

    /// @brief The material or the card a paperclip or a sign of cards beside a paragraph names
    /// is chosen: at once when it names one, else in a menu at @p globalPos; the scissors open
    /// their menu there
    void openParagraphMark(const ParagraphMark& mark, const QPoint& globalPos);

    /// @brief Add an item to @p menu for each material or card @p mark names; for the
    /// scissors, Show Clipping and Restore Here (in a submenu of each clipping when they are
    /// several)
    void addParagraphMarkItems(QMenu& menu, const ParagraphMark& mark);

    /// @brief The icon @p mark shows: the paperclip, the sign of its cards or the scissors
    [[nodiscard]] QIcon paragraphMarkIcon(const ParagraphMark& mark) const;

    /// @brief Add Show Clipping and Restore Here of clipping @p id to @p menu
    void addClippingItems(QMenu& menu, const QString& id);

    /// @brief Add to the context menu @p menu of paragraph @p paragraph a submenu of what the
    /// marks beside it name: Linked Materials, Linked Cards, Clippings From Here
    void addParagraphMarkMenus(QMenu& menu, int paragraph);

    /// @brief The tooltip of mark @p mark: what it names
    [[nodiscard]] static QString paragraphMarkToolTip(const ParagraphMark& mark);

    /// @param inNote A place of a note's text (its number at @p pos): the misspelled word or
    ///        the grammar issue there
    void showContextMenu(const CursorPosition& pos, const QPoint& globalPos, bool fromMouse,
                         std::optional<TextIssueKind> kind = std::nullopt,
                         const std::optional<NoteRange>& inNote = std::nullopt);

    /// @brief Show the context menu of an annotation's card, an image or a note at a point of
    ///        the view (contextMenuEvent())
    /// @return false when none is there
    bool showObjectMenuAt(const QPoint& pos, const QPoint& globalPos);

    /// @brief Add to the context menu what to put in place of an issue at @p pos: the forms of
    ///        a rule of the book broken, the words for a misspelled one (the spelling first,
    ///        where both are), the fixes of a grammar issue
    /// @param kind The kind of the issue the menu is for (none: any)
    /// @param inNote A place of a note's text: the issue there, put in the note
    /// @return The misspelled word there (empty: none)
    QString addIssueItems(QMenu& menu, const CursorPosition& pos,
                          std::optional<TextIssueKind> kind,
                          const std::optional<NoteRange>& inNote);

    /// @brief What puts a text chosen on the context menu in place of the text from @p start to
    ///        @p end of paragraph @p paragraph, or of the text of the note of @p inNote
    [[nodiscard]] std::function<void(const QString&)> menuReplacer(
        int paragraph, const std::optional<NoteRange>& inNote, int start, int end);

    /// @brief Add to the context menu the items of the note, the field and the image at the
    ///        cursor
    void addObjectItems(QMenu& menu);

    /// @brief Add to the context menu the items of the link at the cursor: edit it, open it,
    ///        copy its address or take it off the text, as in Word
    void addLinkItems(QMenu& menu);

    /// @brief Add to the context menu the items of the list item at the cursor: its numbering
    ///        and its level, as in Word
    void addListItemItems(QMenu& menu);

    /// @brief Add to the context menu the items of the cell of a table at the cursor
    void addTableItems(QMenu& menu);

    /// @brief Add to the context menu the editing items: cut, copy, paste and the others
    void addEditItems(QMenu& menu);

    /// @brief The misspelled word at a place of a note's text (also right after it)
    /// @param kind Gets what the wave marks: a misspelling or a rule of the book broken; may
    ///        be nullptr
    /// @return The word and its range in the note's text, or an empty word
    [[nodiscard]] std::tuple<QString, int, int> getMisspelledNoteWordAt(
        const NoteRange& place, HighlightKind* kind = nullptr) const;

    /// @brief The grammar issue at a place of a note's text (also right after it), its start
    ///        in the note's text (std::nullopt: none)
    [[nodiscard]] std::optional<GrammarError> getNoteGrammarErrorAt(const NoteRange& place) const;

    /// @brief Find misspelled word at given position
    /// @param paraIndex Paragraph index
    /// @param offset Character offset within paragraph (also right after the word)
    /// @param kind Gets what the wave marks: a misspelling or a rule of the book broken; may
    ///        be nullptr
    /// @return The misspelled word and its range, or empty if no error at position
    [[nodiscard]] std::tuple<QString, int, int> getMisspelledWordAt(
        int paraIndex, int offset, HighlightKind* kind = nullptr) const;

    /// @brief Put on the context menu what is offered for a misspelled word: the submenu
    ///        Suggestions with the words to put in its place (Loading... until they are
    ///        found, SUGGESTIONS_PENDING_PROPERTY),
    ///        Ignore All, Add to Book Dictionary (with the book's dictionary), Add to Your Words
    ///        (All Books), Add Name... (with the book's dictionary), then Create Card
    ///        (addCreateCardMenu()), which addCardMenus() goes on after
    /// @param replace Puts a word chosen in its place
    void addSpellingActions(QMenu& menu, const QString& word,
                            const std::function<void(const QString&)>& replace);

    /// @brief Put Create Card on the context menu, with the kinds of setCardKinds(), for
    ///        @p text as the name of a new card; nothing without kinds, for a text open
    ///        read-only, or for a text too long for a name
    /// @return Whether it is on the menu
    bool addCreateCardMenu(QMenu& menu, const QString& text);

    /// @brief Add the submenu Suggestions of a misspelled word, with the words to put in its
    ///        place (addSpellingActions())
    void addSuggestionsMenu(QMenu& menu, const QString& word,
                            const std::function<void(const QString&)>& replace);

    /// @brief Add the items that make a word right from now on: in every document (Ignore
    ///        All, Add to Your Words) or in the book (Add to Book Dictionary, Add Name...)
    void addDictionaryActions(QMenu& menu, const QString& word);

    /// @brief The cards on the context menu: Create Card for the selection in one paragraph,
    ///        as a name, unless the menu is of misspelled word @p word (addSpellingActions()
    ///        has it), then the commands of the cards (setContextMenuCardActions()), and a line
    ///        after them
    void addCardMenus(QMenu& menu, const QString& word);

    /// @brief Put on the context menu what is offered for a place breaking a spelling rule of
    ///        the book: the rule's form, the rule and its note, Ignore All, Edit Rule...,
    ///        Remove Rule
    /// @param deviation The place, as the rule finds it
    /// @param replace Puts a text chosen in its place
    void addBookRuleActions(QMenu& menu, const core::RuleDeviation& deviation,
                            const std::function<void(const QString&)>& replace);

    /// @brief The place of @p text breaking a spelling rule of the book, as its wave marks it
    ///        (the whole text); std::nullopt: none, or no book's dictionary
    std::optional<core::RuleDeviation> bookRuleDeviation(const QString& text) const;

    /// @brief Give a place breaking a spelling rule of the book (TextIssueKind::BookRule) what
    ///        the panel shows: "Write ..." as its message, the rule's id and note, and the
    ///        rule's form as its suggestion; a misspelled word stays as it is
    void describeSpellingIssue(TextIssue& issue) const;

    /// @brief Add the issues of a paragraph's own text the waves show (textIssues())
    void addOwnIssues(const QTextBlock& block, const ParagraphData& paragraphData,
                      std::vector<TextIssue>& issues) const;

    /// @brief Add the issues of the texts of a paragraph's notes, their paragraphs one after
    ///        another (textIssues())
    void addNoteIssues(const QTextBlock& block, const ParagraphData& paragraphData,
                       std::vector<TextIssue>& issues) const;

    /// @brief Replace word in document
    /// @param paraIndex Paragraph index
    /// @param startOffset Start position of word
    /// @param endOffset End position of word
    /// @param replacement Replacement text
    void replaceWord(int paraIndex, int startOffset, int endOffset, const QString& replacement);

    // Grammar
    GrammarCheckService* m_grammarCheckService{nullptr};  ///< The checking (not owned)
    QTimer* m_grammarTimer{nullptr};                      ///< Sends the paragraphs due
    QElapsedTimer m_grammarEditClock;  ///< Since the last typing (not running after another edit)

    /// @brief A paragraph sent to be checked
    struct GrammarRequest {
        QTextCursor place;  ///< At the paragraph, moved with the edits
        QString text;       ///< Its text as sent
        QString noteId;     ///< A paragraph of a note's text: the note's (empty: its own text)
        int noteLine{0};    ///< That paragraph, a line of the note's noteText()
    };
    std::map<quint64, GrammarRequest> m_grammarRequests;  ///< The requests not answered yet
    bool m_wholeTextGrammar{false};  ///< The whole text is checked (setWholeTextGrammar())

    // Issues
    QTimer* m_issuesTimer{nullptr};  ///< Tells issuesChanged() once for changes made together

    /// @brief The issues or what is checked changed: issuesChanged() is emitted soon, once
    void noteIssuesChanged();

    /// @brief Whether the text at an issue's place is still the issue's
    [[nodiscard]] bool isIssueAt(const TextIssue& issue) const;

    /// @brief Select a range, with the cursor at its end, and scroll to it
    void selectRange(const CursorPosition& start, const CursorPosition& end);

    /// @brief A search of goToNextIssue() going round the text
    struct IssueSearchState {
        bool active{false};          ///< It waits for the grammar of a paragraph
        CursorPosition from;         ///< Where it started: the cursor or the selection's start
        bool afterSelection{false};  ///< It started with a selection
        int visited{0};              ///< How many paragraphs it went through
        int paragraph{0};            ///< The paragraph it is at
        CursorPosition cursor;       ///< The cursor when it started: moved, the search ends
        SelectionRange selection;    ///< The selection when it started
        std::optional<NoteRange> fromNote;  ///< The range of a note's text selected with its
                                            ///< number when it started (an issue gone to)
    };
    IssueSearchState m_issueSearch;

    /// @brief Go on round the text from where the search is
    IssueSearch continueIssueSearch();

    /// @brief Check the spelling of a paragraph the search goes through, when it is not
    ///        checked yet (checkSpelling())
    /// @return Whether its waves changed
    bool checkUncheckedSpelling(const QTextBlock& block);

    /// @brief Whether the search waits for the grammar of a paragraph: one whose grammar is
    ///        not known is sent with a few after it, and the search waits for its answer
    ///        while the server is asked
    bool waitsForGrammar(const QTextBlock& block);

    /// @brief Select the first issue of a paragraph the search wants
    /// @return Whether the paragraph has one
    bool selectFirstIssueIn(const QTextBlock& block, bool spelling);

    /// @brief The grammar of the paragraph the search waits for came (or will not): go on
    void resumeIssueSearch();

    /// @brief End the search that waited, telling how
    void endIssueSearch(IssueSearch result);

    /// @brief Send a paragraph to the grammar check unless it is checked, being checked or
    ///        empty; then the paragraphs of the texts of its notes, each on its own, the same
    /// @return false when no more paragraphs can be sent now
    bool sendGrammarCheck(int paragraph);

    /// @brief Send the paragraphs @p from to @p to (sendGrammarCheck()), going by @p step: 1
    ///        forward, -1 backward; none when @p to lies behind @p from
    /// @return false when no more paragraphs can be sent now
    bool sendGrammarChecks(int from, int to, int step);

    /// @brief Send the paragraphs of the texts of a paragraph's notes to the grammar check,
    ///        each on its own, but those checked or being checked
    /// @return false when no more paragraphs can be sent now
    bool sendNoteGrammarChecks(const QTextBlock& block);

    /// @brief Whether a paragraph, or a paragraph @p line of the text of its note @p noteId,
    ///        waits for the answer of the grammar check
    [[nodiscard]] bool isGrammarBeingChecked(const QTextBlock& block, const QString& noteId,
                                             int line) const;

    /// @brief Whether the grammar of a paragraph is known (checked, or nothing to check), the
    ///        texts of its notes' too
    [[nodiscard]] bool isGrammarKnown(const QTextBlock& block) const;

    /// @brief Send the paragraphs due after @p delayMs, unless they go sooner
    void scheduleGrammarCheck(int delayMs);

    /// @brief Send the paragraphs due around the view, those in view first (and then the
    ///        rest of the text: setWholeTextGrammar()), while fewer than a few wait for their
    ///        answers (not while the writer is typing)
    void runGrammarCheck();

    /// @brief Keep the issues of a paragraph checked, if it still has the text sent
    void onGrammarChecked(quint64 request, const QList<GrammarError>& errors);

    /// @brief A paragraph sent was not checked: it is sent again when the server is back
    void onGrammarNotChecked(quint64 request);

    /// @brief Another server or language, or the checking turned on or off: the waves go
    ///        and the paragraphs are checked anew
    void onGrammarCheckingChanged();

    /// @brief The issues of a rule are not reported any more: their waves go
    void onGrammarRuleIgnored(const QString& ruleId);

    /// @brief The checking of the grammar was destroyed
    void onGrammarCheckServiceDestroyed();

    /// @brief The view moved: the paragraphs that came into it are sent
    void onGrammarViewChanged();

    /// @brief Keep the grammar waves an edit left untouched, moved with the text; the
    ///        paragraphs it changed are due a moment after the writer stops typing
    void adjustGrammarToEdit(int from, int charsRemoved, int charsAdded);

    /// @brief Cancel the requests of the paragraphs @p firstParagraph to @p lastParagraph: the
    ///        answers would not apply to them
    void cancelGrammarRequests(int firstParagraph, int lastParagraph);

    /// @brief Drop the requests not answered yet
    void dropGrammarRequests();

    /// @brief Drop every grammar result
    void clearGrammar();

    /// @brief The grammar issue at a place of a paragraph
    /// @param paraIndex Paragraph index
    /// @param offset Character offset within paragraph (also right after the issue)
    /// @return The issue, or nullopt when there is none
    [[nodiscard]] std::optional<GrammarError> getGrammarErrorAt(int paraIndex, int offset) const;

    /// @brief Put on the context menu what is offered for a grammar issue: what is
    ///        wrong, what to put in its place, Ignore This Rule
    /// @param replace Puts a suggestion chosen in the issue's place
    void addGrammarActions(QMenu& menu, const GrammarError& error,
                           const std::function<void(const QString&)>& replace);

    // =========================================================================
    // Document, viewport and rendering
    // =========================================================================

    /// @brief The document: text, formatting and undo history
    /// @note Created by fromKml(), or empty by the first edit (see ensureDocument())
    std::unique_ptr<QTextDocument> m_textBuffer;

    /// @brief QTextCursor for direct cursor operations (Phase 11.6)
    QTextCursor m_textCursor;

    /// @brief Cursor and selection an undo step brings back (restoreStepCursor())
    struct StepCursor {
        CursorPosition cursor;
        SelectionRange selection;
    };

    /// @brief Set by the undo items of a step being undone or redone (see
    /// setParagraphAlignment(), beginAnnotationStep() and setupFindReplace())
    std::optional<StepCursor> m_stepCursor;

    /// @brief How the fragments linked to the points of a text for publishers show
    TemplatePointLook m_pointLook;

    /// @brief Create the document with the given content and connect it to the view
    ///
    /// Builds a new QTextDocument (with the editor's layout) with undo disabled, so
    /// the content is not an undo step, and connects the render pipeline, the viewport
    /// and the search engine to it.
    /// @param content Paragraphs read from KML
    void createDocument(const KmlDocumentModel& content);

    /// @brief Create an empty document if there is none yet (before the first edit)
    void ensureDocument();

    // The saved content isModified() compares with
    mutable QString m_savedSource;  ///< The KML it was loaded from, until savedKml() reads it
    mutable std::optional<QString> m_savedKml;  ///< As toKml() writes it (see savedKml())
    int m_savedLength = 1;                      ///< Its QTextDocument::characterCount()
    bool m_modified = false;                    ///< What modifiedChanged() said last
    QTimer* m_modifiedCheck{nullptr};           ///< Compares the content when editing pauses

    /// @brief The document just created holds the saved content, loaded from @p kml
    ///
    /// The saved content as toKml() writes it is made from @p kml only when it is needed (see
    /// savedKml()), so loading takes no longer.
    void startFromSaved(const QString& kml);

    /// @brief After an edit: whether the content differs from the saved one now
    ///
    /// A content of another length differs, and one with no edit left since it was saved (or
    /// every one undone) does not; one as long as the saved one is compared in full when the
    /// editing pauses, so typing does not wait for it.
    void checkModified();

    /// @brief Whether the content differs from the saved one, compared in full when needed
    [[nodiscard]] bool differsFromSaved() const;

    /// @brief The saved content as toKml() writes it
    [[nodiscard]] const QString& savedKml() const;

    /// @brief Set what modifiedChanged() says, saying it when it changes
    void setModifiedState(bool modified);

    /// @brief Viewport manager for scroll and visibility coordination (Task 8.4)
    std::unique_ptr<ViewportManager> m_viewportManager;

    /// @brief Render pipeline: draws the view in every view mode
    std::unique_ptr<EditorRenderPipeline> m_renderPipeline;

    /// @brief The repeated words marked in the text (setRepetitionMarks())
    std::vector<RepetitionMark> m_repetitionMarks;

    /// @brief Calculate absolute character position from cursor position
    /// @param pos Cursor position (paragraph + offset)
    /// @return Absolute character offset in the document (0-based)
    [[nodiscard]] int calculateAbsolutePosition(const CursorPosition& pos) const;

    /// @brief Calculate cursor position from absolute character position
    /// @param absolutePos Absolute character offset in the document (0-based)
    /// @return Cursor position (paragraph + offset)
    [[nodiscard]] CursorPosition calculateCursorPosition(int absolutePos) const;

    // =========================================================================
    // Find/Replace (Phase 9.4-9.6)
    // =========================================================================

    /// @brief Search engine for find/replace operations
    std::unique_ptr<SearchEngine> m_searchEngine;

    /// @brief Find/replace bar widget
    FindReplaceBar* m_findReplaceBar = nullptr;

    /// @brief Setup find/replace components
    void setupFindReplace();

    /// @brief Tell the search engine where the cursor and the selection are
    void syncSearchOrigin();

    /// @brief Make the selected text the search text, if it lies in one paragraph
    void takeSearchTextFromSelection();

    /// @brief Put the find/replace bar at the top of the view, beside the scroll bar, as high
    /// as its rows are at that width (in a narrow view its buttons take more rows); the
    /// pages start below it
    void placeFindReplaceBar();

    /// @brief The height the find/replace bar takes at the top of the view (0 while it is
    /// closed)
    [[nodiscard]] int findReplaceBarHeight() const;

    /// @brief Start the pages below a bar over the top of the view (the find/replace bar; 0:
    /// none), so that no line is hidden under it
    void setTopBarHeight(int height);
    /// @brief Show the find bar at the top of the text, in the find or the replace mode
    void openFindBar(bool replace);

    /// @brief The search for Find Next and Find Previous: the bar's, shown again if closed
    /// @return False without a text to search for: the bar opens to type one
    bool resumeSearch();

    /// @brief Navigate cursor to a search match
    /// @param match The search match to navigate to
    void onNavigateToMatch(const SearchMatch& match);

    /// @brief Report an edit made by the find/replace bar
    ///
    /// Replacements edit the document directly, outside the editor's own editing
    /// operations: keep the cursor inside the changed text and emit contentChanged().
    void onTextReplaced();

    /// @brief After replacements made in the document directly: the cursor at @p end, where
    ///        the replaced text ends, and contentChanged()
    void finishReplacement(int end);

    /// @brief Record with each replacement step of @p engine the cursors its undo and redo
    ///        bring back (the cursor before it, the end of the replaced text)
    void recordReplacementCursors(SearchEngine& engine);

    /// @brief The place of @p end, where the text put in by a replacement ends (after
    /// Replace All, the last replacement in the text), or the cursor for -1 (nothing replaced)
    [[nodiscard]] CursorPosition replacedTextEnd(int end) const;
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_BOOK_EDITOR_H
