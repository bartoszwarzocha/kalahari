// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_edit.cpp
/// @brief The Edit and Insert menus of the book window: what their commands do in the element
///        with the keys or in the document in front, and when they can be given

#include "kalahari/gui/main_window.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/clipboard_handler.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/quick_insert_controller.h"
#include "kalahari/gui/book_dictionary_coordinator.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/dialogs/edit_dialogs.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/edit_target.h"
#include "kalahari/gui/material_list_coordinator.h"
#include "kalahari/gui/panels/book_dictionary_panel.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/material_list_panel.h"
#include "kalahari/gui/panels/preview_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/special_character_coordinator.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QStatusBar>

#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

/// How long the status bar says what an edit command did
constexpr int EDIT_MESSAGE_MS = 2000;

/// Grey out @p command also while @p whyNot gives a reason, which its tooltip and the status
/// bar then say; a reason it has already (a book open read-only) comes first
void greyOutAlso(Command& command, const std::function<QString()>& whyNot) {
    command.isEnabled = [enabled = command.isEnabled, whyNot]() {
        return (!enabled || enabled()) && whyNot().isEmpty();
    };
    command.disabledReason = [reason = command.disabledReason, whyNot]() {
        const QString first = reason ? reason() : QString();
        return first.isEmpty() ? whyNot() : first;
    };
}

} // namespace

void MainWindow::setEditCallbacks(CommandCallbacks& callbacks) {
    // The edit commands work on the element with the keys (EditCoordinator): where they cannot,
    // they do nothing
    callbacks.onUndo = [this]() { runEdit(EditCoordinator::Edit::Undo, tr("Undo performed")); };
    callbacks.onRedo = [this]() { runEdit(EditCoordinator::Edit::Redo, tr("Redo performed")); };
    callbacks.onCut = [this]() { runEdit(EditCoordinator::Edit::Cut, tr("Cut to clipboard")); };
    callbacks.onCopy = [this]() {
        if (m_editCoordinator != nullptr
            && m_editCoordinator->execute(EditCoordinator::Edit::Copy)) {
            statusBar()->showMessage(tr("Copied to clipboard"), EDIT_MESSAGE_MS);
        }
    };
    callbacks.onPaste = [this]() {
        runEdit(EditCoordinator::Edit::Paste, tr("Pasted from clipboard"));
    };
    callbacks.onDelete = [this]() {
        if (m_editCoordinator != nullptr) {
            m_editCoordinator->execute(EditCoordinator::Edit::Delete);
        }
    };
    callbacks.onSelectAll = [this]() { onSelectAll(); };

    // Select Word, Select Paragraph and the pastes in each mode work in the book's text with
    // the keys (EditCoordinator::addTextCommands())
    callbacks.onSelectWord = onTextWithKeys(&editor::BookEditor::selectWord);
    callbacks.onSelectParagraph = onTextWithKeys(&editor::BookEditor::selectParagraph);
    const auto pasteAs = [this](editor::PasteMode mode) {
        return onTextWithKeys([this, mode](editor::BookEditor& text) {
            text.pasteAs(mode);
            statusBar()->showMessage(tr("Pasted from clipboard"), EDIT_MESSAGE_MS);
        });
    };
    callbacks.onPasteSourceFormatting = pasteAs(editor::PasteMode::Source);
    callbacks.onPasteMergeFormatting = pasteAs(editor::PasteMode::Merge);
    callbacks.onPasteTextOnly = pasteAs(editor::PasteMode::Text);
    callbacks.onPasteSpecial = onTextWithKeys([this](editor::BookEditor& text) {
        if (dialogs::PasteSpecialDialog::pasteInto(text, this)) {
            statusBar()->showMessage(tr("Pasted from clipboard"), EDIT_MESSAGE_MS);
        }
    });

    // Find goes to the search of what is in front; Find Next, Find Previous and Replace work
    // in the document in front
    callbacks.onFind = [this]() { onFind(); };
    callbacks.onFindNext = onTextInFront(&editor::BookEditor::findNext);
    callbacks.onFindPrevious = onTextInFront(&editor::BookEditor::findPrevious);
    callbacks.onFindReplace = onTextInFront(&editor::BookEditor::showFindReplace);
}

