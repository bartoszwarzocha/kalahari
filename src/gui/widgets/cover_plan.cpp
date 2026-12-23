// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cover_plan.cpp
/// @brief The plan of the cover: its parts on sheets with the materials in their places

#include "kalahari/gui/widgets/cover_plan.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/color_dialog.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/utils/key_modifiers.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMargins>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui {

namespace {

using core::CoverMaterial;
using core::CoverParts;

/// Lines of the text of a card at most; the rest is cut
constexpr int CARD_LINES = 6;

/// A card: the room around its text, and its border on the card in front or in focus
constexpr QMargins CARD_PADDING{8, 6, 8, 6};
constexpr double FOCUS_BORDER = 2.0;

/// The plan: the room around it and between its parts
constexpr int PLAN_SPACING = 8;

/// @brief A key without modifiers (but the keypad's)
bool isPlain(const QKeyEvent& key) {
    return utils::modifiersWithoutKeypad(key) == Qt::NoModifier;
}

/// @brief Enter or Return
bool isEnter(const QKeyEvent& key) {
    return key.key() == Qt::Key_Return || key.key() == Qt::Key_Enter;
}

/// @brief The key of the context menu, or Shift+F10
bool isMenuKey(const QKeyEvent& key) {
    return key.key() == Qt::Key_Menu ||
           (key.key() == Qt::Key_F10 && key.modifiers() == Qt::ShiftModifier);
}

/// @brief An arrow key
bool isArrow(const QKeyEvent& key) {
    return key.key() == Qt::Key_Up || key.key() == Qt::Key_Down || key.key() == Qt::Key_Left ||
           key.key() == Qt::Key_Right;
}

} // namespace

// =============================================================================
// A card
// =============================================================================

CoverPlanCard::CoverPlanCard(const CoverPlanItem& item, bool narrow, QWidget* parent,
                             const QString& remark)
    : QFrame(parent)
    , m_id(item.id)
    , m_rejected(item.state == QLatin1String(CoverMaterial::REJECTED)) {
    setObjectName(QStringLiteral("coverPlanCard"));
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(CARD_PADDING);
    layout->setSpacing(4);

    const QString shown = item.text.isEmpty() ? item.title : item.text;
    if (!item.picture.isEmpty() && item.text.isEmpty()) {
        auto* picture = new QLabel(this);
        const int side = narrow ? 32 : 96;
        const QImage image = readPicture(item.picture, item.rotation,
                                         QSize(side, side) * devicePixelRatioF());
        QPixmap pixmap = QPixmap::fromImage(image);
        pixmap.setDevicePixelRatio(devicePixelRatioF());
        picture->setPixmap(pixmap);
        layout->addWidget(picture);
    }
    auto* text = new QLabel(this);
    text->setObjectName(QStringLiteral("coverPlanText"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    text->setText(shown);
    QFont font = text->font();
    font.setStrikeOut(m_rejected);
    if (item.part == QLatin1String(CoverMaterial::TAGLINE) ||
        item.part == QLatin1String(CoverMaterial::OPINION)) {
        font.setItalic(true);
    }
    text->setFont(font);
    text->setMaximumHeight((text->fontMetrics().lineSpacing() * (narrow ? 3 : CARD_LINES)) + 2);
    text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(text);

    if (!narrow) {
        QString about = CoverNames::partName(item.part);
        if (!item.author.isEmpty()) {
            //: What a card on the plan of the cover is, with its author: %1 the kind, %2 the
            //: author. In Polish: %1 – %2
            about = CoverPlan::tr("%1 – %2").arg(about, item.author);
        }
        auto* meta = new QLabel(about, this);
        meta->setObjectName(QStringLiteral("coverPlanMeta"));
        meta->setWordWrap(true);
        meta->setForegroundRole(QPalette::PlaceholderText);
        layout->addWidget(meta);
        auto* state = new QLabel(CoverNames::shortStateName(item.state), this);
        state->setObjectName(QStringLiteral("coverPlanState"));
        QFont stateFont = state->font();
        stateFont.setBold(item.state == QLatin1String(CoverMaterial::CHOSEN));
        stateFont.setStrikeOut(m_rejected);
        state->setFont(stateFont);
        layout->addWidget(state);
    }
    if (!remark.isEmpty()) {
        //: Why a material of the cover waits under the plan: %1 the part turned off. In
        //: Polish: (%1)
        auto* note = new QLabel(CoverPlan::tr("(%1)").arg(remark), this);
        note->setObjectName(QStringLiteral("coverPlanRemark"));
        note->setWordWrap(true);
        QFont noteFont = note->font();
        noteFont.setItalic(true);
        note->setFont(noteFont);
        note->setForegroundRole(QPalette::PlaceholderText);
        layout->addWidget(note);
    }
    setToolTip(shown);
    QString name = QStringLiteral("%1: %2 (%3)").arg(CoverNames::partName(item.part), shown,
                                                     CoverNames::stateName(item.state));
    if (!remark.isEmpty()) {
        name += QStringLiteral(", ") + remark;
    }
    setAccessibleName(name);
}

void CoverPlanCard::setCurrent(bool current) {
    if (m_current != current) {
        m_current = current;
        update();
    }
}

void CoverPlanCard::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette& colors = palette();
    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 4, 4);
    painter.fillPath(shape, colors.color(QPalette::Base));
    QPen border(m_current || hasFocus() ? colors.color(QPalette::Highlight)
                                        : colors.color(QPalette::Mid));
    border.setWidthF(m_current || hasFocus() ? FOCUS_BORDER : 1.0);
    if (m_rejected) {
        border.setStyle(Qt::DashLine);
    }
    painter.setPen(border);
    painter.drawPath(shape);
}

