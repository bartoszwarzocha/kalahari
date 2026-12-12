// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file edit_coordinator_reasons.cpp
/// @brief EditCoordinator: why the commands are greyed out

#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/detail/edit_coordinator_target.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/paste_target.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QLineEdit>
#include <QString>

#include <algorithm>
#include <array>

namespace kalahari::gui {

namespace {

using Edit = EditCoordinator::Edit;

/// The categories of the commands that work on the text in front (the ones of the Edit,
/// Insert, Format, Table, Image, View and Tools menus and the Book menu's Scene Break)
constexpr std::array<const char*, 8> TEXT_CATEGORIES = {"EDIT",  "INSERT", "FORMAT", "TABLE",
                                                        "IMAGE", "VIEW",   "TOOLS",  "BOOK"};

/// Whether @p edit changes what it works on
bool changes(Edit edit) {
    return edit != Edit::Copy && edit != Edit::SelectAll;
}

/// Why @p edit does nothing in a text or a field that it works in
QString nothingFor(Edit edit) {
    switch (edit) {
    case Edit::Undo:
        //: Why Edit > Undo is greyed out. In Polish: Nie ma czego cofnąć
        return EditCoordinator::tr("There is nothing to undo");
    case Edit::Redo:
        //: Why Edit > Redo is greyed out. In Polish: Nie ma czego ponowić
        return EditCoordinator::tr("There is nothing to redo");
    case Edit::Cut:
    case Edit::Copy:
    case Edit::Delete:
        //: Why Edit > Cut, Copy and Delete are greyed out. In Polish: Nic nie jest zaznaczone
        return EditCoordinator::tr("Nothing is selected");
    case Edit::Paste:
        //: Why Edit > Paste is greyed out. In Polish: W schowku nie ma niczego, co można tu
        //: wkleić
        return EditCoordinator::tr("The clipboard holds nothing to paste here");
    case Edit::SelectAll:
        //: Why Edit > Select All is greyed out in an empty field. In Polish: Nie ma czego
        //: zaznaczyć
        return EditCoordinator::tr("There is nothing to select");
    }
    return {};
}

/// Why a command that changes the text is greyed out in a read-only text or field
QString cannotChange() {
    //: Why Undo, Redo, Cut, Paste, Delete and the commands that change the text are greyed
    //: out in a text or a field that only shows. In Polish: Tego tekstu nie można zmieniać
    return EditCoordinator::tr("This text cannot be changed");
}

/// Why a command of the text is greyed out with no text in front (the Dashboard, no tab)
QString noTextInFront() {
    //: Why the commands of the text are greyed out with no text in front (the Dashboard, no
    //: tab). In Polish: Na wierzchu nie ma tekstu
    return EditCoordinator::tr("No text is in front");
}

}  // namespace

QString EditCoordinator::fallbackReason(const Command& command) const {
    const editor::BookEditor* front = m_editorInFront ? m_editorInFront() : nullptr;
    const bool textCommand =
        std::ranges::any_of(m_textCommands,
                    [&command](const auto& entry) { return entry.first == command.id; });
    if (textCommand) {
        const editor::BookEditor* text = textWithKeys();
        if (text == nullptr) {
            //: Why the commands of the book's text are greyed out with the keys in a field or
            //: a panel. In Polish: Kursor nie jest w tekście książki
            return front != nullptr ? tr("The cursor is not in a text of the book")
                                    : noTextInFront();
        }
        return text->isReadOnly() ? cannotChange() : QString();
    }
    const bool ofText = std::ranges::any_of(TEXT_CATEGORIES,
                                    [&command](const char* category) {
                                        return command.category == category;
                                    });
    return ofText && front == nullptr ? noTextInFront() : QString();
}

QString EditCoordinator::whyNot(Edit edit, QWidget* element) const {
    if (canDo(edit, element)) {
        return {};
    }
    const Target target = targetOf(element);
    if (target.isField()) {
        return whyNotInField(target, edit);
    }
    if (target.hasEdit(edit)) {
        return nothingFor(edit);
    }
    if (target.list != nullptr) {
        return whyNotInList(*target.list, edit);
    }
    //: Why the Edit commands are greyed out with the keys outside a text and a field (on a
    //: button, in the Dashboard). In Polish: Kursor nie jest w tekście ani w polu
    return tr("The cursor is not in a text or a field");
}

QString EditCoordinator::whyNotInField(const Target& target, Edit edit) {
    if (target.line != nullptr && target.line->echoMode() != QLineEdit::Normal &&
        target.line->hasSelectedText() && (edit == Edit::Cut || edit == Edit::Copy)) {
        //: Why Cut and Copy are greyed out in a field of a password. In Polish: Hasła się
        //: nie kopiuje
        return tr("A password is not copied");
    }
    return target.isReadOnly() && changes(edit) ? cannotChange() : nothingFor(edit);
}

QString EditCoordinator::whyNotInList(const QAbstractItemView& list, Edit edit) {
    if (edit == Edit::Copy) {
        //: Why Edit > Copy is greyed out in a list. In Polish: Żaden element listy nie
        //: jest wybrany
        return tr("No item of the list is chosen");
    }
    if (edit == Edit::SelectAll) {
        const QAbstractItemModel* model = list.model();
        return model != nullptr && model->rowCount(list.rootIndex()) > 0
                   //: Why Edit > Select All is greyed out in a list. In Polish: Na tej
                   //: liście wybiera się jeden element naraz
                   ? tr("This list chooses one item at a time")
                   //: Why Edit > Select All is greyed out in an empty list. In Polish:
                   //: Lista jest pusta
                   : tr("The list is empty");
    }
    if (edit == Edit::Paste && dynamic_cast<const PasteTarget*>(&list) != nullptr) {
        return nothingFor(edit);
    }
    //: Why Undo, Redo, Cut, Paste and Delete are greyed out in a list. In Polish: Na liście
    //: nie można tego zrobić
    return tr("This is not possible in a list");
}

}  // namespace kalahari::gui
