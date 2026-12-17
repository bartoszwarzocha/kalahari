// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_views.cpp
/// @brief The views of a list of materials: how the tiles and the rows of the table paint the
///        materials, and the fields under the header of the table that filter its columns

#include "kalahari/gui/panels/detail/material_list_views.h"

#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/material_list_panel.h"
#include "kalahari/gui/utils/text_flags.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QLineEdit>
#include <QList>
#include <QModelIndex>
#include <QPainter>
#include <QPixmap>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QStyleOption>
#include <QStyleOptionFocusRect>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTextLine>
#include <QWidget>

#include <algorithm>
#include <functional>

namespace kalahari::gui {

namespace {

/// A card: the width of its tile, the stripe of its color there and the lines of In Short
/// there
constexpr int CARD_TILE_WIDTH = 180;
constexpr int CARD_STRIPE = 4;
constexpr int CARD_SUMMARY_LINES = 2;
/// The room around what a view without rows says
constexpr int EMPTY_TEXT_MARGIN = 16;
/// The room at the sides of the name of a group in the table
constexpr int HEADING_PADDING = 8;

/// @p view says @p text while it has no rows
void paintEmptyText(QAbstractItemView& view, const QString& text) {
    if (view.model() == nullptr || view.model()->rowCount() > 0 || text.isEmpty()) {
        return;
    }
    QPainter painter(view.viewport());
    painter.setPen(view.palette().color(QPalette::PlaceholderText));
    painter.drawText(view.viewport()->rect().adjusted(EMPTY_TEXT_MARGIN, EMPTY_TEXT_MARGIN,
                                                      -EMPTY_TEXT_MARGIN, -EMPTY_TEXT_MARGIN),
                     utils::textFlags(Qt::AlignHCenter | Qt::AlignTop, {Qt::TextWordWrap}), text);
}

/// The style of the view @p option paints in
const QStyle* styleOf(const QStyleOptionViewItem& option) {
    return option.widget != nullptr ? option.widget->style() : QApplication::style();
}

/// The arrow of the row of a volume of a series at @p left, as the arrows of the trees: open
/// unless the groups of the volume are @p collapsed
void paintBranch(QPainter* painter, const QStyleOptionViewItem& option, int left,
                 bool collapsed) {
    const int arrow = option.rect.height();
    QStyleOption branch;
    branch.rect = QRect(left + 4, option.rect.top(), arrow, arrow);
    branch.palette = option.palette;
    branch.state = QStyle::State_Children | QStyle::State_Item | QStyle::State_Enabled;
    if (!collapsed) {
        branch.state |= QStyle::State_Open;
    }
    styleOf(option)->drawPrimitive(QStyle::PE_IndicatorBranch, &branch, painter, option.widget);
}

/// The frame of the keys around the row of a volume chosen
void paintFocus(QPainter* painter, const QStyleOptionViewItem& option) {
    QStyleOptionFocusRect focus;
    focus.rect = option.rect;
    focus.palette = option.palette;
    focus.state = option.state;
    focus.backgroundColor = option.palette.color(QPalette::Highlight);
    styleOf(option)->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, painter, option.widget);
}

/// @p text in @p font in at most @p count lines of @p width, the last one cut short with "…"
QStringList linesOf(const QString& text, const QFont& font, int width, int count) {
    QStringList lines;
    QTextLayout layout(text, font);
    layout.beginLayout();
    int lastStart = 0;
    int next = 0;
    while (lines.size() < count) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(width);
        lastStart = line.textStart();
        next = lastStart + line.textLength();
        lines << text.mid(lastStart, line.textLength()).trimmed();
    }
    layout.endLayout();
    // The rest of the text in the last line, cut short
    if (!lines.isEmpty() && next < text.size()) {
        lines.last() = QFontMetrics(font).elidedText(text.mid(lastStart).simplified(),
                                                     Qt::ElideRight, width);
    }
    return lines;
}

}  // namespace

void material_list::ListTable::setEmptyText(const QString& text) {
    m_emptyText = text;
    viewport()->update();
}

