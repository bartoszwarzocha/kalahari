// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_panel.h
/// @brief Editor panel with BookEditor integration (OpenSpec #00042 Phase 7.1)
///
/// This file defines the EditorPanel class - a rich text editor panel
/// using the custom BookEditor widget for KML document editing.

#ifndef KALAHARI_GUI_PANELS_EDITOR_PANEL_H
#define KALAHARI_GUI_PANELS_EDITOR_PANEL_H

#include <kalahari/editor/text_captions.h>

#include <QString>
#include <QWidget>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core
namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari::core {
struct KindWords;
} // namespace kalahari::core

namespace kalahari::editor {
struct AutoCorrectOptions;
class BookEditor;
struct EditorColors;
class ParagraphStyleSet;
class QuickInsertController;
class StatisticsCollector;
enum class LearnedException;
} // namespace kalahari::editor

namespace kalahari::gui {

/// @brief Editor panel with BookEditor integration
///
/// Wraps the BookEditor widget for KML document editing with:
/// - Document loading/saving via KML format
/// - Settings integration (font, colors, etc.)
/// - Signal forwarding for content changes
class EditorPanel : public QWidget {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param parent Parent widget
    explicit EditorPanel(core::ProjectManager& book, CommandRegistry& commands,
                         QWidget* parent = nullptr);

    /// @brief Destructor
    ~EditorPanel() override;

    EditorPanel(const EditorPanel&) = delete;
    EditorPanel& operator=(const EditorPanel&) = delete;
    EditorPanel(EditorPanel&&) = delete;
    EditorPanel& operator=(EditorPanel&&) = delete;

    /// @brief Set editor text (plain text mode)
    /// @param text Text to display in editor
    ///
    /// Converts plain text to KML paragraphs.
    /// Used by Document load operations.
    void setText(const QString& text);

    /// @brief Get editor text (plain text mode)
    /// @return Current editor content as plain text
    ///
    /// Extracts plain text from KML document.
    [[nodiscard]] QString getText() const;

    /// @brief Set the folder the images of the text name their files in: the book's main
    ///        folder, or the folder of a file outside a book; empty: none (an image cannot be
    ///        inserted). Before setContent().
    void setImagesFolder(const QString& folder);

    /// @brief The text is saved in another folder (Save As): its images name their files
    ///        there, copied into its folder of images (BookEditor::moveImagesFolder())
    void moveImagesFolder(const QString& folder);

    /// @brief Set editor content (KML)
    /// @param content KML content to display
    /// @return False when the KML is damaged, so only the text before the damaged place is shown
    bool setContent(const QString& content);

    /// @brief Tell the user that the KML of an element of the book or of a file is damaged: only
    /// its text before the damaged place is shown, and saving it keeps only that text
    /// @param parent Parent of the message
    /// @param name Name of the element or of the file, as the user knows it
    /// @param kind The kind of the element in the program's language ("The story ... is
    ///        damaged"); nullptr: a file outside the book
    static void warnDamagedChapter(QWidget* parent, const QString& name,
                                   const core::KindWords* kind = nullptr);

    /// @brief Get editor content (HTML mode)
    /// @return Current editor content as HTML
    ///
    /// Converts KML to HTML for export.
    [[nodiscard]] QString getContent() const;

    /// @brief Whether the text differs from the text loaded or last saved (see
    ///        editor::BookEditor::isModified())
    [[nodiscard]] bool isModified() const;

    /// @brief Mark the text now as the saved text (after saving it)
    void setUnmodified();

    /// @brief The language of the text, as its spelling is checked: of a chapter of the book
    ///        SpellingCoordinator::wantedLanguage() (the book's, unless the settings name
    ///        another), of a file outside the book defaultLanguage() (the program's, unless
    ///        the settings name another)
    [[nodiscard]] QString textLanguage() const;

    /// @brief The paragraph styles of the text: of a chapter of the book those of the book's
    ///        type (of the package "Base" in a book without a type) with the book's own and
    ///        changed styles (ProjectManager::paragraphStyles()), of a file outside the book
    ///        those of "Base"; the names in the program's language
    [[nodiscard]] editor::ParagraphStyleSet paragraphStyles() const;

    /// @brief Give the editor the formats of its new lists: those of the default sets of
    ///        Settings > Editor > Lists, among them the book's own sets in a text of the book
    void applyNewLists();

    /// @brief Whether the text is a chapter of the book (NavigatorCoordinator tags it with
    ///        its element), not a file outside it
    [[nodiscard]] bool isBookText() const;

