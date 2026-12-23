// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file paragraph_style_menu.cpp
/// @brief Implementation of ParagraphStyleMenu

#include "kalahari/gui/paragraph_style_menu.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QAction>
#include <QActionGroup>
#include <QMenu>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <array>
#include <utility>

namespace kalahari::gui {

const std::array<StyleCommand, FIXED_STYLE_COMMANDS>& styleCommands() {
    static const std::array<StyleCommand, FIXED_STYLE_COMMANDS> commands = {{
        {.commandId = "format.style.heading1", .styleId = "heading_1"},
        {.commandId = "format.style.heading2", .styleId = "heading_2"},
        {.commandId = "format.style.heading3", .styleId = "heading_3"},
        {.commandId = "format.style.body", .styleId = editor::NORMAL_STYLE_ID},
        {.commandId = "format.style.quote", .styleId = "quote"},
        {.commandId = "format.style.dialogue", .styleId = "dialogue"},
        {.commandId = "format.style.code", .styleId = "code"},
    }};
    return commands;
}

namespace {

/// Whether a style has a fixed command
bool hasCommand(const QString& styleId) {
    const auto& commands = styleCommands();
    return std::any_of(commands.begin(), commands.end(), [&styleId](const StyleCommand& command) {
        return styleId == QLatin1String(command.styleId);
    });
}

}  // namespace

ParagraphStyleMenu::ParagraphStyleMenu(CommandRegistry& commands, QMenu* menu,
                                       EditorInFront editorInFront, QObject* parent)
    : QObject(parent),
      m_menu(menu),
      m_editorInFront(std::move(editorInFront)),
      m_group(new QActionGroup(this)),
      m_commands(commands) {
    // One style at a time: the menu shows the items as choices of one
    m_group->setExclusive(true);
    CommandRegistry& registry = m_commands;
    for (const StyleCommand& command : styleCommands()) {
        if (QAction* action = registry.getAction(QString::fromLatin1(command.commandId))) {
            m_group->addAction(action);
        }
    }
    if (m_menu != nullptr) {
        connect(m_menu, &QMenu::aboutToShow, this, &ParagraphStyleMenu::rebuild);
    }
}

void ParagraphStyleMenu::rebuild() {
    removeBookStyles();
    editor::BookEditor* text = editorInFront();
    if (m_menu == nullptr || text == nullptr) {
        return;
    }

    QList<const editor::ParagraphStyle*> styles;
    QStringList names;
    for (const editor::ParagraphStyle& style : text->paragraphStyles().styles()) {
        if (!hasCommand(style.id)) {
            styles.append(&style);
            names.append(style.name.isEmpty() ? style.id : style.name);
        }
    }
    if (styles.isEmpty()) {
        return;
    }

    QAction* before = bookStylesPlace();
    QSet<QChar> used = accessKeysIn(m_menu);
    const QStringList texts = withFreeAccessKeys(names, used);
    const QString current = text->currentParagraphStyle();
    const bool readOnly = text->isReadOnly();
    for (qsizetype index = 0; index < styles.size(); ++index) {
        const QString styleId = styles.at(index)->id;
        QAction* action = newStyleAction(styleId, texts.at(index), styleId == current, readOnly);
        m_menu->insertAction(before, action);
        m_bookStyles.append(action);
    }
}

editor::BookEditor* ParagraphStyleMenu::editorInFront() const {
    return m_editorInFront ? m_editorInFront() : nullptr;
}

void ParagraphStyleMenu::removeBookStyles() {
    for (QAction* action : std::as_const(m_bookStyles)) {
        m_group->removeAction(action);
        m_menu->removeAction(action);
        action->deleteLater();
    }
    m_bookStyles.clear();
}

QAction* ParagraphStyleMenu::bookStylesPlace() const {
    // After Code, before the line above Manage Styles...
    const QList<QAction*> items = m_menu->actions();
    QAction* code = m_commands.getAction(
        QString::fromLatin1(styleCommands().back().commandId));
    const qsizetype codePlace = items.indexOf(code);
    if (codePlace >= 0 && codePlace + 1 < items.size()) {
        return items.at(codePlace + 1);
    }
    return nullptr;
}

QAction* ParagraphStyleMenu::newStyleAction(const QString& styleId, const QString& text,
                                            bool checked, bool readOnly) {
    auto* action = new QAction(text, m_menu);
    action->setCheckable(true);
    action->setChecked(checked);
    // A chapter of a book open read-only: greyed out, saying why
    action->setEnabled(!readOnly);
    if (readOnly) {
        action->setToolTip(readOnlyReason());
        action->setStatusTip(readOnlyReason());
    }
    m_group->addAction(action);
    connect(action, &QAction::triggered, this, [this, styleId]() {
        if (editor::BookEditor* const inFront = editorInFront(); inFront != nullptr) {
            inFront->applyParagraphStyle(styleId);
        }
    });
    return action;
}

}  // namespace kalahari::gui