void CoverPlanCard::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    emit clicked(m_id);
    QFrame::mousePressEvent(event);
}

void CoverPlanCard::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit doubleClicked(m_id);
    }
}

void CoverPlanCard::contextMenuEvent(QContextMenuEvent* event) {
    setFocus(Qt::MouseFocusReason);
    emit clicked(m_id);
    emit menuRequested(m_id, event->globalPos());
}

void CoverPlanCard::focusInEvent(QFocusEvent* event) {
    QFrame::focusInEvent(event);
    update();
}

// =============================================================================
// The plan
// =============================================================================

CoverPlan::CoverPlan(QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("coverPlan"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(PLAN_SPACING, PLAN_SPACING, PLAN_SPACING, PLAN_SPACING);
    layout->setSpacing(PLAN_SPACING);

    addOptions(layout);

    addSheetTabs(layout);

    addDesigns(layout);

    addSheet(layout);

    addEndpaperSheet(layout);

    m_unplacedLabel = new QLabel(this);
    m_unplacedLabel->setObjectName(QStringLiteral("coverPlanUnplacedLabel"));
    layout->addWidget(m_unplacedLabel);
    m_unplaced = new QWidget(this);
    m_unplaced->setObjectName(QStringLiteral("coverPlanUnplaced"));
    m_unplacedLayout = new FlowLayout(m_unplaced);
    m_unplacedLayout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_unplaced);
    //: Under the plan of the cover. In Polish: Miejsce zmienia pole „Miejsce na okładce” we
    //: Właściwościach albo na karcie materiału. Ilustracje referencyjne i notatki nie trafiają
    //: na okładkę, więc nie ma ich na planie.
    m_note = new QLabel(tr("The field \"Place on the cover\" in the Properties or on the card "
                           "of a material changes the place. Reference pictures and notes do "
                           "not go on the cover, so the plan does not show them."),
                        this);
    m_note->setWordWrap(true);
    m_note->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(m_note);

    connect(m_flaps, &QCheckBox::toggled, this,
            [this](bool on) { changePart(&CoverParts::flaps, on); });
    connect(m_jacket, &QCheckBox::toggled, this,
            [this](bool on) { changePart(&CoverParts::jacket, on); });
    connect(m_endpapers, &QCheckBox::toggled, this,
            [this](bool on) { changePart(&CoverParts::endpapers, on); });
    connect(m_rejected, &QCheckBox::toggled, this, [this]() { rebuild(); });
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (m_updating || index < 0) {
            return;
        }
        m_sheetShown = m_tabs->tabData(index).toString();
        m_designPicked = false;
        rebuild();
    });
    // Ctrl+Page Down and Ctrl+Page Up: the next and the previous sheet, as the tabs of the
    // Settings
    for (const auto& [keys, step] :
         {std::pair{QKeyCombination(Qt::ControlModifier, Qt::Key_PageDown), 1},
          std::pair{QKeyCombination(Qt::ControlModifier, Qt::Key_PageUp), -1}}) {
        auto* shortcut = new QShortcut(QKeySequence(keys), this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this, step = step]() {
            const QStringList shown = sheets();
            const qsizetype at = std::max<qsizetype>(0, shown.indexOf(m_sheetShown));
            const qsizetype count = shown.size();
            showSheet(shown.at((at + step + count) % count));
            m_tabs->setFocus(Qt::ShortcutFocusReason);
        });
    }
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            [this]() { rebuild(); });
    // The colors of a new pattern and of white paper come from the theme
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::editorColorsChanged, this,
            [this]() { updateEndpapers(); });
    rebuild();
}

