// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_model.cpp
/// @brief The rows of a list of materials: its materials in the columns of its kind, and in the
///        list of the cover a row that names each group

#include "kalahari/gui/panels/detail/material_list_model.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/material_list_panel.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QColor>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QLatin1String>
#include <QList>
#include <QLocale>
#include <QModelIndex>
#include <QPixmap>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVariant>

#include <algorithm>
#include <utility>

namespace kalahari::gui {

using material_list::CARD_ICON;
using material_list::THUMBNAIL_HEIGHT;
using material_list::THUMBNAIL_WIDTH;
using material_list::TILE_MARGIN;
using material_list::TILE_PICTURE_HEIGHT;
using material_list::TILE_WIDTH;

namespace {

/// What a column without a value shows
constexpr QStringView NONE = u"–";

/// The icon of a material without a picture on its tile
constexpr int TILE_ICON = 48;

/// Characters of a text from which its tooltip wraps it in lines
constexpr int LONG_TIP = 60;

/// The pixmap of picture @p path turned by @p rotation, at most @p size large; kept while the
/// file is the same
QPixmap thumbnailOf(const QString& path, int rotation, const QSize& size) {
    static QHash<QString, QPixmap> kept;
    const qreal ratio = qApp->devicePixelRatio();
    const QFileInfo info(path);
    const QString key = QStringLiteral("%1|%2|%3|%4x%5|%6")
                            .arg(path)
                            .arg(info.lastModified().toMSecsSinceEpoch())
                            .arg(rotation)
                            .arg(size.width())
                            .arg(size.height())
                            .arg(ratio);
    if (const auto found = kept.constFind(key); found != kept.constEnd()) {
        return *found;
    }
    const QImage image = readPicture(path, rotation, (QSizeF(size) * ratio).toSize());
    QPixmap pixmap = QPixmap::fromImage(image);
    pixmap.setDevicePixelRatio(ratio);
    kept.insert(key, pixmap);
    return pixmap;
}

/// The name of the group of @p row: of a part of the cover (in a series under the row that
/// names its volume); of the row that names a volume, the volume's
QString groupNameOf(const MaterialRow& row) {
    if (row.volumeHeading) {
        return row.volume;
    }
    return CoverNames::groupName(row.group);
}

/// Whether @p first and @p second are in one group of the list of the cover: of one part, and
/// of one volume of a series
bool sameGroup(const MaterialRow& first, const MaterialRow& second) {
    return first.group == second.group && first.volumeOrder == second.volumeOrder;
}

/// The rows that name the groups of @p rows in the list of the cover, each with its name and
/// its number of materials, in the order of the rows; in a series also a row that names each
/// volume (and the whole series) over its groups, which collapses and expands them (test of
/// 22.11: the volumes did not collapse)
QList<MaterialRow> headingsOf(const QList<MaterialRow>& rows) {
    QList<MaterialRow> headings;
    QList<int> counts;
    const auto count = [&headings, &counts](const MaterialRow& row, bool volume) {
        const auto same = std::ranges::find_if(
            std::as_const(headings), [&row, volume](const MaterialRow& heading) {
                return heading.volumeHeading == volume && material_list::isUnder(row, heading);
            });
        if (same != headings.cend()) {
            ++counts[same - headings.cbegin()];
            return;
        }
        MaterialRow heading;
        heading.group = volume ? QString() : row.group;
        heading.volume = row.volume;
        heading.volumeOrder = row.volumeOrder;
        heading.volumeHeading = volume;
        headings << heading;
        counts << 1;
    };
    for (const MaterialRow& row : rows) {
        count(row, false);
        if (!row.volume.isEmpty()) {
            count(row, true);
        }
    }
    for (qsizetype i = 0; i < headings.size(); ++i) {
        MaterialRow& heading = headings[i];
        //: The row that names a group of the list of the cover, or a volume of a series: %1
        //: its name, %2 its number of materials. In Polish: %1 · %2
        heading.heading = MaterialList::tr("%1 · %2").arg(groupNameOf(heading),
                                                          QLocale().toString(counts.at(i)));
    }
    return headings;
}

/// The font of @p row in column @p columnId: in the column of the state of a material of the
/// cover, chosen in bold, rejected struck out; none elsewhere and for a draft
QVariant fontOf(const MaterialRow& row, const QString& columnId) {
    if (columnId != QLatin1String(MaterialList::COVER_STATE) || row.state.isEmpty()) {
        return {};
    }
    QFont font;
    font.setBold(row.state == QLatin1String(core::CoverMaterial::CHOSEN));
    font.setStrikeOut(row.state == QLatin1String(core::CoverMaterial::REJECTED));
    return font;
}

/// A tooltip of @p text: a long one in lines
QString tipOf(const QString& text) {
    if (text.size() < LONG_TIP) {
        return text;
    }
    return QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped());
}

}  // namespace