    /// @brief Get the underlying BookEditor widget
    /// @return Pointer to BookEditor widget
    ///
    /// Use for direct access to BookEditor features (view modes, cursor, etc.)
    editor::BookEditor* getBookEditor() { return m_bookEditor; }

    /// @brief Get the underlying BookEditor widget (const)
    /// @return Const pointer to BookEditor widget
    [[nodiscard]] const editor::BookEditor* getBookEditor() const { return m_bookEditor; }

    /// @brief Quick insert in the text: the list that @ and # typed at the start of a word open,
    ///        and Insert > Quick Insert...
    [[nodiscard]] editor::QuickInsertController* quickInsert() const { return m_quickInsert; }

    // =========================================================================
    // Statistics Integration (OpenSpec #00042 Task 7.7)
    // =========================================================================

    /// @brief Set the statistics collector for this editor
    /// @param collector Pointer to shared StatisticsCollector (nullptr to disconnect)
    ///
    /// When set, the collector tracks this editor while its tab is the one in front: it
    /// takes the editor now if the panel is shown, and again whenever it is shown. The
    /// collector is typically owned by DocumentCoordinator and shared across all editor
    /// panels in a project.
    void setStatisticsCollector(editor::StatisticsCollector* collector);

    /// @brief Get the current statistics collector
    /// @return Pointer to StatisticsCollector, or nullptr if not set
    [[nodiscard]] editor::StatisticsCollector* statisticsCollector() const {
        return m_statisticsCollector;
    }

    /// @brief Make the editor look and work as a plain text field of the program, or as the
    ///        editor of the chapters again
    ///
    /// The description of a card: the paper fills the view, without the desk, the sheet and
    /// the page's margins, in the colors of the theme's text fields and a little larger font
    /// of the program; one view (Continuous) at 100%, without typewriter scrolling, Focus,
    /// the numbers on the margin, the text frame border and the annotations' cards. The
    /// spelling, the formats and the annotations' marks stay.
    void setFieldLook(bool on);

    /// @brief Whether the editor looks as a plain text field (setFieldLook())
    [[nodiscard]] bool hasFieldLook() const { return m_fieldLook; }

    /// @brief Give the editor the editor settings ("editor." keys, with the defaults of the
    ///        settings schema)
    ///
    /// The one place that reads them. Runs when the panel is created and, once the event
    /// loop runs, after any change of an editor setting.
    void applySettings();

    /// @brief The colors of the editor on both papers: the theme's (the editor's own where the
    ///        theme has none), the annotations' marks and the waves as "Optimize colors in
    ///        themes" shows them; also those of the printed pages (PDF, printing)
    static editor::EditorColors themeColors();

    /// @brief Format > Bullets and Numbering...: the window of the formats of the list at the
    ///        cursor (of a new numbered list outside a list); OK gives them to the lists of
    ///        the selected paragraphs
    void showBulletsAndNumbering();

    /// @brief Set Numbering Value... of a list item: the window that asks for its number
    void showNumberingValue();

    /// @brief Format > Font...: the window of the formatting of the selected text, or of the
    ///        text typed next; OK gives the text what the writer changed
    void showFontDialog();

    /// @brief Format > Paragraph...: the window of the formatting of the paragraph at the
    ///        cursor; OK gives the selected paragraphs what the writer changed
    void showParagraphDialog();

    /// @brief Insert > Link... (Ctrl+K), also Edit Hyperlink of a link's context menu: the
    ///        window of the link at the cursor (BookEditor::linkTarget()); OK makes the link,
    ///        Remove Link takes it off the text
    void showHyperlinkDialog();

    /// @brief Insert > Table...: the window of the new table's columns and rows; Insert puts
    ///        the table at the cursor (BookEditor::insertTable())
    void showInsertTableDialog();

    /// @brief The caption of a new image, asked as it goes in (CaptionCoordinator::
    ///        askNewImageCaption()): not shown for none; std::nullopt: it does not go in
    using NewImageCaption =
        std::function<std::optional<editor::ImageCaption>(editor::BookEditor&)>;

    /// @brief Insert > Image...: the system window choosing a picture; Open copies it into
    ///        the folder of images and inserts it at the cursor (BookEditor::insertImageFile())
    ///        with the caption @p askCaption gives (none given: that of the settings)
    void showInsertImageDialog(const NewImageCaption& askCaption = {});

    /// @brief Change Image... of an image's context menu: another picture for the image at a
    ///        position of the text (BookEditor::changeImageFile())
    void showChangeImageDialog(int position);