void MainWindow::setInsertCallbacks(CommandCallbacks& callbacks) {
    // The objects of the Insert menu work in the book's text with the keys
    // (EditCoordinator::addTextCommands())
    const auto insert = [this](editor::TextObject object) {
        return onTextWithKeys(
            [object](editor::BookEditor& text) { text.insertTextObject(object); });
    };
    callbacks.onInsertHorizontalLine = insert(editor::TextObject::HorizontalRule);
    callbacks.onInsertSceneBreak = insert(editor::TextObject::SceneBreak);
    callbacks.onInsertPageBreak = insert(editor::TextObject::PageBreak);
    // The list of quick insert of the text (EditorPanel), with all its items
    callbacks.onQuickInsert = onTextWithKeys([](editor::BookEditor& text) {
        if (auto* quick = text.findChild<editor::QuickInsertController*>(
                QString(), Qt::FindDirectChildrenOnly)) {
            quick->openAtCursor();
        }
    });
    callbacks.onSpecialCharacter = [this]() {
        if (m_specialCharacterCoordinator != nullptr) {
            m_specialCharacterCoordinator->openWindow();
        }
    };
    callbacks.onQuickCharacter = [this]() {
        if (m_specialCharacterCoordinator != nullptr) {
            m_specialCharacterCoordinator->openPalette();
        }
    };
    callbacks.onInsertCharacters = std::bind_front(&MainWindow::insertCharacters, this);
    // Insert > Link...: the window of the link at the cursor, of the editor in front
    callbacks.onInsertLink = onPanelInFront(&EditorPanel::showHyperlinkDialog);
    // Insert > Image...: the system window choosing a picture, of the editor in front, then
    // the window of its caption
    callbacks.onInsertImage = onPanelInFront([this](EditorPanel& editor) {
        editor.showInsertImageDialog([this](editor::BookEditor& text) {
            return m_captionCoordinator->askNewImageCaption(text);
        });
    });
    // Insert > Table...: the window of the new table, of the editor in front
    callbacks.onInsertTable = onPanelInFront(&EditorPanel::showInsertTableDialog);
    // The Table and Image menus: in the table, or on the selected image, of the book's text
    // with the keys; the windows are those of its panel
    callbacks.onTable = [this](TableCommand command) {
        if (editor::BookEditor* text = textWithKeys()) {
            onTableCommand(*text, command);
        }
    };
    callbacks.onImage = [this](ImageCommand command) {
        if (editor::BookEditor* text = textWithKeys()) {
            onImageCommand(*text, command);
        }
    };
}

editor::BookEditor* MainWindow::textWithKeys() const {
    return m_editCoordinator != nullptr ? m_editCoordinator->textWithKeys() : nullptr;
}

std::function<void()> MainWindow::onTextWithKeys(
    const std::function<void(editor::BookEditor&)>& action) {
    return [this, action]() {
        if (editor::BookEditor* text = textWithKeys()) {
            action(*text);
        }
    };
}

void MainWindow::insertCharacters(const QString& characters) {
    if (editor::BookEditor* text = textWithKeys()) {
        text->insertCharacters(characters);
    }
}

void MainWindow::runEdit(EditCommand edit, const QString& done) {
    if (m_editCoordinator == nullptr) {
        return;
    }
    // An element that tells what it did itself is not told of again
    const bool saysItself = m_editCoordinator->saysItself(edit);
    if (m_editCoordinator->execute(edit) && !saysItself) {
        statusBar()->showMessage(done, EDIT_MESSAGE_MS);
    }
}

void MainWindow::onSelectAll() {
    core::Logger::getInstance().info("Action triggered: Select All");
    if (m_editCoordinator == nullptr) {
        return;
    }
    // A list selects its items: there is no text to tell of
    QWidget* element = m_editCoordinator->focusedElement();
    if (m_editCoordinator->execute(EditCoordinator::Edit::SelectAll, element) &&
        qobject_cast<QAbstractItemView*>(element) == nullptr) {
        statusBar()->showMessage(tr("All text selected"), EDIT_MESSAGE_MS);
    }
}

void MainWindow::onFind() {
    core::Logger::getInstance().info("Action triggered: Find");

    // A list of materials, a preview or the book's dictionary in front: its search
    if (MaterialListPanel* list = m_materialListCoordinator != nullptr
                                      ? m_materialListCoordinator->currentList()
                                      : nullptr) {
        list->focusSearch();
        return;
    }
    if (BookDictionaryPanel* dictionary = m_bookDictionaryCoordinator != nullptr
                                              ? m_bookDictionaryCoordinator->currentPanel()
                                              : nullptr) {
        dictionary->focusSearch();
        return;
    }
    if (PreviewPanel* preview = currentPreview(); preview != nullptr && preview->canFind()) {
        preview->find();
        return;
    }
    if (editor::BookEditor* text = textInFront()) {
        text->showFind();
    }
}

bool MainWindow::canFind() {
    const PreviewPanel* preview = currentPreview();
    return hasDocumentInFront() || (preview != nullptr && preview->canFind()) ||
           (m_materialListCoordinator != nullptr &&
            m_materialListCoordinator->currentList() != nullptr) ||
           (m_bookDictionaryCoordinator != nullptr &&
            m_bookDictionaryCoordinator->currentPanel() != nullptr);
}

