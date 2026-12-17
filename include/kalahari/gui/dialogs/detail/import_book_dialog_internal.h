// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_internal.h
/// @brief What the source files of ImportBookDialog share (not part of its API): the parts its
///        tabs are built of, the roles and the columns of its lists, the choice in a list

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_IMPORT_BOOK_DIALOG_INTERNAL_H
#define KALAHARI_GUI_DIALOGS_DETAIL_IMPORT_BOOK_DIALOG_INTERNAL_H

#include <QList>
#include <QVariant>

class QComboBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QString;
class QTabWidget;
class QWidget;

namespace kalahari::gui::dialogs::import_book {

/// @brief The id of a format of a plugin in the list of the formats (PluginImportFormat::id)
constexpr int PLUGIN_ROLE = Qt::UserRole + 1;

/// @brief The column of the titles of the list of the texts
constexpr int TITLE_COLUMN = 0;
/// @brief The column of the kinds of the list of the texts
constexpr int KIND_COLUMN = 1;
/// @brief The column of the words of the list of the texts
constexpr int WORDS_COLUMN = 2;

/// @brief The id of the style of the dialogue in the packages of the program
inline constexpr const char* DIALOGUE_STYLE = "dialogue";

/// @brief Choose the item of @p box with data @p data in @p role; the first item when none has
/// it
void chooseData(QComboBox* box, const QVariant& data, int role = Qt::UserRole);

/// @brief A tab of @p tabs titled @p title: a grid of the labels and the fields
[[nodiscard]] QGridLayout* newTab(QTabWidget* tabs, const QString& title);

/// @brief The rows of the tab of @p grid start at its top
void endTab(QGridLayout* grid);

/// @brief The row @p row of a tab takes the height the window has beyond what its rows ask
/// for: the list in it gets as high as the tab; the label of the row stays level with its top
void stretchRow(QGridLayout* grid, int row);

/// @brief A button of the window that Enter does not press
[[nodiscard]] QPushButton* newButton(const QString& text, QWidget* parent);

/// @brief The label @p text of field @p buddy
[[nodiscard]] QLabel* newLabel(const QString& text, QWidget* buddy, QWidget* parent);

/// @brief A row of a field and the button(s) at its right, without margins; @p stretch: the
/// rest of the row empty
[[nodiscard]] QWidget* newLine(QWidget* parent, const QList<QWidget*>& widgets,
                               bool stretch = true);

}  // namespace kalahari::gui::dialogs::import_book

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_IMPORT_BOOK_DIALOG_INTERNAL_H