    /// @brief Save as Image... of an image's context menu: a copy of the image's file where
    ///        the writer chooses
    void showSaveImageDialog(int position);

    /// @brief Image > Image Properties... (Alt+Enter, a double click on an image, its
    ///        context menu): the look of the image at a position; OK gives it to the image
    ///        as one step of Undo (BookEditor::setImagePropertiesData())
    /// @param position The image's character
    /// @param page The page shown first (dialogs::ImagePropertiesDialog::Page)
    void showImagePropertiesDialog(int position, int page = 0);

    /// @brief Table > Split Cells...: the columns and rows the cell with the cursor (or the
    ///        selected cells, merged first) is split into (BookEditor::splitTableCells())
    void showSplitCellsDialog();

    /// @brief Table > Sort...: the keys the rows of the table, or the paragraphs, are
    ///        sorted by (BookEditor::sortSelection())
    void showSortDialog();

    /// @brief Table > Convert > Text to Table...: the selected paragraphs made a table
    ///        (BookEditor::convertTextToTable())
    void showTextToTableDialog();

    /// @brief Table > Convert > Table to Text...: the table with the cursor made paragraphs
    ///        (BookEditor::convertTableToText())
    void showTableToTextDialog();

    /// @brief Table > Table Properties...: the look of the table with the cursor, its rows,
    ///        columns and cells (BookEditor::setTablePropertiesData())
    void showTablePropertiesDialog();

    /// @brief Open a link's address in the system's program (a Ctrl+click, Open Hyperlink):
    ///        a page, a file server or a new e-mail; another address is refused with a
    ///        message in the status bar (editor::isOpenableLinkAddress())
    void openLink(const QString& address);

    /// @brief Set the first page of the text in the book: the number it shows and whether it
    ///        is a left page, which the margins of its pages follow (gui::BookPageNumbers)
    /// @param number 1, or its page in the whole book
    /// @param left It is a left page (with mirror margins)
    void setFirstPage(int number, bool left);

    /// @brief The page of the cursor for the status bar: "Page 3 of 12", with the pages
    ///        numbered through the book "Page 37 (3 of 12)"; empty without pages (not the Page
    ///        Layout view)
    [[nodiscard]] QString pageStatus() const;

signals:
    /// @brief Emitted when editor content changes
    ///
    /// Forwarded from BookEditor content changes.
    void contentChanged();

    /// @brief Emitted when the text starts or stops differing from the saved text
    ///
    /// Forwarded from editor::BookEditor::modifiedChanged().
    void modifiedChanged(bool modified);

protected:
    /// @brief Keeps the pages at their size on paper when the panel is shown or moves to
    ///        another screen; shown, it gives its editor to the statistics collector
    bool event(QEvent* event) override;

private slots:
    /// @brief Apply the settings changed since scheduleSettings() (which queues this call)
    void applyScheduledSettings();

private:
    /// @brief What autocorrect changes, as the settings have it (Settings > Editor >
    ///        Auto-correct), with the replacement table and the exceptions
    [[nodiscard]] static editor::AutoCorrectOptions autoCorrectSettings();

    /// @brief Add to an exception list of autocorrect the word whose change the writer
    ///        undid right after it (editor.autoCorrect.learnExceptions), and say so in the
    ///        status bar
    void learnAutoCorrectException(editor::LearnedException list, const QString& exception);

    /// @brief A message of autocorrect in the status bar of the main window
    void showStatusMessage(const QString& message);

    /// @brief Set the editor's paper scale from the screen the panel is on
    ///
    /// Runs when the panel is shown or moves to another screen, and when a screen's display
    /// scaling or resolution changes.
    void applyPaperScale();

    /// @brief Give the editor to the statistics collector, if the panel is shown
    void trackStatistics();

    /// @brief Run applySettings() once the event loop runs, once for all the settings
    ///        changed until then
    /// @note Safe to call from any thread
    void scheduleSettings();

    editor::BookEditor* m_bookEditor = nullptr;             ///< The BookEditor widget
    editor::QuickInsertController* m_quickInsert{nullptr};  ///< Quick insert in the text
    int m_settingsListener{0};                              ///< SettingsManager::subscribe() id
    std::atomic<bool> m_settingsPending{false};             ///< scheduleSettings() waits for the
                                                            ///< event loop
    bool m_fieldLook{false};                                ///< A plain text field (setFieldLook())

    /// @brief Statistics collector for tracking writing stats (OpenSpec #00042 Task 7.7)
    editor::StatisticsCollector* m_statisticsCollector{nullptr};
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_EDITOR_PANEL_H
