// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file card_fields_dialog_changes.cpp
/// @brief Card Fields: the changes of the fields of a kind - a field of the writer added,
/// changed or removed, a field moved, the values of a list, the fields of the book type back

#include "kalahari/gui/dialogs/card_fields_dialog.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_field_set.h"
#include "kalahari/gui/panels/card_parts.h"

#include <QTableWidget>

#include <algorithm>

namespace kalahari::gui::dialogs {

QStringList CardFieldsDialog::namesBut(int exceptIndex) const {
    QStringList names{tr("Name"), tr("In Short")};
    const KindFields* kind = current();
    if (kind == nullptr) {
        return names;
    }
    for (qsizetype i = 0; i < kind->fields.size(); ++i) {
        const core::BookCardField& field = kind->fields.at(i);
        if (i == exceptIndex) {
            continue;
        }
        if (field.isOwn()) {
            names << field.name;
        } else if (const core::CardField* ofKind = kind->kind.kind->field(field.id)) {
            names << ofKind->name.values.values();
        }
    }
    return names;
}

void CardFieldsDialog::addField() {
    KindFields* kind = current();
    if (kind == nullptr || m_readOnly) {
        return;
    }
    core::BookCardField field;
    field.onCard = true;
    CardFieldDialog dialog(kind->kind, field, namesBut(-1), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    field = dialog.field();
    field.id = core::card_fields::newOwnId(kind->fields, kind->taken);
    // Its id is not taken again in the window, also when it goes
    kind->taken << field.id;
    const int index = currentIndex();
    const int at = index >= 0 ? index + 1 : static_cast<int>(kind->fields.size());
    kind->fields.insert(at, field);
    fillTable();
    setCurrentField(field.id);
    // A list needs its values
    if (field.type == core::CardFieldType::Choice) {
        editChoices();
    }
}

void CardFieldsDialog::changeField() {
    KindFields* kind = current();
    const int index = currentIndex();
    if (kind == nullptr || index < 0 || m_readOnly || !kind->fields.at(index).isOwn()) {
        return;
    }
    CardFieldDialog dialog(kind->kind, kind->fields.at(index), namesBut(index), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    kind->fields[index] = dialog.field();
    fillTable();
    setCurrentField(kind->fields.at(index).id);
}

void CardFieldsDialog::removeField() {
    KindFields* kind = current();
    const int index = currentIndex();
    if (kind == nullptr || index < 0 || m_readOnly || !kind->fields.at(index).isOwn()) {
        return;
    }
    kind->fields.removeAt(index);
    fillTable();
}

void CardFieldsDialog::moveUp() {
    moveBy(-1);
}

void CardFieldsDialog::moveDown() {
    moveBy(1);
}

void CardFieldsDialog::moveBy(int by) {
    KindFields* kind = current();
    const int index = currentIndex();
    const int to = index + by;
    if (kind == nullptr || index < 0 || to < 0 || to >= kind->fields.size() || m_readOnly) {
        return;
    }
    kind->fields.move(index, to);
    const int column = std::max(m_table->currentColumn(), 0);
    fillTable();
    m_table->setCurrentCell(FIXED_ROWS + to, column);
}

void CardFieldsDialog::editChoices() {
    KindFields* kind = current();
    const int index = currentIndex();
    if (kind == nullptr || index < 0 || m_readOnly) {
        return;
    }
    core::BookCardField& field = kind->fields[index];
    if (!field.isOwn() || field.type != core::CardFieldType::Choice) {
        return;
    }
    CardChoicesDialog dialog(field.name, field.choices, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    field.choices = dialog.choices();
    const QString id = field.id;
    fillTable();
    setCurrentField(id);
}

void CardFieldsDialog::restoreTypeFields() {
    KindFields* kind = current();
    if (kind == nullptr || m_readOnly) {
        return;
    }
    kind->fields = core::card_fields::ofKind(*kind->kind.kind);
    fillTable();
}

}  // namespace kalahari::gui::dialogs
