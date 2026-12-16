// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_tables.cpp
/// @brief The Table menu of the book window: its commands enabled where they work, saying why
///        not, and run in the text with the keys or in the windows of its panel

#include "kalahari/gui/main_window.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"

#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

/// The commands of the Table menu that work in the table with the cursor
constexpr std::array TABLE_COMMANDS = {
    "table.insertRowsAbove", "table.insertRowsBelow", "table.insertColumnsLeft",
    "table.insertColumnsRight", "table.deleteRows",   "table.deleteColumns",
    "table.deleteTable",       "table.splitCells",    "table.distributeRows",
    "table.distributeColumns", "table.tableToText",   "table.caption",
    "table.properties"};

/// The commands of the Table menu that select a part of the table
constexpr std::array TABLE_SELECT_COMMANDS = {"table.selectCell", "table.selectRow",
                                              "table.selectColumn", "table.selectTable"};

/// The reason of a command of the Table menu greyed out in a text: in a table @p why, outside
/// it that the cursor is not in one
std::function<QString(const editor::BookEditor&)> inTableOr(const QString& why) {
    return [why](const editor::BookEditor& text) {
        //: Why the commands of the Table menu are greyed out outside a table. In Polish:
        //: Kursor nie jest w tabeli
        return text.isInTable() ? why : MainWindow::tr("The cursor is not in a table");
    };
}

} // namespace

QString MainWindow::inTableReason() {
    //: Why Insert > Horizontal Line, Scene Break, Page Break and Table are greyed out with the
    //: cursor in a table. In Polish: Komórka tabeli może zawierać tylko tekst
    return tr("A cell of a table holds only text");
}

void MainWindow::addTableCommands() {
    // Each greyed out where it does nothing: over a chapter of a book open read-only those
    // that change the text, and outside a table those of a table
    using Text = const editor::BookEditor&;
    m_editCoordinator->addTextCommands(
        std::vector<std::string>(TABLE_COMMANDS.begin(), TABLE_COMMANDS.end()),
        [](Text text) { return !text.isReadOnly() && text.isInTable(); });
    m_editCoordinator->addTextCommands(
        std::vector<std::string>(TABLE_SELECT_COMMANDS.begin(), TABLE_SELECT_COMMANDS.end()),
        [](Text text) { return text.isInTable(); });
    m_editCoordinator->addTextCommands({"table.insert"}, [](Text text) {
        return !text.isReadOnly() && !text.isInTable();
    });
    m_editCoordinator->addTextCommands({"table.mergeCells"}, [](Text text) {
        return !text.isReadOnly() && text.canMergeTableCells();
    });
    m_editCoordinator->addTextCommands({"table.headerRows"}, [](Text text) {
        return !text.isReadOnly() && text.canChangeTableHeader();
    });
    m_editCoordinator->addTextCommands({"table.sort"}, [](Text text) {
        return !text.isReadOnly() && text.sortSubject().has_value();
    });
    m_editCoordinator->addTextCommands({"table.textToTable"}, [](Text text) {
        return !text.isReadOnly() && text.canConvertTextToTable();
    });
    explainTableCommands();
}

void MainWindow::explainTableCommands() {
    using Text = const editor::BookEditor&;
    for (const char* id : TABLE_COMMANDS) {
        explainInText(id, inTableOr(QString()));
    }
    // Selecting changes nothing: also in a read-only text
    for (const char* id : TABLE_SELECT_COMMANDS) {
        if (Command* command = commands().getCommand(id)) {
            command->disabledReason = [this, outside = inTableOr(QString())]() {
                const editor::BookEditor* text = textWithKeys();
                return text != nullptr ? outside(*text) : QString();
            };
        }
    }
    explainInText("table.insert",
                  [](Text text) { return text.isInTable() ? inTableReason() : QString(); });
    //: Why Table > Merge Cells is greyed out. In Polish: Zaznacz komórki do scalenia
    explainInText("table.mergeCells", inTableOr(tr("Select the cells to merge")));
    //: Why Table > Repeat Header Rows is greyed out in a row under the body's first one
    explainInText("table.headerRows", inTableOr(tr("The header rows are the first rows of the "
                                                   "table: put the cursor in them or in the "
                                                   "row under them")));
    explainInText("table.sort", [](Text text) { return text.sortRefusal(); });
    explainInText("table.textToTable", [](Text text) {
        return text.isInTable()
                   //: Why Table > Convert > Text to Table... is greyed out in a table
                   ? tr("The cursor is in a table: Table to Text... makes text of it")
                   //: Why Table > Convert > Text to Table... is greyed out for a selection
                   : tr("Only paragraphs of text become a table: the selection holds a table "
                        "or an object");
    });
}

void MainWindow::onTableCommand(editor::BookEditor& text, TableCommand command) {
    // The windows are those of the text's panel (the one in front, without one)
    EditorPanel* panel = panelOf(text);
    using Part = editor::BookEditor::TablePart;
    switch (command) {
    case TableCommand::InsertTable:
        if (panel != nullptr) {
            panel->showInsertTableDialog();
        }
        return;
    case TableCommand::InsertRowsAbove:
        text.insertTableRows(false);
        return;
    case TableCommand::InsertRowsBelow:
        text.insertTableRows(true);
        return;
    case TableCommand::InsertColumnsLeft:
        text.insertTableColumns(false);
        return;
    case TableCommand::InsertColumnsRight:
        text.insertTableColumns(true);
        return;
    case TableCommand::DeleteRows:
        text.deleteTableRows();
        return;
    case TableCommand::DeleteColumns:
        text.deleteTableColumns();
        return;
    case TableCommand::DeleteTable:
        text.deleteTable();
        return;
    case TableCommand::SelectCell:
        text.selectTablePart(Part::Cell);
        return;
    case TableCommand::SelectRow:
        text.selectTablePart(Part::Row);
        return;
    case TableCommand::SelectColumn:
        text.selectTablePart(Part::Column);
        return;
    case TableCommand::SelectTable:
        text.selectTablePart(Part::Table);
        return;
    case TableCommand::MergeCells:
        text.mergeTableCells();
        return;
    case TableCommand::DistributeRows:
        text.distributeTableRows();
        return;
    case TableCommand::DistributeColumns:
        text.distributeTableColumns();
        return;
    case TableCommand::HeaderRows:
        text.setTableHeader(!text.isTableHeader());
        return;
    case TableCommand::Caption:
        if (const std::optional<int> table = text.captionTargetTable()) {
            m_captionCoordinator->editTableCaption(text, *table);
        }
        return;
    case TableCommand::SplitCells:
    case TableCommand::Sort:
    case TableCommand::TextToTable:
    case TableCommand::TableToText:
    case TableCommand::Properties:
        break;
    }
    if (panel == nullptr || panel->getBookEditor() != &text) {
        return;
    }
    switch (command) {
    case TableCommand::SplitCells:
        panel->showSplitCellsDialog();
        break;
    case TableCommand::Sort:
        panel->showSortDialog();
        break;
    case TableCommand::TextToTable:
        panel->showTextToTableDialog();
        break;
    case TableCommand::TableToText:
        panel->showTableToTextDialog();
        break;
    case TableCommand::Properties:
        panel->showTablePropertiesDialog();
        break;
    default:
        break;
    }
}

} // namespace kalahari::gui