bool material_list::isUnder(const MaterialRow& row, const MaterialRow& heading) {
    return heading.volumeHeading ? row.volumeOrder == heading.volumeOrder
                                 : sameGroup(row, heading);
}

void MaterialListModel::setContents(const QList<MaterialColumn>& columns,
                                    const QList<MaterialRow>& rows, bool leadIcon, bool groups) {
    beginResetModel();
    m_columns = columns;
    m_rows = rows;
    m_portraits.clear();
    m_materials = static_cast<int>(rows.size());
    // The list of the cover has a row that names each group of its rows
    if (groups) {
        m_rows << headingsOf(rows);
    }
    m_leadColumn = -1;
    // The icon of a material is beside its kind in All Materials, else beside its title;
    // the pictures have their thumbnails
    const auto indexOf = [this](const char* id) {
        for (int i = 0; i < m_columns.size(); ++i) {
            if (m_columns.at(i).id == QLatin1String(id)) {
                return i;
            }
        }
        return -1;
    };
    if (leadIcon) {
        m_leadColumn = indexOf(MaterialList::TYPE);
        if (m_leadColumn < 0) {
            m_leadColumn = indexOf(MaterialList::TITLE);
        }
    }
    m_titleColumn = indexOf(MaterialList::TITLE);
    endResetModel();
}

void MaterialListModel::refreshIcons() {
    m_portraits.clear();
    if (!m_rows.isEmpty() && !m_columns.isEmpty()) {
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1),
                         {Qt::DecorationRole});
    }
}

const MaterialRow* MaterialListModel::rowAt(int row) const {
    return row >= 0 && row < m_rows.size() ? &m_rows.at(row) : nullptr;
}

const MaterialRow* MaterialListModel::materialAt(int row) const {
    const MaterialRow* found = rowAt(row);
    return found != nullptr && found->heading.isEmpty() ? found : nullptr;
}

void MaterialListModel::setCollapsed(const QSet<int>& volumes) {
    if (volumes == m_collapsed) {
        return;
    }
    m_collapsed = volumes;
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_rows.at(row).volumeHeading) {
            emit dataChanged(index(row, 0), index(row, columnCount() - 1));
        }
    }
}

Qt::ItemFlags MaterialListModel::flags(const QModelIndex& index) const {
    const MaterialRow* row = index.isValid() ? rowAt(index.row()) : nullptr;
    // A row that names a volume of a series takes the keys, to collapse and expand it
    if (row != nullptr && row->volumeHeading) {
        return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    }
    // A row that names a group is no material: the keys and the mouse pass it by
    if (row != nullptr && !row->heading.isEmpty()) {
        return Qt::NoItemFlags;
    }
    // The fields of a card and its In Short are edited in the table
    const bool editable = row != nullptr && index.column() < m_columns.size() &&
                          m_columns.at(index.column()).editable;
    return QAbstractTableModel::flags(index) | (editable ? Qt::ItemIsEditable : Qt::NoItemFlags);
}

QString MaterialListModel::columnId(int column) const {
    return column >= 0 && column < m_columns.size() ? m_columns.at(column).id : QString();
}

int MaterialListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int MaterialListModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_columns.size());
}

QVariant MaterialListModel::headerData(int section, Qt::Orientation orientation,
                                       int role) const {
    if (orientation != Qt::Horizontal || section < 0 || section >= m_columns.size()) {
        return {};
    }
    const MaterialColumn& column = m_columns.at(section);
    if (role == Qt::DisplayRole) {
        return column.title;
    }
    if (role == Qt::ToolTipRole && column.sortable) {
        //: The tooltip of the header of a column of the list of materials: %1 its name.
        //: In Polish: Sortuj według: %1
        return MaterialList::tr("Sort by: %1").arg(column.title);
    }
    return {};
}

QVariant MaterialListModel::data(const QModelIndex& index, int role) const {
    const MaterialRow* row = index.isValid() ? rowAt(index.row()) : nullptr;
    if (row == nullptr || index.column() >= m_columns.size()) {
        return {};
    }
    return row->heading.isEmpty() ? materialData(*row, index.column(), role)
                                  : headingData(*row, role);
}

