// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cover_plan_sheets.cpp
/// @brief The plan of the cover: its sheets - the cover unfolded with its columns of cards, the
/// options and the tabs above it, the designs behind it

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/color_dialog.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <utility>

namespace kalahari::gui {

namespace {

using core::CoverMaterial;
using core::CoverParts;

/// Size of the picture of a design on its button
constexpr int DESIGN_ICON = 24;

/// The largest the picture of the design chosen is read for the plan behind the cards
constexpr int DESIGN_PICTURE = 1200;

/// How faint the design behind the front is, so that the cards are read
constexpr double DESIGN_OPACITY = 0.35;

/// The lines of the cloth of a hardback under its jacket
constexpr double CLOTH_ALPHA = 0.25;

/// The boxes of the parts of the cover: their frame's margins and the room between them
constexpr int PARTS_MARGIN_X = 8;
constexpr int PARTS_SPACING = 14;

/// The room between the designs above the plan
constexpr int DESIGNS_SPACING = 6;

/// The room between the boxes of the options above the plan
constexpr int OPTIONS_SPACING = 12;

/// The column of a place on the sheet: its margins and the room between its cards
constexpr int COLUMN_MARGIN = 8;
constexpr int COLUMN_SPACING = 6;

/// The margin of the place for the author bio on the back flap of the jacket
constexpr int BIO_PLACE_MARGIN = 6;

/// The width of the spine's column, and the most of a card without a place, in characters
constexpr int SPINE_CHARACTERS = 12;
constexpr int UNPLACED_CARD_CHARACTERS = 40;

/// The columns of the sheets from the left: the back flap, the back, the spine, the front and
/// the front flap
const std::array<const char*, 5> COVER_COLUMNS{CoverMaterial::BACK_FLAP, CoverMaterial::BACK,
                                               CoverMaterial::SPINE, CoverMaterial::FRONT,
                                               CoverMaterial::FRONT_FLAP};
const std::array<const char*, 5> JACKET_COLUMNS{
    CoverMaterial::JACKET_BACK_FLAP, CoverMaterial::JACKET_BACK, CoverMaterial::JACKET_SPINE,
    CoverMaterial::JACKET_FRONT, CoverMaterial::JACKET_FRONT_FLAP};

/// Whether @p place is a column of @p columns
bool isColumn(std::span<const char* const> columns, const QString& place) {
    return std::ranges::any_of(columns,
                       [&place](const char* column) { return place == QLatin1String(column); });
}

bool isSpine(const QString& place) {
    return place == QLatin1String(CoverMaterial::SPINE) ||
           place == QLatin1String(CoverMaterial::JACKET_SPINE);
}

bool isFlap(const QString& place) {
    return CoverMaterial::isCoverFlap(place) ||
           place == QLatin1String(CoverMaterial::JACKET_FRONT_FLAP) ||
           place == QLatin1String(CoverMaterial::JACKET_BACK_FLAP);
}

bool isFront(const QString& place) {
    return place == QLatin1String(CoverMaterial::FRONT) ||
           place == QLatin1String(CoverMaterial::JACKET_FRONT);
}

/// The share of the width of the sheet a column takes: the spine its own width, a flap less
/// than a board
constexpr int FLAP_STRETCH = 2;
constexpr int BOARD_STRETCH = 3;

/// The share of the width of the sheet of the column of @p place (FLAP_STRETCH...)
int columnStretch(const QString& place) {
    if (isSpine(place)) {
        return 0;
    }
    return isFlap(place) ? FLAP_STRETCH : BOARD_STRETCH;
}

/// Whether @p item shows on the plan: a material that goes on the cover; a rejected one only
/// with @p rejected
bool shownOnPlan(const CoverPlanItem& item, bool rejected) {
    return CoverMaterial::goesOnCover(item.part) &&
           (rejected || item.state != QLatin1String(CoverMaterial::REJECTED));
}

/// Whether @p item is a design: a picture of the whole cover or jacket
bool isDesign(const CoverPlanItem& item) {
    return item.part == QLatin1String(CoverMaterial::DESIGN);
}

/// Whether the place of @p item is a column of the cover or of the jacket
bool hasColumn(const CoverPlanItem& item) {
    return isColumn(COVER_COLUMNS, item.place) || isColumn(JACKET_COLUMNS, item.place);
}

/// Whether the place of @p item is one of a part of the cover @p parts turn off
bool onPartTurnedOff(const CoverPlanItem& item, const CoverParts& parts) {
    const bool known = hasColumn(item) || CoverMaterial::isWhole(item.place);
    return known && !CoverMaterial::isOn(item.place, parts);
}

/// Delete the items of @p layout and their widgets, at once
void deleteItems(QLayout* layout) {
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

/// The cover unfolded: the columns on a background, the design behind the front, the cloth of
/// a hardback under a jacket
class CoverSheet : public QWidget {
public:
    using QWidget::QWidget;

    void setPicture(const QImage& picture) {
        m_picture = picture;
        update();
    }

    void setFront(QWidget* front) {
        m_front = front;
        update();
    }

    void setCloth(bool cloth) {
        m_cloth = cloth;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.fillRect(rect(), palette().color(QPalette::AlternateBase));
        const QList<QWidget*> columns =
            findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
        if (m_cloth) {
            paintCloth(painter, columns);
        }
        if (m_front != nullptr && !m_picture.isNull()) {
            paintDesign(painter);
        }
        paintFolds(painter, columns);
    }

private:
    /// The cover of a hardback under its jacket: cloth, faint lines across its boards
    void paintCloth(QPainter& painter, const QList<QWidget*>& columns) const {
        QColor thread = palette().color(QPalette::Mid);
        thread.setAlphaF(CLOTH_ALPHA);
        painter.setPen(thread);
        for (const QWidget* column : columns) {
            if (!column->isVisible() || column->property("flap").toBool()) {
                continue;
            }
            const QRect board = column->geometry();
            for (int y = board.top() + 3; y < board.bottom(); y += 4) {
                painter.drawLine(board.left(), y, board.right(), y);
            }
        }
    }

    /// The design fills the front, cut to its shape, faint so that the cards are read
    void paintDesign(QPainter& painter) const {
        const QRect front = m_front->geometry();
        const QSize scaled = m_picture.size().scaled(front.size(), Qt::KeepAspectRatioByExpanding);
        const QRect target(front.center().x() - (scaled.width() / 2),
                           front.center().y() - (scaled.height() / 2), scaled.width(),
                           scaled.height());
        painter.save();
        painter.setClipRect(front);
        painter.setOpacity(DESIGN_OPACITY);
        painter.drawImage(target, m_picture);
        painter.restore();
    }

    /// The folds between the columns
    void paintFolds(QPainter& painter, const QList<QWidget*>& columns) const {
        QPen fold(palette().color(QPalette::Mid));
        fold.setStyle(Qt::DashLine);
        painter.setPen(fold);
        for (const QWidget* column : columns) {
            if (column->isVisible() && column->geometry().left() > 0) {
                painter.drawLine(column->geometry().left() - 1, 0, column->geometry().left() - 1,
                                 height());
            }
        }
    }

    QImage m_picture;
    QWidget* m_front = nullptr;
    bool m_cloth = false;
};

/// The column of @p place on the plan: its name above its cards
QWidget* newColumn(const QString& place, int count, const QString& length, QWidget* parent) {
    auto* column = new QWidget(parent);
    column->setObjectName(QStringLiteral("coverPlanColumn_") + place);
    column->setProperty("flap", isFlap(place));
    auto* layout = new QVBoxLayout(column);
    layout->setContentsMargins(COLUMN_MARGIN, COLUMN_MARGIN, COLUMN_MARGIN, COLUMN_MARGIN);
    layout->setSpacing(COLUMN_SPACING);
    auto* heading = new QLabel(column);
    heading->setObjectName(QStringLiteral("coverPlanHeading"));
    heading->setWordWrap(true);
    QString text = QStringLiteral("<b>%1</b>").arg(
        CoverNames::shortPlaceName(place).toUpper().toHtmlEscaped());
    if (count > 0) {
        text += QStringLiteral("<br><small>%1</small>").arg(
            (length.isEmpty() ? QLocale().toString(count)
                              : QStringLiteral("%1 · %2").arg(QLocale().toString(count), length))
                .toHtmlEscaped());
    } else {
        //: An empty place on the plan of the cover. In Polish: pusto
        text += QStringLiteral("<br><small>%1</small>").arg(CoverPlan::tr("empty").toHtmlEscaped());
    }
    heading->setText(text);
    layout->addWidget(heading);
    return column;
}

/// The design shown at first of @p designs: the first one chosen, else the first one; empty:
/// none
QString firstDesignOf(const QList<const CoverPlanItem*>& designs) {
    const auto chosen = std::ranges::find_if(designs, [](const CoverPlanItem* design) {
        return design->state == QLatin1String(CoverMaterial::CHOSEN);
    });
    if (chosen != designs.end()) {
        return (*chosen)->id;
    }
    return designs.isEmpty() ? QString() : designs.constFirst()->id;
}

}  // namespace

void CoverPlan::addOptions(QVBoxLayout* layout) {
    // The parts of the cover of the book, and what the plan shows
    auto* options = new QWidget(this);
    auto* optionsLayout = new FlowLayout(options, OPTIONS_SPACING, 4);
    optionsLayout->setContentsMargins(0, 0, 0, 0);
    auto* partsFrame = new QFrame(options);
    partsFrame->setObjectName(QStringLiteral("coverPlanParts"));
    partsFrame->setFrameShape(QFrame::StyledPanel);
    auto* partsLayout = new QHBoxLayout(partsFrame);
    partsLayout->setContentsMargins(PARTS_MARGIN_X, 3, PARTS_MARGIN_X, 3);
    partsLayout->setSpacing(PARTS_SPACING);
    //: Before the boxes of the parts of the cover above its plan. In Polish: Części:
    auto* partsLabel = new QLabel(tr("Parts:"), partsFrame);
    partsLabel->setForegroundRole(QPalette::PlaceholderText);
    partsLayout->addWidget(partsLabel);
    //: A part of the cover of the book: the flaps of a paperback. Its access key differs from
    //: those of the menus. In Polish: Sk&rzydełka okładki
    m_flaps = new QCheckBox(tr("Cover flap&s"), partsFrame);
    m_flaps->setObjectName(QStringLiteral("coverPlanFlaps"));
    m_flaps->setChecked(true);
    //: A part of the cover of the book: the jacket of a hardback, always with its flaps. Its
    //: access key differs from those of the menus. In Polish: Obwol&uta
    m_jacket = new QCheckBox(tr("&Jacket"), partsFrame);
    m_jacket->setObjectName(QStringLiteral("coverPlanJacket"));
    //: A part of the cover of the book: the endpapers, at the front and at the back. Its
    //: access key differs from those of the menus. In Polish: Wykle&jki
    m_endpapers = new QCheckBox(tr("End&papers"), partsFrame);
    m_endpapers->setObjectName(QStringLiteral("coverPlanEndpapers"));
    partsLayout->addWidget(m_flaps);
    partsLayout->addWidget(m_jacket);
    partsLayout->addWidget(m_endpapers);
    //: Shows the materials rejected on the plan of the cover. In Polish: Pokaż odrzucone
    m_rejected = new QCheckBox(tr("Show rejected"), options);
    m_rejected->setObjectName(QStringLiteral("coverPlanRejected"));
    optionsLayout->addWidget(partsFrame);
    optionsLayout->addWidget(m_rejected);
    layout->addWidget(options);
}

void CoverPlan::addSheetTabs(QVBoxLayout* layout) {
    // The sheets of the parts on tabs
    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("coverPlanSheets"));
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(true);
    m_tabs->setUsesScrollButtons(true);
    //: The tabs of the sheets of the plan of the cover. In Polish: Arkusze planu
    m_tabs->setAccessibleName(tr("Sheets of the plan"));
    layout->addWidget(m_tabs);
}

void CoverPlan::addDesigns(QVBoxLayout* layout) {
    // The designs of the sheet, one of them behind it
    m_designs = new QWidget(this);
    m_designs->setObjectName(QStringLiteral("coverPlanDesigns"));
    auto* designsRow = new FlowLayout(m_designs, DESIGNS_SPACING, 4);
    designsRow->setContentsMargins(0, 0, 0, 0);
    m_designsLabel = new QLabel(m_designs);
    m_designsLabel->setForegroundRole(QPalette::PlaceholderText);
    //: Above the plan of the cover or of the jacket, without a design. In Polish: brak projektu
    m_noDesign = new QLabel(tr("no design"), m_designs);
    m_noDesign->setForegroundRole(QPalette::PlaceholderText);
    auto* designs = new QWidget(m_designs);
    m_designsLayout = new QHBoxLayout(designs);
    m_designsLayout->setContentsMargins(0, 0, 0, 0);
    m_designsLayout->setSpacing(4);
    m_designButtons = new QButtonGroup(this);
    m_designButtons->setExclusive(true);
    designsRow->addWidget(m_designsLabel);
    designsRow->addWidget(m_noDesign);
    designsRow->addWidget(designs);
    layout->addWidget(m_designs);
}

void CoverPlan::addSheet(QVBoxLayout* layout) {
    m_sheet = new CoverSheet(this);
    m_sheet->setObjectName(QStringLiteral("coverPlanSheet"));
    m_sheet->setAutoFillBackground(false);
    m_sheetLayout = new QHBoxLayout(m_sheet);
    m_sheetLayout->setContentsMargins(0, 0, 0, 0);
    m_sheetLayout->setSpacing(0);
    layout->addWidget(m_sheet, 1);
}

void CoverPlan::setParts(const core::CoverParts& parts) {
    m_parts = parts;
    {
        const QSignalBlocker flaps(m_flaps);
        const QSignalBlocker jacket(m_jacket);
        const QSignalBlocker endpapers(m_endpapers);
        m_flaps->setChecked(parts.flaps);
        m_jacket->setChecked(parts.jacket);
        m_endpapers->setChecked(parts.endpapers);
    }
    rebuild();
}

void CoverPlan::setPictures(const QList<CoverPlanPicture>& pictures) {
    if (pictures == m_pictures) {
        return;
    }
    m_pictures = pictures;
    m_pictureCache.clear();
    updateEndpapers();
}

void CoverPlan::setEditable(bool editable) {
    m_editable = editable;
    for (QCheckBox* box : {m_flaps, m_jacket, m_endpapers}) {
        box->setEnabled(editable);
    }
    updateEndpapers();
}

QStringList CoverPlan::sheets() const {
    QStringList shown{QString::fromLatin1(COVER_SHEET)};
    if (m_parts.jacket) {
        shown << QString::fromLatin1(JACKET_SHEET);
    }
    if (m_parts.endpapers) {
        shown << QString::fromLatin1(ENDPAPERS_SHEET);
    }
    return shown;
}

bool CoverPlan::showSheet(const QString& sheet) {
    if (!sheets().contains(sheet)) {
        return false;
    }
    if (m_sheetShown != sheet) {
        m_sheetShown = sheet;
        m_designPicked = false;
        rebuild();
    }
    return true;
}

void CoverPlan::changePart(bool core::CoverParts::*part, bool on) {
    if (m_parts.*part == on) {
        return;
    }
    m_parts.*part = on;
    // A part turned on shows its sheet
    if (on && part == &CoverParts::jacket) {
        m_sheetShown = QString::fromLatin1(JACKET_SHEET);
    } else if (on && part == &CoverParts::endpapers) {
        m_sheetShown = QString::fromLatin1(ENDPAPERS_SHEET);
    }
    m_designPicked = false;
    rebuild();
    if (part == &CoverParts::endpapers) {
        emit message(on
                         //: The status bar after the endpapers are turned on above the plan of
                         //: the cover. In Polish: Wyklejki włączone: arkusz „Wyklejki”
                         ? tr("Endpapers on: the sheet \"Endpapers\"")
                         //: The status bar after the endpapers are turned off. In Polish:
                         //: Wyklejki wyłączone; ich wypełnienie zostaje zapisane.
                         : tr("Endpapers off; their fills are kept."));
    } else {
        emit message(on
                         //: The status bar after a part of the cover is turned on above its
                         //: plan. In Polish: Część włączona; jej materiały wróciły na swoje
                         //: miejsca.
                         ? tr("The part is on; its materials are back in their places.")
                         //: The status bar after a part of the cover is turned off. In
                         //: Polish: Część wyłączona; jej materiały czekają pod planem.
                         : tr("The part is off; its materials wait under the plan."));
    }
    emit partsChanged(m_parts);
}

void CoverPlan::rebuildTabs() {
    const bool rejected = m_rejected->isChecked();
    const auto countOn = [this, rejected](const std::array<const char*, 5>& columns,
                                          bool flaps) {
        return std::count_if(m_items.cbegin(), m_items.cend(),
                             [&columns, flaps, rejected](const CoverPlanItem& item) {
                                 return CoverMaterial::goesOnCover(item.part) &&
                                        item.part != QLatin1String(CoverMaterial::DESIGN) &&
                                        (rejected || item.state !=
                                                         QLatin1String(CoverMaterial::REJECTED)) &&
                                        isColumn(columns, item.place) &&
                                        (flaps || !CoverMaterial::isCoverFlap(item.place));
                             });
    };
    m_updating = true;
    while (m_tabs->count() > 0) {
        m_tabs->removeTab(0);
    }
    core::ArtProvider& art = core::ArtProvider::getInstance();
    for (const QString& sheet : sheets()) {
        QString name;
        qsizetype count = 2;
        QString icon = QStringLiteral("cover.sheet");
        if (sheet == QLatin1String(COVER_SHEET)) {
            //: The tab of the sheet of the cover itself on its plan. In Polish: Okładka
            name = tr("Cover");
            count = countOn(COVER_COLUMNS, m_parts.flaps);
        } else if (sheet == QLatin1String(JACKET_SHEET)) {
            //: The tab of the sheet of the jacket on the plan of the cover. In Polish: Obwoluta
            name = tr("Jacket");
            count = countOn(JACKET_COLUMNS, true);
        } else {
            //: The tab of the sheet of the endpapers on the plan of the cover. In Polish:
            //: Wyklejki
            name = tr("Endpapers");
            icon = QStringLiteral("cover.endpapers");
        }
        //: A tab of the plan of the cover: %1 its sheet, %2 the materials on it (of the
        //: endpapers: the two of them). In Polish: %1 · %2
        const int index = m_tabs->addTab(art.getIcon(icon, core::IconContext::Menu),
                                         tr("%1 · %2").arg(name, QLocale().toString(count)));
        m_tabs->setTabData(index, sheet);
        if (sheet == m_sheetShown) {
            m_tabs->setCurrentIndex(index);
        }
    }
    m_updating = false;
}

void CoverPlan::rebuildDesigns(const QList<const CoverPlanItem*>& designs) {
    for (QAbstractButton* button : m_designButtons->buttons()) {
        m_designButtons->removeButton(button);
        button->deleteLater();
    }
    const bool jacket = m_sheetShown == QLatin1String(JACKET_SHEET);
    m_designsLabel->setText(jacket
                                //: Before the designs of the jacket above its sheet. In Polish:
                                //: Projekty obwoluty:
                                ? tr("Jacket designs:")
                                //: Before the designs of the cover above its sheet. In Polish:
                                //: Projekty okładki:
                                : tr("Cover designs:"));
    m_noDesign->setVisible(designs.isEmpty());
    const bool known = std::ranges::any_of(
        designs, [this](const CoverPlanItem* design) { return design->id == m_design; });
    if (!m_designPicked || !known) {
        m_designPicked = false;
        m_design = firstDesignOf(designs);
    }
    QImage picture;
    for (const CoverPlanItem* design : designs) {
        QToolButton* button = newDesignButton(*design);
        if (design->id != m_design) {
            continue;
        }
        button->setChecked(true);
        if (!design->picture.isEmpty()) {
            picture = readPicture(design->picture, design->rotation,
                                  QSize(DESIGN_PICTURE, DESIGN_PICTURE));
        }
    }
    static_cast<CoverSheet*>(m_sheet)->setPicture(picture);
}

QToolButton* CoverPlan::newDesignButton(const CoverPlanItem& design) {
    auto* button = new QToolButton(m_designsLayout->parentWidget());
    button->setObjectName(QStringLiteral("coverPlanDesign"));
    button->setCheckable(true);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setProperty("materialId", design.id);
    const bool chosen = design.state == QLatin1String(CoverMaterial::CHOSEN);
    button->setText(chosen ? QStringLiteral("★ ") + design.title : design.title);
    if (!design.picture.isEmpty()) {
        const QImage thumbnail = readPicture(design.picture, design.rotation,
                                             QSize(DESIGN_ICON, DESIGN_ICON) * devicePixelRatioF());
        QPixmap pixmap = QPixmap::fromImage(thumbnail);
        pixmap.setDevicePixelRatio(devicePixelRatioF());
        button->setIcon(QIcon(pixmap));
        button->setIconSize(QSize(DESIGN_ICON, DESIGN_ICON));
    } else {
        button->setIcon(
            core::ArtProvider::getInstance().getIcon(design.iconId, core::IconContext::Menu));
    }
    //: The button of a design above the plan of the cover. In Polish: Pokaż ten projekt
    //: za planem okładki (Enter otwiera jego kartę)
    button->setToolTip(tr("Show this design behind the plan of the cover (Enter opens its "
                          "card)"));
    button->installEventFilter(this);
    m_designButtons->addButton(button);
    m_designsLayout->addWidget(button);
    connect(button, &QToolButton::clicked, this, [this, id = design.id]() {
        m_design = id;
        m_designPicked = true;
        rebuild();
        choose(id, false);
    });
    return button;
}

void CoverPlan::rebuildSheet() {
    const bool rejected = m_rejected->isChecked();
    const bool jacket = m_sheetShown == QLatin1String(JACKET_SHEET);
    const bool endpapers = m_sheetShown == QLatin1String(ENDPAPERS_SHEET);
    rebuildDesigns(endpapers ? QList<const CoverPlanItem*>{} : sheetDesigns(jacket, rejected));

    // The columns, each with its cards; the cards without a place under the plan
    m_cards.clear();
    m_columnOf.clear();
    m_columns.clear();
    deleteItems(m_sheetLayout);
    deleteItems(m_unplacedLayout);
    auto* sheet = static_cast<CoverSheet*>(m_sheet);
    sheet->setFront(nullptr);
    sheet->setCloth(!jacket && m_parts.jacket);
    QList<CoverPlanCard*> unplaced;
    if (!endpapers) {
        for (const char* placeName : jacket ? JACKET_COLUMNS : COVER_COLUMNS) {
            const QString place = QString::fromLatin1(placeName);
            if (CoverMaterial::isOn(place, m_parts)) {
                addColumn(place, rejected);
            }
        }
        unplaced = addUnplacedCards(rejected);
    }
    m_columns << unplaced;
    //: The materials of the cover without a place, under its plan: %1 their number. In
    //: Polish: Bez miejsca na okładce · %1
    const QString unplacedText =
        tr("Without a place on the cover · %1").arg(QLocale().toString(unplaced.size()));
    m_unplacedLabel->setText(QStringLiteral("<b>%1</b>").arg(unplacedText.toHtmlEscaped()));
    m_unplacedLabel->setVisible(!unplaced.isEmpty());
    m_unplaced->setVisible(!unplaced.isEmpty());
}

QList<const CoverPlanItem*> CoverPlan::sheetDesigns(bool jacket, bool rejected) const {
    // The designs of the sheet: of the jacket on the jacket, any other above the cover
    QList<const CoverPlanItem*> designs;
    for (const CoverPlanItem& item : std::as_const(m_items)) {
        if (shownOnPlan(item, rejected) && isDesign(item) &&
            CoverMaterial::isJacketPlace(item.place) == jacket &&
            CoverMaterial::isOn(item.place, m_parts)) {
            designs << &item;
        }
    }
    return designs;
}

void CoverPlan::addColumn(const QString& place, bool rejected) {
    const bool words = CoverMaterial::countsWords();
    QList<const CoverPlanItem*> here;
    int length = 0;
    bool bio = false;
    for (const CoverPlanItem& item : std::as_const(m_items)) {
        if (shownOnPlan(item, rejected) && !isDesign(item) && item.place == place) {
            here << &item;
            length += CoverMaterial::lengthOf(item.text, words);
            bio = bio || item.part == QLatin1String(CoverMaterial::BIO);
        }
    }
    const bool spine = isSpine(place);
    QWidget* column =
        newColumn(place, static_cast<int>(here.size()),
                  length > 0 ? CoverNames::lengthText(length, words) : QString(), m_sheet);
    auto* columnLayout = static_cast<QVBoxLayout*>(column->layout());
    // The back flap of the jacket waits for a note about the author
    if (!bio && place == QLatin1String(CoverMaterial::JACKET_BACK_FLAP)) {
        columnLayout->addWidget(newBioPlace(column));
    }
    QList<CoverPlanCard*> cards;
    for (const CoverPlanItem* item : here) {
        auto* card = new CoverPlanCard(*item, spine, column);
        columnLayout->addWidget(card);
        keepCard(card, item->id);
        m_columnOf.insert(item->id, place);
        cards << card;
    }
    columnLayout->addStretch();
    if (spine) {
        column->setFixedWidth(fontMetrics().averageCharWidth() * SPINE_CHARACTERS);
    }
    m_sheetLayout->addWidget(column, columnStretch(place));
    if (isFront(place)) {
        static_cast<CoverSheet*>(m_sheet)->setFront(column);
    }
    m_columns << cards;
}

QList<CoverPlanCard*> CoverPlan::addUnplacedCards(bool rejected) {
    // Under the sheet: the materials without a place, or of a part turned off, which say so
    QList<CoverPlanCard*> unplaced;
    for (const CoverPlanItem& item : std::as_const(m_items)) {
        if (!shownOnPlan(item, rejected)) {
            continue;
        }
        const bool off = onPartTurnedOff(item, m_parts);
        if (!off && (isDesign(item) || hasColumn(item))) {
            continue;
        }
        auto* card = new CoverPlanCard(
            item, false, m_unplaced, off ? CoverNames::partOffText(item.place, m_parts) : QString());
        card->setMaximumWidth(fontMetrics().averageCharWidth() * UNPLACED_CARD_CHARACTERS);
        m_unplacedLayout->addWidget(card);
        keepCard(card, item.id);
        unplaced << card;
    }
    return unplaced;
}

void CoverPlan::keepCard(CoverPlanCard* card, const QString& id) {
    card->installEventFilter(this);
    connect(card, &CoverPlanCard::clicked, this, [this](const QString& chosen) {
        choose(chosen, false);
    });
    connect(card, &CoverPlanCard::doubleClicked, this, &CoverPlan::activated);
    connect(card, &CoverPlanCard::menuRequested, this, &CoverPlan::menuRequested);
    m_cards.insert(id, card);
}

QLabel* CoverPlan::newBioPlace(QWidget* column) {
    //: On the back flap of the jacket without a note about the author. In
    //: Polish: Miejsce na notkę biograficzną
    auto* place = new QLabel(tr("A place for the author bio"), column);
    place->setObjectName(QStringLiteral("coverPlanBioPlace"));
    place->setWordWrap(true);
    place->setFrameShape(QFrame::StyledPanel);
    place->setMargin(BIO_PLACE_MARGIN);
    place->setForegroundRole(QPalette::PlaceholderText);
    return place;
}

QImage CoverPlan::pictureOf(const QString& id, const QSize& size) const {
    if (const auto cached = m_pictureCache.constFind(id); cached != m_pictureCache.cend()) {
        return cached.value();
    }
    for (const CoverPlanPicture& picture : m_pictures) {
        if (picture.id == id) {
            const QImage image = readPicture(picture.picture, picture.rotation, size);
            m_pictureCache.insert(id, image);
            return image;
        }
    }
    return {};
}

QString CoverPlan::pictureTitleOf(const QString& id) const {
    for (const CoverPlanPicture& picture : m_pictures) {
        if (picture.id == id) {
            return picture.title;
        }
    }
    return {};
}

}  // namespace kalahari::gui