void MainWindow::createEditing() {
    // Undo, Redo, Cut, Copy, Paste and Select All work on the element with the keys; what
    // is done in the Annotations panel is undone in the text in front
    m_editCoordinator = new EditCoordinator(
        *m_commands, [this]() { return textInFront(); }, this);
    m_editCoordinator->connectCommands();

    // Select Word, Select Paragraph, the objects and the formatting characters of the Insert
    // menu and the pastes in each mode work in the book's text with the keys: in a field (the
    // find bar, the Navigator's filter) they are greyed out, and Ctrl+Enter stays with the
    // field. Over a chapter of a book open read-only the objects, the characters and the
    // pastes are greyed out, saying why
    m_editCoordinator->addTextCommands({"edit.selectWord", "edit.selectParagraph"},
                                       [](const editor::BookEditor&) { return true; });
    addInsertCommands();
    addPasteCommands();
}

void MainWindow::addInsertCommands() {
    using Text = const editor::BookEditor&;
    // The objects not in a cell of a table, which holds only text
    const std::vector<std::string> objectCommands = {
        "insert.horizontalLine", "insert.sceneBreak", "insert.pageBreak", "book.sceneBreak"};
    m_editCoordinator->addTextCommands(
        objectCommands, [](Text text) { return !text.isReadOnly() && !text.isInTable(); });
    for (const std::string& id : objectCommands) {
        explainInText(id, [](Text text) { return text.isInTable() ? inTableReason() : QString(); });
    }
    const std::vector<std::string> characterCommands = {
        "insert.specialChar", "insert.quickCharacter", "insert.noBreakSpace",
        "insert.nonBreakingHyphen", "insert.optionalHyphen", "insert.enDash", "insert.emDash",
        "insert.quickInsert"};
    m_editCoordinator->addTextCommands(characterCommands,
                                       [](Text text) { return !text.isReadOnly(); });
    for (const std::string& id : characterCommands) {
        explainInText(id, [](Text) { return QString(); });
    }
}

void MainWindow::addPasteCommands() {
    using Text = const editor::BookEditor&;
    // The pastes in each mode: with something on the clipboard, as Paste
    std::vector<std::string> pasteCommands = {
        "edit.pasteSourceFormatting", "edit.pasteMergeFormatting", "edit.pasteTextOnly"};
    m_editCoordinator->addTextCommands(pasteCommands, [](Text text) { return text.canPaste(); });
    // Paste Special... also with a picture alone, which Paste inserts too (its formats only:
    // reading the content may ask another program for it)
    m_editCoordinator->addTextCommands({"edit.pasteSpecial"}, [](Text text) {
        const QMimeData* clipboard = QGuiApplication::clipboard()->mimeData();
        return !text.isReadOnly() && clipboard != nullptr &&
               (clipboard->hasText() || clipboard->hasHtml() || clipboard->hasImage() ||
                clipboard->hasUrls() ||
                clipboard->hasFormat(QString::fromLatin1(editor::MIME_KML)));
    });
    pasteCommands.emplace_back("edit.pasteSpecial");
    for (const std::string& id : pasteCommands) {
        explainInText(id, [](Text) {
            //: Why the pastes of the Edit menu are greyed out in the text. In Polish: W schowku
            //: nie ma niczego, co można tu wkleić
            return tr("The clipboard holds nothing to paste here");
        });
    }
}

void MainWindow::bindEditCommands() {
    CommandRegistry& registry = commands();
    // Insert > Table... also not in a cell of a table, which holds only text
    if (Command* table = registry.getCommand("insert.table")) {
        greyOutAlso(*table, [this]() {
            const editor::BookEditor* text = textInFront();
            return text != nullptr && text->isInTable() ? inTableReason() : QString();
        });
    }
    // Insert > Image... also needs a folder for the images: a new file is saved first
    if (Command* image = registry.getCommand("insert.image")) {
        greyOutAlso(*image, [this]() {
            const editor::BookEditor* text = textInFront();
            return text != nullptr && text->imagesFolder().isEmpty() ? noImagesFolderReason()
                                                                     : QString();
        });
    }
    // Find goes to the search of a list of materials, of the book's dictionary and of the
    // preview of a PDF file too
    if (Command* find = registry.getCommand("edit.find")) {
        find->isEnabled = [this]() { return canFind(); };
    }
}

void MainWindow::explainInText(const std::string& id,
                               const std::function<QString(const editor::BookEditor&)>& why) {
    if (Command* command = commands().getCommand(id)) {
        command->disabledReason = [this, why]() {
            const editor::BookEditor* text = textWithKeys();
            if (text == nullptr) {
                return QString();
            }
            return text->isReadOnly() ? readOnlyReason() : why(*text);
        };
    }
}

} // namespace kalahari::gui