void material_list::ListTable::paintEvent(QPaintEvent* event) {
    QTableView::paintEvent(event);
    paintEmptyText(*this, m_emptyText);
}

void material_list::ListTiles::setEmptyText(const QString& text) {
    m_emptyText = text;
    viewport()->update();
}

void material_list::ListTiles::paintEvent(QPaintEvent* event) {
    QListView::paintEvent(event);
    paintEmptyText(*this, m_emptyText);
}

QSize material_list::cardTileSize(const QFont& font) {
    QFont bold = font;
    bold.setBold(true);
    const int line = QFontMetrics(font).height();
    return {CARD_TILE_WIDTH, (2 * TILE_MARGIN) + TILE_PICTURE_HEIGHT + 4 +
                                 QFontMetrics(bold).height() + 2 + line + 2 +
                                 (CARD_SUMMARY_LINES * line)};
}

void material_list::TileDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                        const QModelIndex& index) const {
    QStyleOptionViewItem item = option;
    initStyleOption(&item, index);
    // The style marks only where the text of an item chosen would be: here the whole tile,
    // as its texts are in the colors of the choice
    item.state.setFlag(QStyle::State_Selected, false);
    styleOf(option)->drawPrimitive(QStyle::PE_PanelItemViewItem, &item, painter, option.widget);
    if ((option.state & QStyle::State_Selected) != 0) {
        painter->fillRect(option.rect, option.palette.brush(groupOf(option), QPalette::Highlight));
    }
    if (index.data(MaterialListPanel::CARD_ROLE).toBool()) {
        paintCard(painter, option, index);
        return;
    }

    const QRect area = option.rect.adjusted(TILE_MARGIN, TILE_MARGIN, -TILE_MARGIN,
                                            -TILE_MARGIN);
    const QRect pictureArea(area.left(), area.top(), area.width(), TILE_PICTURE_HEIGHT);
    const auto picture = index.data(MaterialListPanel::TILE_ROLE).value<QPixmap>();
    if (!picture.isNull()) {
        const QSize shown = picture.deviceIndependentSize().toSize();
        const QRect target(pictureArea.left() + ((pictureArea.width() - shown.width()) / 2),
                           pictureArea.top() + ((pictureArea.height() - shown.height()) / 2),
                           shown.width(), shown.height());
        painter->drawPixmap(target, picture);
    }

    const bool selected = (option.state & QStyle::State_Selected) != 0;
    const QPalette::ColorGroup group = groupOf(option);
    const QColor text = option.palette.color(
        group, selected ? QPalette::HighlightedText : QPalette::Text);
    QFont titleFont = option.font;
    titleFont.setBold(true);
    const QFontMetrics titleMetrics(titleFont);
    const QRect titleArea(area.left(), pictureArea.bottom() + 4, area.width(),
                          titleMetrics.height());
    painter->save();
    painter->setFont(titleFont);
    painter->setPen(text);
    painter->drawText(titleArea, Qt::AlignHCenter | Qt::AlignVCenter,
                      titleMetrics.elidedText(index.data(Qt::DisplayRole).toString(),
                                              Qt::ElideRight, titleArea.width()));
    const QFontMetrics detailMetrics(option.font);
    const QRect detailArea(area.left(), titleArea.bottom() + 2, area.width(),
                           detailMetrics.height());
    painter->setFont(option.font);
    painter->setPen(selected ? text : option.palette.color(group, QPalette::PlaceholderText));
    painter->drawText(detailArea, Qt::AlignHCenter | Qt::AlignVCenter,
                      detailMetrics.elidedText(
                          index.data(MaterialListPanel::DETAIL_ROLE).toString(),
                          Qt::ElideRight, detailArea.width()));
    painter->restore();
}

QSize material_list::TileDelegate::sizeHint(const QStyleOptionViewItem& option,
                                            const QModelIndex& index) const {
    if (index.data(MaterialListPanel::CARD_ROLE).toBool()) {
        return cardTileSize(option.font);
    }
    return {TILE_WIDTH, TILE_HEIGHT};
}

