// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_text_tools.cpp
/// @brief The tools of the book's texts in the book window: annotations, versions, styles,
///        captions, notes, chapter breaks, clippings, cards and fields in the text, Go To and
///        the aids to typing

#include "kalahari/gui/main_window.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/auto_correct_coordinator.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/cards_in_text_coordinator.h"
#include "kalahari/gui/chapter_break_coordinator.h"
#include "kalahari/gui/clippings_coordinator.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/field_coordinator.h"
#include "kalahari/gui/figures_panel_coordinator.h"
#include "kalahari/gui/footnote_coordinator.h"
#include "kalahari/gui/footnotes_panel_coordinator.h"
#include "kalahari/gui/go_to_coordinator.h"
#include "kalahari/gui/image_filter_coordinator.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/paragraph_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/special_character_coordinator.h"
#include "kalahari/gui/style_coordinator.h"
#include "kalahari/gui/toolbar_keys.h"
#include "kalahari/gui/versions_coordinator.h"

#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

/// Commands @p ids change the book's text with the keys: enabled in one that can be changed,
/// greyed out in a read-only one, saying why
void addChangingCommands(EditCoordinator& edit, CommandRegistry& registry,
                         const std::vector<std::string>& ids) {
    edit.addTextCommands(ids, [](const editor::BookEditor& text) { return !text.isReadOnly(); });
    for (const std::string& id : ids) {
        if (Command* command = registry.getCommand(id)) {
            command->disabledReason = [&edit]() {
                const editor::BookEditor* text = edit.textWithKeys();
                return text != nullptr && text->isReadOnly() ? readOnlyReason() : QString();
            };
        }
    }
}

} // namespace

void MainWindow::createAnnotations() {
    // The annotation commands and the Annotations panel; a chapter is opened as from the
    // Navigator
    m_annotationsCoordinator = new AnnotationsCoordinator(
        *m_book, *m_commands,
        {.panel = m_dockCoordinator->annotationsPanel(),
         .dock = m_dockCoordinator->annotationsDock(),
         .centralTabs = m_dockCoordinator->centralTabs(), .statusBar = statusBar()},
        std::bind_front(&MainWindow::openElement, this), this);
    m_annotationsCoordinator->connectCommands();
    // Card Appearance and Colors... in the menu of a card opens the Annotations page
    connect(m_annotationsCoordinator, &AnnotationsCoordinator::settingsPageRequested, this,
            &MainWindow::openSettingsPage);
}

void MainWindow::createBookTextTools() {
    // Save Version and Version History of the text in front; a text is opened as from the
    // Navigator, and the bar under it says that a version was restored
    m_versionsCoordinator = new VersionsCoordinator(
        *m_book, *m_commands,
        {.centralTabs = m_dockCoordinator->centralTabs(), .statusBar = statusBar(), .window = this},
        std::bind_front(&MainWindow::openElement, this),
        std::bind_front(&MainWindow::showNotice, this), this);
    m_versionsCoordinator->connectCommands();
    // Format > Text Style: new styles of the book, the one at the cursor changed or deleted,
    // Manage Styles...; the bar under the text says that a style was deleted, with Undo
    m_styleCoordinator = new StyleCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(),
        std::bind_front(&MainWindow::showNotice, this),
        statusBar(), this, this);
    m_styleCoordinator->connectCommands();
    // Insert > Caption..., Cross-Reference... and List of Figures, and the numbers of the
    // captions of every open text in the book around it; Ctrl+click on a caption of another
    // text opens it, as from the Navigator
    m_captionCoordinator = new CaptionCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(),
        std::bind_front(&MainWindow::openElement, this),
        this, this);
    m_captionCoordinator->connectCommands();
    // A text opened, or the book's order of texts changed: other numbers
    connect(m_navigatorCoordinator, &NavigatorCoordinator::elementOpened, m_captionCoordinator,
            [this]() { m_captionCoordinator->refreshSoon(); });
    connect(m_navigatorCoordinator, &NavigatorCoordinator::refreshNavigatorRequested,
            m_captionCoordinator, [this]() { m_captionCoordinator->refreshSoon(); });
    // Image > Filter > Same Filter for All Images...; the bar under the text says how many
    // images changed, with Undo
    m_imageFilterCoordinator = new ImageFilterCoordinator(
        *m_book, m_dockCoordinator->centralTabs(),
        std::bind_front(&MainWindow::showNotice, this),
        statusBar(), this, this);
    // The buttons and the menu of the palette, in both places of the Paragraph and Styles panel
    for (ParagraphPanel* palette : {m_dockCoordinator->paragraphPanel(),
                                    m_dockCoordinator->propertiesParagraphPanel()}) {
        if (palette != nullptr) {
            palette->setStyleCoordinator(m_styleCoordinator);
        }
    }
    // Version History... of a text in the Navigator, and the buttons of the group of the
    // versions in the Properties panel: the text opens, if it is not open
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestVersionHistory,
            m_versionsCoordinator, &VersionsCoordinator::showHistory);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestSaveVersion,
            m_versionsCoordinator,
            [this](const QString& elementId) { m_versionsCoordinator->saveVersion(elementId); });
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestVersionHistory,
            m_versionsCoordinator, &VersionsCoordinator::showHistory);
    // The gear of the group of the versions: their settings
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestVersionSettings, this,
            settingsPageOpener(SettingsDialog::VERSIONS_PAGE));
}