void CoverPlan::setItems(const QList<CoverPlanItem>& items) {
    m_items = items;
    rebuild();
}

void CoverPlan::setCurrent(const QString& id) {
    m_current = id;
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it) {
        it.value()->setCurrent(it.key() == id);
    }
    for (QAbstractButton* button : m_designButtons->buttons()) {
        if (button->property("materialId").toString() == id) {
            const QSignalBlocker blocker(m_designButtons);
            button->setChecked(true);
        }
    }
    if (!id.isEmpty() && !m_currentEndpaper.isEmpty()) {
        m_currentEndpaper.clear();
        for (const EndpaperControls& controls : m_endpaperControls) {
            controls.spread->setCurrent(false);
        }
    }
}

void CoverPlan::focusCurrent() {
    if (m_sheetShown == QLatin1String(ENDPAPERS_SHEET)) {
        chooseEndpaper(m_currentEndpaper.isEmpty() ? QString::fromLatin1(FRONT_ENDPAPER)
                                                   : m_currentEndpaper,
                       true);
        return;
    }
    if (CoverPlanCard* card = m_cards.value(m_current)) {
        card->setFocus(Qt::OtherFocusReason);
        return;
    }
    for (QAbstractButton* button : m_designButtons->buttons()) {
        if (button->property("materialId").toString() == m_current) {
            button->setFocus(Qt::OtherFocusReason);
            return;
        }
    }
    for (const QList<CoverPlanCard*>& column : std::as_const(m_columns)) {
        if (!column.isEmpty()) {
            choose(column.constFirst()->id(), true);
            return;
        }
    }
    if (!m_designButtons->buttons().isEmpty()) {
        m_designButtons->buttons().constFirst()->setFocus(Qt::OtherFocusReason);
    } else {
        m_tabs->setFocus(Qt::OtherFocusReason);
    }
}

void CoverPlan::choose(const QString& id, bool focus) {
    setCurrent(id);
    if (focus) {
        if (CoverPlanCard* card = m_cards.value(id)) {
            card->setFocus(Qt::OtherFocusReason);
        }
    }
    emit currentChanged(id);
}

void CoverPlan::rebuild() {
    const bool focused = isAncestorOf(QApplication::focusWidget()) &&
                         qobject_cast<CoverPlanCard*>(QApplication::focusWidget()) != nullptr;
    if (!sheets().contains(m_sheetShown)) {
        m_sheetShown = QString::fromLatin1(COVER_SHEET);
    }
    rebuildTabs();
    const bool endpapers = m_sheetShown == QLatin1String(ENDPAPERS_SHEET);
    m_designs->setVisible(!endpapers);
    m_sheet->setVisible(!endpapers);
    m_endpaperSheet->setVisible(endpapers);
    m_note->setVisible(!endpapers);
    rebuildSheet();
    updateEndpapers();
    setCurrent(m_current);
    if (focused && !endpapers) {
        focusCurrent();
    }
}

