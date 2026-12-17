// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_buttons.cpp
/// @brief The buttons of a card of the Spelling and Grammar panel: its suggestions, whose
///        words are never shortened, and its actions

#include "kalahari/gui/panels/detail/spelling_issue_buttons.h"

#include "kalahari/gui/panels/spelling_issue_card.h"
#include "kalahari/gui/utils/key_modifiers.h"

#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QSizePolicy>
#include <QString>
#include <QStringList>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>

namespace kalahari::gui {

namespace {

constexpr qreal DISABLED_OPACITY = 0.45;  ///< A greyed-out suggestion
constexpr qreal FRAME_RADIUS = 4.0;       ///< The rounded corners of a button
constexpr qreal KEYCAP_RADIUS = 3.0;      ///< The rounded corners of its number
constexpr int FOCUS_FRAME = 2;            ///< The frame of a button with the keys
constexpr qreal FOCUS_RADIUS = 3.0;       ///< Its rounded corners
constexpr int PRESSED_DARKER = 115;       ///< A pressed button (QColor::darker)
constexpr int HOVER_LIGHTER = 112;        ///< The first suggestion under the mouse
constexpr int HOVER_DARKER = 105;         ///< Another suggestion under the mouse
constexpr double KEYCAP_SCALE = 0.85;     ///< The number's font, of the button's
constexpr int KEYCAP_ROOM = 8;            ///< Beside the digit, in the frame of the number
constexpr int PADDING_Y = 3;              ///< Above and below the word

/// @brief The keys that move the selection: the cards' buttons leave them to the panel (a
///        button would move the keys to the next button)
bool isNavigationKey(const QKeyEvent* event) {
    if (utils::modifiersWithoutKeypad(*event) != Qt::NoModifier) {
        return false;
    }
    switch (event->key()) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        return true;
    default:
        return false;
    }
}

/// @brief A rectangle for a line of @p width pixels drawn on the pixels inside @p rect
QRectF inside(const QRect& rect, qreal width) {
    const qreal inset = width / 2;
    return QRectF(rect).adjusted(inset, inset, -inset, -inset);
}

}  // namespace

QStringList suggestionLines(const QString& suggestion, const QFont& font, int width) {
    QStringList lines;
    QTextLayout layout(suggestion, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(std::max(width, 1));
        lines.append(suggestion.mid(line.textStart(), line.textLength()));
    }
    layout.endLayout();
    return lines;
}

namespace spelling_card {

// =============================================================================
// SuggestionButton
// =============================================================================

SuggestionButton::SuggestionButton(QWidget* parent) : QAbstractButton(parent) {
    setObjectName(QStringLiteral("spellingSuggestion"));
    setAttribute(Qt::WA_Hover);
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);  // the lines of the word
    setSizePolicy(policy);
}

void SuggestionButton::setNumber(int number) {
    if (number != m_number) {
        m_number = number;
        updateGeometry();
        update();
    }
}

void SuggestionButton::setPrimary(bool primary) {
    if (primary != m_primary) {
        m_primary = primary;
        update();
    }
}

void SuggestionButton::setColors(const QColor& primary, const QColor& primaryText,
                                 const QColor& focus) {
    m_primaryColor = primary;
    m_primaryText = primaryText;
    m_focusColor = focus;
    update();
}

QSize SuggestionButton::sizeHint() const {
    return {besideWord() + wordWidth(), lineHeight() + (2 * PADDING_Y)};
}

QSize SuggestionButton::minimumSizeHint() const {
    const QFontMetrics metrics(boldFont());
    return {besideWord() + std::min(wordWidth(), metrics.horizontalAdvance(QStringLiteral("www"))),
            lineHeight() + (2 * PADDING_Y)};
}

int SuggestionButton::heightForWidth(int width) const {
    const auto lines = suggestionLines(text(), boldFont(), width - besideWord()).size();
    return (static_cast<int>(std::max<qsizetype>(lines, 1)) * lineHeight()) + (2 * PADDING_Y);
}

SuggestionButton::Look SuggestionButton::currentLook() const {
    const QPalette& colors = palette();
    Look look;
    if (m_primary) {
        const QColor fill =
            m_primaryColor.isValid() ? m_primaryColor : colors.color(QPalette::Highlight);
        const QColor text =
            m_primaryText.isValid() ? m_primaryText : colors.color(QPalette::HighlightedText);
        look = {.fill = fill,
                .border = fill,
                .text = text,
                .keycapFrame = text,
                .keycapFill = QBrush(Qt::NoBrush),
                .focusFrame = text};
    } else {
        look = {.fill = colors.color(QPalette::Button),
                .border = colors.color(QPalette::Mid),
                .text = colors.color(QPalette::ButtonText),
                .keycapFrame = colors.color(QPalette::Mid),
                .keycapFill = colors.brush(QPalette::Base),
                .focusFrame = m_focusColor.isValid() ? m_focusColor
                                                     : colors.color(QPalette::Highlight)};
    }
    if (isDown()) {
        look.fill = look.fill.darker(PRESSED_DARKER);
    } else if (underMouse() && isEnabled()) {
        look.fill = m_primary ? look.fill.lighter(HOVER_LIGHTER) : look.fill.darker(HOVER_DARKER);
    }
    return look;
}