void MainWindow::createNotes() {
    // Insert > Footnote and Endnote: in the book's text with the keys, not in a read-only one
    // nor in a plain text file (it keeps no notes); the frame of a note's text
    // the numbers of the notes of every open text in the book around it, and Insert >
    // Footnote Layout...; a click on an endnote of another text at the end of the book
    // opens that text, as from the Navigator
    m_footnoteCoordinator = new FootnoteCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(),
        [this]() { return textWithKeys(); },
        std::bind_front(&MainWindow::openElement, this),
        this, this);
    m_footnoteCoordinator->connectCommands();
    // The Footnotes panel: the notes of the text in front or of the book; a note of a closed
    // text opens it, as from the Navigator (the window owns the object)
    new FootnotesPanelCoordinator(*m_book, *m_footnoteCoordinator,
                                  m_dockCoordinator->footnotesPanel(),
                                  m_dockCoordinator->footnotesDock(),
                                  m_dockCoordinator->centralTabs(),
                                  {.open = std::bind_front(&MainWindow::openElement, this),
                                   .showNotice = std::bind_front(&MainWindow::showNotice, this)},
                                  this);
    // The panel Images and Tables: the images and tables of the text in front or of the book
    // with their captions, numbered as in the book; a figure of a closed text opens it, as
    // from the Navigator (the window owns the object)
    new FiguresPanelCoordinator(
        *m_book, *m_commands, m_dockCoordinator->figuresPanel(),
        m_dockCoordinator->figuresDock(), m_dockCoordinator->centralTabs(),
        {.open =
             std::bind_front(&MainWindow::openElement, this),
         .contextOf =
             [this](const QString& elementId) {
                 return m_captionCoordinator->contextFor(elementId);
             }},
        this);
    // A text opened, or the book's order of texts changed: other numbers
    connect(m_navigatorCoordinator, &NavigatorCoordinator::elementOpened, m_footnoteCoordinator,
            [this]() { m_footnoteCoordinator->refreshSoon(); });
    connect(m_navigatorCoordinator, &NavigatorCoordinator::refreshNavigatorRequested,
            m_footnoteCoordinator, [this]() { m_footnoteCoordinator->refreshSoon(); });
    const std::vector<std::string> noteCommands = {"insert.footnote", "insert.endnote"};
    m_editCoordinator->addTextCommands(noteCommands, [](const editor::BookEditor& text) {
        return !text.isReadOnly() && text.annotationsAllowed();
    });
    for (const std::string& id : noteCommands) {
        if (Command* command = commands().getCommand(id)) {
            command->disabledReason = [this]() {
                const editor::BookEditor* text = textWithKeys();
                if (text != nullptr && text->isReadOnly()) {
                    return readOnlyReason();
                }
                //: Why Insert > Footnote and Endnote are greyed out in a .txt file. In Polish:
                //: Plik zwykłego tekstu nie przechowuje przypisów
                return text != nullptr && !text->annotationsAllowed()
                           ? tr("A plain text file keeps no notes")
                           : QString();
            };
        }
    }
    m_editCoordinator->updateStates();
}

