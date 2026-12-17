// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_columns.cpp
/// @brief The columns of the table of a list of materials: which are shown, in what order and
///        how wide

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"
#include "kalahari/gui/panels/detail/material_list_views.h"

#include <QAction>
#include <QLatin1String>
#include <QMenu>
#include <QPoint>
#include <QString>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// The first width of a column of the thumbnails over theirs, of the words of a quote, of a
/// column of words (a title, a text, an address...) and of the others
constexpr int THUMBNAIL_COLUMN_PADDING = 16;
constexpr int QUOTE_WIDTH = 360;
constexpr int WORDS_WIDTH = 220;
constexpr int COLUMN_WIDTH = 110;
/// A column narrower than this was squeezed by the header while it was hidden
constexpr int SQUEEZED_WIDTH = 20;

/// Width of a column at first, by its id; the others fit their header
int widthOf(const QString& id) {
    if (id == QLatin1String(MaterialList::THUMBNAIL)) {
        return material_list::THUMBNAIL_WIDTH + THUMBNAIL_COLUMN_PADDING;
    }
    if (id == QLatin1String(MaterialList::QUOTE)) {
        return QUOTE_WIDTH;
    }
    // The words of a material of the cover too
    if (id == QLatin1String(MaterialList::TITLE) || id == QLatin1String(MaterialList::LINKS) ||
        id == QLatin1String(MaterialList::COVER_TEXT) ||
        id == QLatin1String(MaterialList::DETAILS) ||
        id == QLatin1String(MaterialList::DESCRIPTION) ||
        id == QLatin1String(MaterialList::ADDRESS)) {
        return WORDS_WIDTH;
    }
    return COLUMN_WIDTH;
}

}  // namespace

void MaterialListPanel::showColumn(const QString& columnId, bool shown) {
    const int column = columnOf(columnId);
    if (column < 0 || m_header->isSectionHidden(column) == !shown) {
        return;
    }
    // One column stays
    if (!shown && shownColumns().size() <= 1) {
        return;
    }
    m_header->setSectionHidden(column, !shown);
    widenColumn(column);
    keepColumns();
    m_header->placeFields();
    applyFilters();
}

QStringList MaterialListPanel::shownColumns() const {
    QStringList shown;
    for (int visual = 0; visual < m_header->count(); ++visual) {
        const int logical = m_header->logicalIndex(visual);
        if (!m_header->isSectionHidden(logical)) {
            shown << m_model->columnId(logical);
        }
    }
    return shown;
}

void MaterialListPanel::applyColumns() {
    for (int column = 0; column < m_columns.size(); ++column) {
        m_header->resizeSection(column, widthOf(m_columns.at(column).id));
    }
    const QStringList shown = MaterialList::shownColumns(m_book, m_list);
    for (int column = 0; column < m_columns.size(); ++column) {
        m_header->setSectionHidden(column, !shown.contains(m_columns.at(column).id));
    }
    for (int place = 0; place < shown.size(); ++place) {
        const int logical = columnOf(shown.at(place));
        const int visual = m_header->visualIndex(logical);
        if (logical >= 0 && visual != place) {
            m_header->moveSection(visual, place);
        }
    }
    if (const int part = columnOf(MaterialList::partColumnOf(m_list));
        part >= 0 && MaterialList::groupsShown(m_list)) {
        m_header->setSectionHidden(part, true);
    }
    m_header->placeFields();
}

void MaterialListPanel::showColumnsMenu(const QPoint& globalPos) {
    QMenu menu(this);
    const QStringList shown = shownColumns();
    for (const MaterialColumn& column : m_columns) {
        if (!column.sortable) {
            continue;
        }
        QAction* action = menu.addAction(column.title);
        action->setCheckable(true);
        action->setChecked(shown.contains(column.id));
        // One column stays
        action->setEnabled(!action->isChecked() || shown.size() > 1);
        const QString id = column.id;
        connect(action, &QAction::toggled, this, [this, id](bool on) { showColumn(id, on); });
    }
    menu.addSeparator();
    //: A note at the end of the menu of the columns. In Polish: Aby zmienić kolejność,
    //: przeciągnij nagłówek kolumny.
    QAction* note = menu.addAction(MaterialList::tr("To change the order, drag the header of a "
                                                    "column."));
    note->setEnabled(false);
    menu.exec(globalPos);
}

void MaterialListPanel::keepColumns() {
    QStringList shown = shownColumns();
    // The column Kind, hidden by the groups, stays where the writer had it
    const QString part = MaterialList::partColumnOf(m_list);
    if (groupsApply() && !shown.contains(part)) {
        const QStringList before = MaterialList::shownColumns(m_book, m_list);
        if (const qsizetype at = before.indexOf(part); at >= 0) {
            shown.insert(std::min(at, shown.size()), part);
        }
    }
    MaterialList::setShownColumns(m_list, shown);
}

void MaterialListPanel::widenColumn(int column) {
    if (!m_header->isSectionHidden(column) && m_header->sectionSize(column) < SQUEEZED_WIDTH) {
        m_header->resizeSection(column, widthOf(m_model->columnId(column)));
    }
}

}  // namespace kalahari::gui