void SuggestionButton::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled()) {
        painter.setOpacity(DISABLED_OPACITY);
    }
    const Look now = currentLook();
    painter.setPen(QPen(now.border, 1));
    painter.setBrush(now.fill);
    painter.drawRoundedRect(inside(rect(), 1), FRAME_RADIUS, FRAME_RADIUS);

    int x = paddingX();
    if (m_number > 0) {
        x += paintNumber(painter, x, now);
    }
    paintWord(painter, x, now.text);

    // The keys are on it (Tab): a frame inside its edge
    if (hasFocus()) {
        painter.setOpacity(1.0);
        painter.setPen(QPen(now.focusFrame, FOCUS_FRAME));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(FOCUS_FRAME, FOCUS_FRAME, -FOCUS_FRAME,
                                                        -FOCUS_FRAME),
                                FOCUS_RADIUS, FOCUS_RADIUS);
    }
}

int SuggestionButton::paintNumber(QPainter& painter, int x, const Look& look) const {
    const QSize cap = keycapSize();
    const QRect keycap(x, (height() - cap.height()) / 2, cap.width(), cap.height());
    painter.setPen(QPen(look.keycapFrame, 1));
    painter.setBrush(look.keycapFill);
    painter.drawRoundedRect(inside(keycap, 1), KEYCAP_RADIUS, KEYCAP_RADIUS);
    painter.setFont(keycapFont());
    painter.setPen(look.text);
    painter.drawText(keycap, Qt::AlignCenter, QString::number(m_number));
    return cap.width() + (paddingX() / 2);
}

void SuggestionButton::paintWord(QPainter& painter, int x, const QColor& color) const {
    const QFont bold = boldFont();
    painter.setFont(bold);
    painter.setPen(color);
    const QStringList lines = suggestionLines(text(), bold, width() - x - paddingX());
    const int ascent = QFontMetrics(bold).ascent();
    int y = (height() - (static_cast<int>(lines.size()) * lineHeight())) / 2;
    for (const QString& line : lines) {
        painter.drawText(QPoint(x, y + ascent), line);
        y += lineHeight();
    }
}

void SuggestionButton::keyPressEvent(QKeyEvent* event) {
    if (isNavigationKey(event)) {
        event->ignore();  // for the panel
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

QFont SuggestionButton::boldFont() const {
    QFont bold = font();
    bold.setBold(true);
    return bold;
}

QFont SuggestionButton::keycapFont() const {
    QFont small = font();
    small.setBold(true);
    if (small.pointSizeF() > 0) {
        small.setPointSizeF(small.pointSizeF() * KEYCAP_SCALE);
    }
    return small;
}

QSize SuggestionButton::keycapSize() const {
    const QFontMetrics metrics(keycapFont());
    const int height = metrics.height() + 2;
    return {std::max(height, metrics.horizontalAdvance(QStringLiteral("0")) + KEYCAP_ROOM), height};
}

int SuggestionButton::paddingX() const {
    return fontMetrics().averageCharWidth() + 3;
}

int SuggestionButton::lineHeight() const {
    return QFontMetrics(boldFont()).height();
}

int SuggestionButton::besideWord() const {
    int width = 2 * paddingX();
    if (m_number > 0) {
        width += keycapSize().width() + (paddingX() / 2);
    }
    return width;
}

int SuggestionButton::wordWidth() const {
    const QString word = text();
    if (word.isEmpty()) {
        return 0;
    }
    const QFontMetricsF metrics(boldFont());
    const qreal overhang = std::max<qreal>(0, -metrics.rightBearing(word.back()));
    return static_cast<int>(std::ceil(metrics.horizontalAdvance(word) + overhang)) + 1;
}

// =============================================================================
// ActionButton
// =============================================================================

ActionButton::ActionButton(QWidget* parent) : QPushButton(parent) {
    setObjectName(QStringLiteral("spellingAction"));
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void ActionButton::keyPressEvent(QKeyEvent* event) {
    if (isNavigationKey(event)) {
        event->ignore();
        return;
    }
    QPushButton::keyPressEvent(event);
}

}  // namespace spelling_card

}  // namespace kalahari::gui