QVariant MaterialListModel::headingData(const MaterialRow& row, int role) const {
    const bool collapsed = m_collapsed.contains(row.volumeOrder);
    switch (role) {
    case MaterialListPanel::HEADING_ROLE:
        return row.heading;
    case MaterialListPanel::COLLAPSED_ROLE:
        return row.volumeHeading ? QVariant(collapsed) : QVariant();
    case MaterialListPanel::HEADING_LEVEL_ROLE:
        return row.volumeHeading || row.volume.isEmpty() ? 0 : 1;
    case Qt::AccessibleTextRole:
        if (row.volumeHeading) {
            return collapsed
                       //: The row of a volume of a series in a list of materials, for
                       //: a screen reader: %1 its name and number of materials. In
                       //: Polish: %1, zwinięty
                       ? MaterialList::tr("%1, collapsed").arg(row.heading)
                       //: In Polish: %1, rozwinięty
                       : MaterialList::tr("%1, expanded").arg(row.heading);
        }
        return row.heading;
    case Qt::ToolTipRole:
        if (row.volumeHeading) {
            //: The tooltip of the row of a volume of a series in a list of materials:
            //: %1 its name and number of materials. In Polish: %1<br>Kliknięcie,
            //: spacja albo strzałki w lewo i w prawo zwijają i rozwijają tom
            return MaterialList::tr("%1<br>A click, Space or the arrows Left and Right "
                                    "collapse and expand the volume")
                .arg(row.heading.toHtmlEscaped());
        }
        return row.heading;
    default:
        return {};
    }
}

QVariant MaterialListModel::materialData(const MaterialRow& row, int column, int role) const {
    switch (role) {
    case MaterialListPanel::STATE_ROLE:
        return row.state;
    case MaterialListPanel::ID_ROLE:
        return row.id;
    case MaterialListPanel::DETAIL_ROLE:
        return detailOf(row);
    case MaterialListPanel::TILE_ROLE:
        return tileOf(row);
    case MaterialListPanel::CARD_ROLE:
        return row.card;
    case MaterialListPanel::COLOR_ROLE:
        return row.color.isEmpty() ? QColor() : QColor(row.color);
    case MaterialListPanel::SUMMARY_ROLE:
        return row.summary;
    default:
        return cellData(row, column, role);
    }
}

QVariant MaterialListModel::cellData(const MaterialRow& row, int column, int role) const {
    const QString& id = m_columns.at(column).id;
    const bool thumbnail = id == QLatin1String(MaterialList::THUMBNAIL);
    const QString text = row.texts.value(id);
    switch (role) {
    case Qt::FontRole:
        return fontOf(row, id);
    case Qt::DisplayRole:
        if (thumbnail) {
            return {};
        }
        return text.isEmpty() && column != m_titleColumn ? NONE.toString() : text;
    case Qt::ToolTipRole:
        return text.isEmpty() ? QVariant() : QVariant(tipOf(text));
    case Qt::DecorationRole:
        return decorationOf(row, column, thumbnail);
    case Qt::AccessibleTextRole:
        return text.isEmpty() ? m_columns.at(column).title : text;
    case MaterialListPanel::SORT_ROLE:
        return row.order.contains(id) ? row.order.value(id) : QVariant(text);
    default:
        return {};
    }
}

QVariant MaterialListModel::decorationOf(const MaterialRow& row, int column,
                                         bool thumbnail) const {
    if (thumbnail && !row.picture.isEmpty()) {
        return thumbnailOf(row.picture, row.rotation, {THUMBNAIL_WIDTH, THUMBNAIL_HEIGHT});
    }
    if (column == m_leadColumn && row.card) {
        return portraitOf(row.id, CARD_ICON);
    }
    if (thumbnail || column == m_leadColumn) {
        return core::ArtProvider::getInstance().getIcon(row.iconId,
                                                        core::IconContext::TreeView);
    }
    return {};
}

QPixmap MaterialListModel::tileOf(const MaterialRow& row) const {
    if (row.card) {
        return portraitOf(row.id, TILE_PICTURE_HEIGHT);
    }
    if (row.picture.isEmpty()) {
        const QIcon icon = core::ArtProvider::getInstance().getIcon(
            row.iconId, core::IconContext::TreeView);
        return icon.pixmap(QSize(TILE_ICON, TILE_ICON), qApp->devicePixelRatio());
    }
    return thumbnailOf(row.picture, row.rotation,
                       {TILE_WIDTH - (2 * TILE_MARGIN), TILE_PICTURE_HEIGHT});
}

QPixmap MaterialListModel::portraitOf(const QString& cardId, int side) const {
    const QString key = cardId + u'|' + QString::number(side);
    if (const auto found = m_portraits.constFind(key); found != m_portraits.constEnd()) {
        return *found;
    }
    const QPixmap portrait = m_portraitOf ? m_portraitOf(cardId, side) : QPixmap();
    m_portraits.insert(key, portrait);
    return portrait;
}

QString MaterialListModel::detailOf(const MaterialRow& row) {
    QStringList parts;
    for (const char* id : {MaterialList::DOCUMENT_KIND, MaterialList::FORMAT,
                           MaterialList::DIMENSIONS, MaterialList::SIZE}) {
        const QString text = row.texts.value(QString::fromLatin1(id));
        if (!text.isEmpty()) {
            parts << text;
        }
    }
    return parts.isEmpty() ? row.texts.value(QString::fromLatin1(MaterialList::DETAILS))
                           : parts.join(QStringLiteral(" · "));
}

}  // namespace kalahari::gui
