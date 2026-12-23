// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file color_config_widget.cpp
/// @brief Implementation of ColorConfigWidget

#include "kalahari/gui/widgets/color_config_widget.h"

#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/dialogs/color_dialog.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

#include <optional>

namespace kalahari::gui {

namespace {

/// The room between the name and the controls, and between the controls, in pixels
constexpr int PART_SPACING = 8;

/// The least width of the name and of the color's code, and the size of the button that
/// shows the color, in pixels
constexpr int MIN_NAME_WIDTH = 100;
constexpr int MIN_CODE_WIDTH = 60;
constexpr int COLOR_BUTTON_SIZE = 24;

}  // namespace

ColorConfigWidget::ColorConfigWidget(const QString& label, QWidget* parent)
    : QWidget(parent)
    , m_color(Qt::black)
{
    // Create horizontal layout with 40/60 split for label/controls
    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(PART_SPACING);

    // Label (40% width via stretch factor 2)
    m_label = new QLabel(label, this);
    m_label->setMinimumWidth(MIN_NAME_WIDTH);
    // A long name goes on to the next line instead of being cut off on a narrow page
    m_label->setWordWrap(true);
    m_label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    layout->addWidget(m_label, 2);  // stretch factor 2 = 40%

    // Controls container (60% width via stretch factor 3)
    QHBoxLayout* controlsLayout = new QHBoxLayout();
    controlsLayout->setContentsMargins(0, 0, 0, 0);
    controlsLayout->setSpacing(PART_SPACING);

    // Color button - 24x24 with color as background
    m_colorButton = new QPushButton(this);
    m_colorButton->setFixedSize(COLOR_BUTTON_SIZE, COLOR_BUTTON_SIZE);
    m_colorButton->setCursor(Qt::PointingHandCursor);
    m_colorButton->setToolTip(tr("Click to select color"));
    m_colorButton->setAccessibleName(label);  // it shows the color only
    connect(m_colorButton, &QPushButton::clicked,
            this, &ColorConfigWidget::onColorButtonClicked);
    controlsLayout->addWidget(m_colorButton);

    // Hex label
    m_hexLabel = new QLabel(this);
    m_hexLabel->setMinimumWidth(MIN_CODE_WIDTH);
    m_hexLabel->setStyleSheet("font-family: monospace;");
    controlsLayout->addWidget(m_hexLabel);

    // Push controls to the left within the 60% area
    controlsLayout->addStretch();

    layout->addLayout(controlsLayout, 3);  // stretch factor 3 = 60%

    // Initialize display
    updateColorDisplay();
}

void ColorConfigWidget::setColor(const QColor& color) {
    if (m_color != color) {
        m_color = color;
        updateColorDisplay();
    }
}

QColor ColorConfigWidget::color() const {
    return m_color;
}

void ColorConfigWidget::onColorButtonClicked() {
    // The program's own color window, without alpha (standard RGB); its heading names the setting
    const std::optional<QColor> newColor =
        dialogs::ColorDialog::getColor(m_color, this, m_label->text());

    if (newColor && *newColor != m_color) {
        m_color = *newColor;
        updateColorDisplay();
        emit colorChanged(m_color);
    }
}

void ColorConfigWidget::updateColorDisplay() {
    // Update button background - use theme-aware border color
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();
    const QString buttonStyle = QString(
        "background-color: %1; "
        "border: 1px solid %2; "
        "border-radius: 2px;"
    ).arg(m_color.name()).arg(theme.palette.mid.name());
    m_colorButton->setStyleSheet(buttonStyle);

    // Update hex label
    m_hexLabel->setText(m_color.name().toUpper());
}

} // namespace kalahari::gui
