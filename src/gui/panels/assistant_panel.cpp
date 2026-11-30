// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file assistant_panel.cpp
/// @brief Assistant panel implementation

#include "kalahari/gui/panels/assistant_panel.h"

#include "kalahari/core/logger.h"
#include "kalahari/gui/widgets/wrapping_label.h"

#include <QLabel>
#include <QVBoxLayout>

namespace kalahari::gui {

AssistantPanel::AssistantPanel(QWidget* parent)
    : QWidget(parent)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("AssistantPanel constructor called");

    // Create layout
    QVBoxLayout* layout = new QVBoxLayout(this);

    // Create placeholder label; it wraps on a narrow panel
    m_placeholderLabel = new WrappingLabel(tr("Assistant Panel\n🦁\n(Placeholder - full implementation in Phase 2+)"), this);
    m_placeholderLabel->setAlignment(Qt::AlignCenter);
    m_placeholderLabel->setWordWrap(true);  // a narrow panel on a small screen
    layout->addWidget(m_placeholderLabel);

    setLayout(layout);

    logger.debug("AssistantPanel initialized");
}

} // namespace kalahari::gui
