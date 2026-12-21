// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_dialog_common_parts.cpp
/// @brief The window of a style: the parts both variants have - the name, the base and next
/// style, the sentence of what the style is and the button that clears its settings

#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/dialogs/style_dialog.h"
#include "kalahari/gui/style_draft.h"
#include "kalahari/gui/widgets/wrapping_label.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace kalahari::gui::dialogs {

void StyleDialog::createNameFields(Common& parts, QWidget* page, QGridLayout* grid,
                                   bool sideBySide) {
    parts.name = new QLineEdit(page);
    parts.problem = new QLabel(page);
    parts.problem->setWordWrap(true);
    parts.problem->hide();
    parts.base = new QComboBox(page);
    parts.next = new QComboBox(page);
    //: In Polish: &Nazwa
    auto* nameLabel = new QLabel(tr("&Name"), page);
    //: The style a style is based on. In Polish: Na po&dstawie
    auto* baseLabel = new QLabel(tr("Based &on"), page);
    //: The style Enter starts after a paragraph of the style. In Polish: Następny &akapit
    auto* nextLabel = new QLabel(tr("Ne&xt paragraph"), page);
    nameLabel->setBuddy(parts.name);
    baseLabel->setBuddy(parts.base);
    nextLabel->setBuddy(parts.next);
    parts.next->setToolTip(tr("The style Enter starts at the end of a paragraph of this style"));

    if (m_draft.isFixed()) {
        parts.name->setEnabled(false);
        parts.base->setEnabled(false);
        //: In Polish: Nazwa stylu typu książki się nie zmienia; własny styl można nazwać
        //: dowolnie.
        parts.name->setToolTip(tr("A style of the book's type keeps its name; a style of the "
                                  "writer's own can have any name."));
    }

    if (sideBySide) {
        grid->addWidget(nameLabel, 0, 0);
        grid->addWidget(parts.name, 0, 1, 1, 3);
        grid->addWidget(parts.problem, 1, 1, 1, 3);
        grid->addWidget(baseLabel, 2, 0);
        grid->addWidget(parts.base, 2, 1);
        grid->addWidget(nextLabel, 2, 2);
        grid->addWidget(parts.next, 2, 3);
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(3, 1);
    } else {
        grid->addWidget(nameLabel, 0, 0);
        grid->addWidget(parts.name, 0, 1);
        grid->addWidget(parts.problem, 1, 1);
        grid->addWidget(baseLabel, 2, 0);
        grid->addWidget(parts.base, 2, 1);
        grid->addWidget(nextLabel, 3, 0);
        grid->addWidget(parts.next, 3, 1);
        grid->setColumnStretch(1, 1);
    }

    // The styles it can be based on: not itself, nor one based on it
    QStringList bases;
    QString emptyBase;
    if (m_draft.kind() == StyleDraft::Kind::Normal) {
        //: The base of the style Normal. In Polish: (brak – styl podstawowy)
        emptyBase = tr("(none – the base style)");
    } else if (m_draft.baseStyle().isEmpty()) {
        //: A style without a base style. In Polish: (brak)
        emptyBase = tr("(none)");
    }
    if (m_draft.kind() != StyleDraft::Kind::Normal && !m_draft.baseStyle().isEmpty()) {
        bases = m_draft.isFixed() ? QStringList{m_draft.baseStyle()}
                                  : editor::possibleBaseStyles(m_draft.styles(), m_draft.id());
    } else if (!m_draft.isFixed()) {
        bases = editor::possibleBaseStyles(m_draft.styles(), m_draft.id());
    }
    fillStyleBox(parts.base, bases, emptyBase);

    QStringList nexts;
    for (const editor::ParagraphStyle& style : m_draft.styles().styles()) {
        if (style.id != m_draft.id() || m_draft.id().isEmpty()) {
            nexts.append(style.id);
        }
    }
    //: The next paragraph in the same style. In Polish: (ten sam styl)
    fillStyleBox(parts.next, nexts, tr("(the same style)"));
}

QWidget* StyleDialog::createSummary(Common& parts, QWidget* page) {
    parts.summary = new WrappingLabel(QString(), page);
    parts.summary->setWordWrap(true);
    parts.summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    parts.reset = new QPushButton(page);
    parts.reset->setAutoDefault(false);
    if (m_draft.isFixed()) {
        //: In Polish: Przywróć &styl typu
        parts.reset->setText(tr("&Reset to the Type's Style"));
        //: In Polish: Styl znów taki jak w typie „%1”
        parts.reset->setToolTip(tr("The style as the type \"%1\" has it").arg(m_typeName));
    } else {
        //: In Polish: &Usuń własne ustawienia
        parts.reset->setText(tr("&Clear Own Settings"));
        //: In Polish: Wszystko jak w stylu bazowym
        parts.reset->setToolTip(tr("Everything as in the base style"));
    }
    return parts.summary;
}

void StyleDialog::fillStyleBox(QComboBox* box, const QStringList& ids, const QString& emptyText) {
    if (!emptyText.isEmpty()) {
        box->addItem(emptyText, QString());
    }
    for (const QString& id : ids) {
        const editor::ParagraphStyle* style = m_draft.styles().find(id);
        box->addItem(style != nullptr && !style->name.isEmpty() ? style->name : id, id);
    }
}

void StyleDialog::connectCommon(Common& parts) {
    connect(parts.name, &QLineEdit::textEdited, this, [this](const QString& name) {
        m_draft.setName(name);
        refresh();
    });
    connect(parts.base, &QComboBox::activated, this, [this, box = parts.base](int row) {
        m_draft.setBaseStyle(box->itemData(row).toString());
        refresh();
    });
    connect(parts.next, &QComboBox::activated, this, [this, box = parts.next](int row) {
        m_draft.setNextStyle(box->itemData(row).toString());
        refresh();
    });
    connect(parts.reset, &QPushButton::clicked, this, [this]() {
        m_draft.reset();
        refresh();
    });
    connect(parts.spellCheck, &QCheckBox::toggled, this,
            [this](bool on) { setValue(QStringLiteral("spellCheck"), on); });
}

}  // namespace kalahari::gui::dialogs