CoverPlanCard* CoverPlan::neighbour(const CoverPlanCard* card, int key) const {
    int columnIndex = -1;
    int row = -1;
    for (int c = 0; c < m_columns.size() && columnIndex < 0; ++c) {
        const int found =
            static_cast<int>(m_columns.at(c).indexOf(const_cast<CoverPlanCard*>(card)));
        if (found >= 0) {
            columnIndex = c;
            row = found;
        }
    }
    if (columnIndex < 0) {
        return nullptr;
    }
    const QList<CoverPlanCard*>& column = m_columns.at(columnIndex);
    switch (key) {
    case Qt::Key_Up:
        return row > 0 ? column.at(row - 1) : nullptr;
    case Qt::Key_Down:
        return row + 1 < column.size() ? column.at(row + 1) : nullptr;
    case Qt::Key_Left:
        return sideNeighbour(columnIndex, row, -1);
    case Qt::Key_Right:
        return sideNeighbour(columnIndex, row, 1);
    default:
        return nullptr;
    }
}

CoverPlanCard* CoverPlan::sideNeighbour(int columnIndex, int row, int step) const {
    // The nearest column on that side with cards: its card in the same row, or its last
    for (int c = columnIndex + step; c >= 0 && c < m_columns.size(); c += step) {
        const QList<CoverPlanCard*>& next = m_columns.at(c);
        if (!next.isEmpty()) {
            return next.at(std::min(row, static_cast<int>(next.size()) - 1));
        }
    }
    return nullptr;
}

bool CoverPlan::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress && keyPressOn(watched, *static_cast<QKeyEvent*>(event))) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

bool CoverPlan::keyPressOn(QObject* watched, const QKeyEvent& key) {
    if (auto* card = qobject_cast<CoverPlanCard*>(watched)) {
        return cardKeyPress(card, key);
    }
    if (const auto* spread = qobject_cast<EndpaperSpread*>(watched)) {
        return spreadKeyPress(spread, key);
    }
    if (const auto* button = qobject_cast<QToolButton*>(watched)) {
        return buttonKeyPress(button, key);
    }
    return false;
}

bool CoverPlan::cardKeyPress(CoverPlanCard* card, const QKeyEvent& key) {
    const bool plain = isPlain(key);
    if (isEnter(key) && plain) {
        emit activated(card->id());
        return true;
    }
    if (isMenuKey(key)) {
        emit menuRequested(card->id(), card->mapToGlobal(card->rect().center()));
        return true;
    }
    if (!plain) {
        return false;
    }
    if (CoverPlanCard* next = neighbour(card, key.key())) {
        choose(next->id(), true);
        return true;
    }
    return isArrow(key);
}

bool CoverPlan::spreadKeyPress(const EndpaperSpread* spread, const QKeyEvent& key) {
    // The arrows go between the two spreads, Enter to the fill of the one with the keys
    if (!isPlain(key)) {
        return false;
    }
    if (isArrow(key)) {
        const bool forward = key.key() == Qt::Key_Down || key.key() == Qt::Key_Right;
        chooseEndpaper(QString::fromLatin1(forward ? BACK_ENDPAPER : FRONT_ENDPAPER), true);
        return true;
    }
    if (!isEnter(key)) {
        return false;
    }
    const QString side = spread == controlsOf(QString::fromLatin1(FRONT_ENDPAPER)).spread
                             ? QString::fromLatin1(FRONT_ENDPAPER)
                             : QString::fromLatin1(BACK_ENDPAPER);
    chooseEndpaper(side, false);
    QWidget* field = controlsOf(side).fill;
    if (!field->isEnabled() && controlsOf(side).same != nullptr) {
        field = controlsOf(side).same;
    }
    field->setFocus(Qt::OtherFocusReason);
    return true;
}

bool CoverPlan::buttonKeyPress(const QToolButton* button, const QKeyEvent& key) {
    const QString id = button->property("materialId").toString();
    if (id.isEmpty()) {
        return false;
    }
    if (isEnter(key) && isPlain(key)) {
        emit activated(id);
        return true;
    }
    if (isMenuKey(key)) {
        choose(id, false);
        emit menuRequested(id, button->mapToGlobal(button->rect().center()));
        return true;
    }
    return false;
}

void CoverPlan::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
        m_sheet->update();
        updateEndpapers();
    }
}

} // namespace kalahari::gui
