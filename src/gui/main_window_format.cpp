// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_format.cpp
/// @brief The Format menu of the book window: what its commands do in the document in front,
///        its submenus of colors, list sets and styles, and the tab guides

#include "kalahari/gui/main_window.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/character_format.h"
#include "kalahari/editor/tab_guides.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/list_sets_menu.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/paragraph_style_menu.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/widgets/color_menu.h"

#include <QActionGroup>
#include <QStatusBar>

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>

namespace kalahari::gui {

namespace {

/// How long the status bar says what a command of the Format menu did
constexpr int FORMAT_MESSAGE_MS = 4000;

} // namespace

void MainWindow::setFormatCallbacks(CommandCallbacks& callbacks) {
    // The formats, the alignments, the indents and the styles change the paragraphs of the
    // cursor or the selection in the document in front, the buttons checked as the text at
    // the cursor is then
    callbacks.onFormatBold = onTextInFront(&editor::BookEditor::toggleBold);
    callbacks.onFormatItalic = onTextInFront(&editor::BookEditor::toggleItalic);
    callbacks.onFormatUnderline = onTextInFront(&editor::BookEditor::toggleUnderline);
    callbacks.onFormatStrikethrough = onTextInFront(&editor::BookEditor::toggleStrikethrough);
    callbacks.onSuperscript = onTextInFront(&editor::BookEditor::toggleSuperscript);
    callbacks.onSubscript = onTextInFront(&editor::BookEditor::toggleSubscript);
    callbacks.onSmallCaps = onTextInFront(&editor::BookEditor::toggleSmallCaps);
    callbacks.onAllCaps = onTextInFront(&editor::BookEditor::toggleAllCaps);
    callbacks.onChangeCase = [this](editor::CaseChange change) {
        onTextInFront([change](editor::BookEditor& text) { text.changeCase(change); })();
    };
    callbacks.onClearFormatting = onTextInFront(&editor::BookEditor::clearFormatting);
    callbacks.onAlignLeft = onTextInFront(&editor::BookEditor::setAlignLeft);
    callbacks.onAlignCenter = onTextInFront(&editor::BookEditor::setAlignCenter);
    callbacks.onAlignRight = onTextInFront(&editor::BookEditor::setAlignRight);
    callbacks.onAlignJustify = onTextInFront(&editor::BookEditor::setAlignJustify);
    callbacks.onIncreaseIndent = onTextInFront(&editor::BookEditor::increaseIndent);
    callbacks.onDecreaseIndent = onTextInFront(&editor::BookEditor::decreaseIndent);
    callbacks.onParagraphStyle = [this](const QString& styleId) {
        core::Logger::getInstance().info("Action triggered: Text Style {}", styleId.toStdString());
        // Choosing the style in use changes nothing, the style stays checked
        onTextInFront([&styleId](editor::BookEditor& text) {
            text.applyParagraphStyle(styleId);
        })();
    };
    callbacks.onTabGuide = [this](TabGuideCommand command) { onTabGuide(command); };

    // Format > Font..., Paragraph... and Bullets and Numbering...: the windows of the editor
    // in front
    callbacks.onFont = onPanelInFront(&EditorPanel::showFontDialog);
    callbacks.onParagraph = onPanelInFront(&EditorPanel::showParagraphDialog);
    callbacks.onBulletsNumbering = onPanelInFront(&EditorPanel::showBulletsAndNumbering);
    // A new list with the default set of its kind, as the book has its sets now
    const auto toggleList = [this](editor::ListKind kind) {
        return onPanelInFront([kind](EditorPanel& panel) {
            if (editor::BookEditor* text = panel.getBookEditor()) {
                panel.applyNewLists();
                text->toggleList(kind);
            }
        });
    };
    callbacks.onBullets = toggleList(editor::ListKind::Bulleted);
    callbacks.onNumbering = toggleList(editor::ListKind::Numbered);
    // Given keys: the sets open under the cursor of the text
    callbacks.onListSets = [this]() {
        const editor::BookEditor* text = textInFront();
        if (text == nullptr || m_listSetsMenu == nullptr) {
            return;
        }
        const QRect cursor = text->inputMethodQuery(Qt::ImCursorRectangle).toRect();
        m_listSetsMenu->popup(text->mapToGlobal(cursor.bottomLeft()));
    };

    // The colors: the one chosen last in their submenus
    callbacks.onFontColor = [this]() {
        if (m_fontColorMenu != nullptr) {
            applyColor(m_fontColorMenu->lastColor(), false);
        }
    };
    callbacks.onHighlightColor = [this]() {
        if (m_highlightColorMenu != nullptr) {
            applyColor(m_highlightColorMenu->lastColor(), true);
        }
    };
    callbacks.onCopyFormatting = onTextInFront([this](editor::BookEditor& text) {
        text.copyFormatting();
        statusBar()->showMessage(
            tr("Formatting copied: select text and choose Format > Paste Formatting"),
            FORMAT_MESSAGE_MS);
    });
    callbacks.onPasteFormatting = onTextInFront([this](editor::BookEditor& text) {
        if (!editor::BookEditor::hasCopiedFormatting()) {
            statusBar()->showMessage(
                tr("No formatting copied yet: choose Format > Copy Formatting first"),
                FORMAT_MESSAGE_MS);
            return;
        }
        text.pasteFormatting();
    });

    // Format > Page Size and Margins...: the pages and the margins are in the settings
    callbacks.onPageSettings = settingsPageOpener(SettingsDialog::PAGES_PAGE);
}

void MainWindow::createFormatMenus() {
    // Format > Text Style also shows the other styles of the text in front (the window owns
    // the object)
    if (const QAction* heading = commands().getAction(
            QString::fromLatin1(styleCommands().front().commandId))) {
        for (QObject* object : heading->associatedObjects()) {
            if (auto* menu = qobject_cast<QMenu*>(object)) {
                new ParagraphStyleMenu(
                    *m_commands, menu, [this]() { return textInFront(); }, this);
                break;
            }
        }
    }
    createColorMenus();
    createListSetsMenus();

    // The alignments: one of them checked, as the paragraph at the cursor is aligned
    CommandRegistry& registry = commands();
    auto* alignGroup = new QActionGroup(this);
    alignGroup->setExclusive(true);
    for (const char* id :
         {"format.alignLeft", "format.alignCenter", "format.alignRight", "format.justify"}) {
        if (QAction* action = registry.getAction(QString::fromLatin1(id))) {
            alignGroup->addAction(action);
        }
    }
}

void MainWindow::createColorMenus() {
    // The swatch of the color at the cursor framed (the window owns the menus)
    const auto shownColor = [this](bool highlight) {
        return [this, highlight]() {
            const editor::BookEditor* text = textInFront();
            if (text == nullptr) {
                return QColor();
            }
            const editor::CharacterFormat shown = text->shownCharacterFormat();
            return (highlight ? shown.highlight : shown.color).value_or(QColor());
        };
    };
    m_fontColorMenu = new ColorMenu(ColorMenu::Kind::Text, shownColor(false), this);
    m_highlightColorMenu = new ColorMenu(ColorMenu::Kind::Highlight, shownColor(true), this);
    for (ColorMenu* menu : {m_fontColorMenu, m_highlightColorMenu}) {
        const bool highlight = menu == m_highlightColorMenu;
        if (QAction* command = commands().getAction(
                highlight ? QStringLiteral("format.highlightColor")
                          : QStringLiteral("format.fontColor"))) {
            command->setMenu(menu);
        }
        connect(menu, &ColorMenu::colorChosen, this,
                [this, highlight](const QColor& color) { applyColor(color, highlight); });
    }
}

void MainWindow::createListSetsMenus() {
    // The sets for the menu and for both buttons (the window owns the menus)
    const auto editorInFront = [this]() { return textInFront(); };
    const auto bookInFront = [this]() -> const core::ProjectManager* {
        const EditorPanel* panel = getCurrentEditor();
        return panel != nullptr && panel->isBookText() ? m_book.get() : nullptr;
    };
    for (const ListSetsMenu::Kind kind :
         {ListSetsMenu::Kind::All, ListSetsMenu::Kind::Numbered, ListSetsMenu::Kind::Bulleted}) {
        auto* menu = new ListSetsMenu(kind, *m_commands, editorInFront, bookInFront, this);
        connect(menu, &ListSetsMenu::setChosen, this, [this]() { updateEditorActionStates(); });
        if (kind == ListSetsMenu::Kind::All) {
            m_listSetsMenu = menu;
            if (QAction* command = commands().getAction(QStringLiteral("format.listSets"))) {
                command->setMenu(menu);
            }
        } else if (m_toolbarManager != nullptr) {
            m_toolbarManager->setButtonMenu(kind == ListSetsMenu::Kind::Numbered
                                                ? QStringLiteral("format.numbering")
                                                : QStringLiteral("format.bullets"),
                                            menu);
        }
    }
}

void MainWindow::applyColor(const QColor& color, bool highlight) {
    core::Logger::getInstance().info("Action triggered: {} {}",
                                     highlight ? "Highlight Color" : "Font Color",
                                     color.isValid() ? color.name().toStdString() : "none");
    if (editor::BookEditor* text = textInFront()) {
        editor::CharacterFormat changes;
        (highlight ? changes.highlight : changes.color) = color;
        text->applyCharacterFormat(changes);
    }
    updateEditorActionStates();
}

void MainWindow::onTabGuide(TabGuideCommand command) {
    editor::BookEditor* text = textInFront();
    if (text == nullptr) {
        return;
    }
    editor::TabGuideOutcome outcome;
    switch (command) {
        case TabGuideCommand::Toggle:
            outcome = text->toggleTabGuideAtCursor();
            break;
        case TabGuideCommand::MoveLeft:
            outcome = text->moveTabGuide(-1);
            break;
        case TabGuideCommand::MoveRight:
            outcome = text->moveTabGuide(1);
            break;
        case TabGuideCommand::RemoveAll:
            outcome = text->clearTabGuides();
            break;
    }
    if (const QString message = tabGuideMessage(outcome); !message.isEmpty()) {
        statusBar()->showMessage(message, FORMAT_MESSAGE_MS);
    }
}

QString MainWindow::tabGuideMessage(const editor::TabGuideOutcome& outcome) {
    using editor::TabGuideResult;
    const QString at = QLocale().toString(outcome.at);
    switch (outcome.result) {
        case TabGuideResult::Added:
            //: In Polish: Linia tabulatora na %1 mm: Tab wyrównuje do niej tekst
            return tr("Tab guide at %1 mm: Tab aligns the text to it").arg(at);
        case TabGuideResult::Removed:
            //: In Polish: Usunięto linię tabulatora z %1 mm
            return tr("Tab guide at %1 mm removed").arg(at);
        case TabGuideResult::Moved:
            return tr("Tab guide at %1 mm").arg(at);
        case TabGuideResult::Cleared:
            return tr("All tab guides removed");
        case TabGuideResult::NoGuides:
            //: The menus as the Polish program names them: Format > Wyrównanie > Ustaw lub
            //: usuń linię tabulatora
            return tr("The text has no tab guides: Format > Align Text > Set or Remove Tab "
                      "Guide sets one at the cursor");
        case TabGuideResult::AtEdge:
            return tr("A tab guide goes inside the text: move the cursor away from its edge");
        case TabGuideResult::Full:
            return tr("The text has %1 tab guides, the most it can have")
                .arg(editor::MAX_TAB_GUIDES);
        case TabGuideResult::Blocked:
            return tr("The tab guide at %1 mm goes no further: another guide or the edge of the "
                      "text is there")
                .arg(at);
        case TabGuideResult::Refused:
            break;
    }
    return {};
}

} // namespace kalahari::gui