void MainWindow::createTextCommands() {
    // Book > Chapter Break: the text from the cursor to a new text right after the text with
    // the keys; the bar under the new text says where the text went, with Undo
    m_chapterBreakCoordinator = new ChapterBreakCoordinator(
        book(), commands(),
        {.centralTabs = m_dockCoordinator->centralTabs(), .statusBar = statusBar(), .window = this},
        m_navigatorCoordinator, [this]() { return textWithKeys(); },
        std::bind_front(&MainWindow::showNotice, this), this);
    m_chapterBreakCoordinator->connectCommands();
    m_editCoordinator->addTextCommands(
        {ChapterBreakCoordinator::COMMAND}, [this](const editor::BookEditor& text) {
            return m_chapterBreakCoordinator->canBreak(text);
        });

    // Edit > Cut to Clippings and Insert > Clipping from the Workshop: fragments to the
    // Workshop and back, with Undo on the bar under the text and Ctrl+Z in it
    m_clippingsCoordinator = new ClippingsCoordinator(
        book(), commands(), m_dockCoordinator->centralTabs(), m_navigatorCoordinator,
        [this]() { return textWithKeys(); },
        ClippingsCoordinator::Feedback{
            .showNotice =
                std::bind_front(&MainWindow::showNotice, this),
            .statusBar = statusBar(),
            .window = this},
        this);
    m_clippingsCoordinator->connectCommands();
    m_clippingsCoordinator->connectPanels(m_dockCoordinator->propertiesPanel(),
                                          m_materialListCoordinator);
    m_clippingsCoordinator->connectMarks(*m_paragraphMarksCoordinator);
    m_editCoordinator->addTextCommands(
        {ClippingsCoordinator::CUT_COMMAND}, [this](const editor::BookEditor& text) {
            return m_clippingsCoordinator->canCut(text);
        });
    m_editCoordinator->addTextCommands(
        {ClippingsCoordinator::INSERT_COMMAND}, [this](const editor::BookEditor& text) {
            return m_clippingsCoordinator->canInsert(text);
        });

    createCardsInText();

    // Insert > Date && Time... and the date and the time at once (Alt+Shift+D, Alt+Shift+T):
    // in the book's text with the keys, not in a read-only one; Insert > Field... not in a
    // plain text file either (it keeps no fields). The fields of every open text show the
    // book's title, author and language as the Properties panel changes them
    m_fieldCoordinator = new FieldCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(),
        [this]() { return textWithKeys(); }, this, this);
    m_fieldCoordinator->connectCommands();
    m_fieldCoordinator->setNoticeShower(
        std::bind_front(&MainWindow::showNotice, this));
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::bookChanged,
            m_fieldCoordinator, &FieldCoordinator::refresh);
    // The group of the own fields of the book in the Properties panel
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestNewOwnField,
            m_fieldCoordinator, [this]() {
                m_fieldCoordinator->newOwnField(QString(), m_dockCoordinator->propertiesPanel());
            });
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestInsertOwnField,
            m_fieldCoordinator, [this](const QString& id) {
                EditorPanel* panel = getCurrentEditor();
                if (panel != nullptr && panel->isBookText()) {
                    m_fieldCoordinator->insertOwnField(panel->getBookEditor(), id);
                }
            });
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestFieldSettings, this,
            settingsPageOpener(SettingsDialog::FIELDS_PAGE));
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::bookLanguageChanged,
            m_fieldCoordinator, &FieldCoordinator::refresh);
    addChangingCommands(*m_editCoordinator, commands(),
                        {FieldCoordinator::DATE_TIME_COMMAND, FieldCoordinator::DATE_COMMAND,
                         FieldCoordinator::TIME_COMMAND});
    m_editCoordinator->addTextCommands(
        {FieldCoordinator::FIELD_COMMAND}, [](const editor::BookEditor& text) {
            return FieldCoordinator::whyNoField(text).isEmpty();
        });
    if (Command* command = commands().getCommand(FieldCoordinator::FIELD_COMMAND)) {
        command->disabledReason = [this]() {
            const editor::BookEditor* text = textWithKeys();
            return text != nullptr ? FieldCoordinator::whyNoField(*text) : QString();
        };
    }

    // Edit > Go To...: in the book's text with the keys, also a read-only one; the window
    // stays open over the text that had the keys last
    m_goToCoordinator = new GoToCoordinator(
        *m_commands,
        [this]() { return textWithKeys(); },
        this, this);
    m_goToCoordinator->connectCommands();
    m_editCoordinator->addTextCommands({GoToCoordinator::COMMAND},
                                       [](const editor::BookEditor&) { return true; });
}

void MainWindow::createTypingAids() {
    // After a command given in a toolbar the keys go back where they were, in the text or a
    // field; a floating toolbar, a window of its own, takes them at a click (the window owns
    // the object)
    new ToolbarKeys(this, this);

    // Auto-correct as you type turned on and off as a whole (the window owns the object)
    auto* autoCorrect = new AutoCorrectCoordinator(*m_commands, statusBar(), this);
    autoCorrect->connectCommands();

    // Insert > Special Character...: the window inserts in the chapter in front; the
    // characters given keys there work as the formatting characters (the window owns the
    // object)
    m_specialCharacterCoordinator = new SpecialCharacterCoordinator(
        *m_commands, this, statusBar(), [this]() { return textInFront(); },
        std::bind_front(&MainWindow::insertCharacters, this),
        [this](const std::vector<std::string>& ids) {
            addChangingCommands(*m_editCoordinator, commands(), ids);
            m_editCoordinator->updateStates();
        },
        this);
    m_specialCharacterCoordinator->connectCommands();
}

void MainWindow::createCardsInText() {
    // In the text with the keys, also on its context menu
    m_cardsInTextCoordinator = new CardsInTextCoordinator(
        book(), commands(), m_dockCoordinator->centralTabs(),
        [this]() { return textWithKeys(); },
        std::bind_front(&MainWindow::openElement, this), this, this);
    m_cardsInTextCoordinator->connectCommands();
    m_editCoordinator->addTextCommands(
        {CardsInTextCoordinator::LINK_COMMAND}, [this](const editor::BookEditor& text) {
            return m_cardsInTextCoordinator->canLink(text);
        });
    m_editCoordinator->addTextCommands(
        {CardsInTextCoordinator::OPEN_COMMAND}, [this](const editor::BookEditor& text) {
            return m_cardsInTextCoordinator->canOpen(text);
        });
}

} // namespace kalahari::gui