QPalette::ColorGroup material_list::TileDelegate::groupOf(const QStyleOptionViewItem& option) {
    if ((option.state & QStyle::State_Enabled) == 0) {
        return QPalette::Disabled;
    }
    return (option.state & QStyle::State_Active) != 0 ? QPalette::Active : QPalette::Inactive;
}

void material_list::TileDelegate::paintCard(QPainter* painter,
                                            const QStyleOptionViewItem& option,
                                            const QModelIndex& index) {
    const QRect area = option.rect.adjusted(TILE_MARGIN, TILE_MARGIN, -TILE_MARGIN,
                                            -TILE_MARGIN);
    const QRect pictureArea(area.left(), area.top(), area.width(), TILE_PICTURE_HEIGHT);
    painter->fillRect(pictureArea, option.palette.color(QPalette::AlternateBase));
    const auto portrait = index.data(MaterialListPanel::TILE_ROLE).value<QPixmap>();
    if (!portrait.isNull()) {
        const QSize shown = portrait.deviceIndependentSize().toSize();
        painter->drawPixmap(
            QRect(pictureArea.left() + ((pictureArea.width() - shown.width()) / 2),
                  pictureArea.top() + ((pictureArea.height() - shown.height()) / 2),
                  shown.width(), shown.height()),
            portrait);
    }
    if (const auto color = index.data(MaterialListPanel::COLOR_ROLE).value<QColor>();
        color.isValid()) {
        painter->fillRect(QRect(pictureArea.left(), pictureArea.top(), CARD_STRIPE,
                                pictureArea.height()),
                          color);
    }

    const bool selected = (option.state & QStyle::State_Selected) != 0;
    const QPalette::ColorGroup group = groupOf(option);
    const QColor text = option.palette.color(
        group, selected ? QPalette::HighlightedText : QPalette::Text);
    const QColor grey =
        selected ? text : option.palette.color(group, QPalette::PlaceholderText);
    QFont titleFont = option.font;
    titleFont.setBold(true);
    const QFontMetrics titleMetrics(titleFont);
    const QFontMetrics metrics(option.font);
    const int left = area.left() + CARD_STRIPE;
    const int width = area.width() - CARD_STRIPE;
    const QRect titleArea(left, pictureArea.bottom() + 4, width, titleMetrics.height());
    const QRect detailArea(left, titleArea.bottom() + 2, width, metrics.height());
    painter->save();
    painter->setFont(titleFont);
    painter->setPen(text);
    painter->drawText(titleArea, Qt::AlignLeft | Qt::AlignVCenter,
                      titleMetrics.elidedText(index.data(Qt::DisplayRole).toString(),
                                              Qt::ElideRight, width));
    painter->setFont(option.font);
    painter->setPen(grey);
    painter->drawText(detailArea, Qt::AlignLeft | Qt::AlignVCenter,
                      metrics.elidedText(index.data(MaterialListPanel::DETAIL_ROLE).toString(),
                                         Qt::ElideRight, width));
    int top = detailArea.bottom() + 2;
    for (const QString& line :
         linesOf(index.data(MaterialListPanel::SUMMARY_ROLE).toString(), option.font, width,
                 CARD_SUMMARY_LINES)) {
        painter->drawText(QRect(left, top, width, metrics.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, line);
        top += metrics.height();
    }
    painter->restore();
}

void material_list::TableDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                         const QModelIndex& index) const {
    const QString heading = index.data(MaterialListPanel::HEADING_ROLE).toString();
    if (heading.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    const auto* table = qobject_cast<const QTableView*>(option.widget);
    const int left = table != nullptr ? -table->horizontalHeader()->offset()
                                      : option.rect.left();
    const int width = table != nullptr ? table->horizontalHeader()->length()
                                       : option.rect.width();
    painter->save();
    painter->setClipRect(option.rect);
    // The row of a volume of a series: chosen with the keys, it shows it as the others do
    const QVariant collapsed = index.data(MaterialListPanel::COLLAPSED_ROLE);
    const bool volume = collapsed.isValid();
    const bool chosen = volume && option.state.testFlag(QStyle::State_Selected);
    painter->fillRect(option.rect, option.palette.color(chosen ? QPalette::Highlight
                                                               : QPalette::Button));
    QFont font = option.font;
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(option.palette.color(
        QPalette::Normal, chosen ? QPalette::HighlightedText : QPalette::ButtonText));
    // Its arrow, as the arrows of the trees; the groups of a volume a step to the right
    const int arrow = option.rect.height();
    const int indent = volume || index.data(MaterialListPanel::HEADING_LEVEL_ROLE).toInt() > 0
                           ? arrow + 4
                           : 0;
    if (volume) {
        paintBranch(painter, option, left, collapsed.toBool());
    }
    const QRect text(left + HEADING_PADDING + indent, option.rect.top(),
                     std::max(0, width - (2 * HEADING_PADDING) - indent), option.rect.height());
    painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(font).elidedText(heading, Qt::ElideRight, text.width()));
    if (chosen && option.state.testFlag(QStyle::State_HasFocus)) {
        paintFocus(painter, option);
    }
    painter->restore();
}

