// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rename_element_dialog.cpp
/// @brief Dialog for a new name of an element of the book in the Navigator

#include "kalahari/gui/dialogs/rename_element_dialog.h"

#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace kalahari::gui::dialogs {

RenameElementDialog::RenameElementDialog(const QString& currentName, const QString& iconId,
                                         QWidget* parent)
    : KalahariDialog(parent)
{
    setHeading(tr("Rename"), tr("Current name: %1").arg(currentName));
    setHeadingIcon(iconId);

    m_nameEdit = new QLineEdit(currentName, this);
    m_nameEdit->selectAll();
    addField(tr("New name"), m_nameEdit);
    contentLayout()->addStretch(1);
    connect(m_nameEdit, &QLineEdit::textChanged, this, &RenameElementDialog::updateAcceptButton);

    setAcceptText(tr("Rename"));
    updateAcceptButton();
    m_nameEdit->setFocus();
}

QString RenameElementDialog::name() const
{
    return m_nameEdit->text().trimmed();
}

void RenameElementDialog::updateAcceptButton()
{
    acceptButton()->setEnabled(!name().isEmpty());
}

} // namespace kalahari::gui::dialogs