FilterHeader::FilterHeader(QWidget* parent) : QHeaderView(Qt::Horizontal, parent) {
    setSectionsClickable(true);
    setSectionsMovable(true);
    setSortIndicatorShown(true);
    setHighlightSections(false);
    setStretchLastSection(true);
    connect(this, &QHeaderView::sectionResized, this, [this]() { placeFields(); });
    connect(this, &QHeaderView::sectionMoved, this, [this]() { placeFields(); });
}

void FilterHeader::setColumns(const QList<MaterialColumn>& columns,
                              const std::function<void(const QString&, const QString&)>& changed) {
    qDeleteAll(m_fields);
    m_fields.clear();
    m_ids.clear();
    for (const MaterialColumn& column : columns) {
        auto* field = new QLineEdit(this);
        field->setObjectName(QStringLiteral("columnFilter_") + column.id);
        field->setClearButtonEnabled(true);
        //: The field under the header of a column that filters it. In Polish: filtr
        field->setPlaceholderText(MaterialList::tr("filter"));
        //: %1: the name of the column. In Polish: Filtr kolumny %1
        field->setAccessibleName(MaterialList::tr("Filter of column %1").arg(column.title));
        field->setEnabled(column.sortable);
        field->hide();
        const QString id = column.id;
        connect(field, &QLineEdit::textChanged, this,
                [changed, id](const QString& text) { changed(id, text); });
        m_fields << field;
        m_ids << column.id;
    }
    placeFields();
}

QLineEdit* FilterHeader::fieldOf(const QString& columnId) const {
    const qsizetype index = m_ids.indexOf(columnId);
    return index >= 0 ? m_fields.at(index) : nullptr;
}

void FilterHeader::setFieldsShown(bool shown) {
    if (m_shown == shown) {
        return;
    }
    m_shown = shown;
    updateGeometries();
    emit geometriesChanged();
    placeFields();
}

QSize FilterHeader::sizeHint() const {
    QSize size = QHeaderView::sizeHint();
    if (m_shown) {
        size.setHeight(size.height() + fieldHeight());
    }
    return size;
}

void FilterHeader::placeFields() {
    const int height = fieldHeight();
    for (int i = 0; i < m_fields.size(); ++i) {
        QLineEdit* field = m_fields.at(i);
        if (!m_shown || isSectionHidden(i)) {
            field->hide();
            continue;
        }
        field->setGeometry(sectionViewportPosition(i), this->height() - height,
                           sectionSize(i), height);
        field->show();
    }
}

void FilterHeader::updateGeometries() {
    setViewportMargins(0, 0, 0, m_shown ? fieldHeight() : 0);
    QHeaderView::updateGeometries();
    placeFields();
}

int FilterHeader::fieldHeight() const {
    return m_fields.isEmpty() ? QLineEdit().sizeHint().height()
                              : m_fields.constFirst()->sizeHint().height();
}

}  // namespace kalahari::gui
