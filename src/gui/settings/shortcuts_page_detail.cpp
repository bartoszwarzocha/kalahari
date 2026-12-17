// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page_detail.cpp
/// @brief Settings > Keyboard Shortcuts: under the list – the selected command or fixed
///        keys, the buttons that change the keys, and the messages about them

#include "kalahari/core/theme.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/settings/detail/shortcuts_page_internal.h"
#include "kalahari/gui/settings/shortcuts_page.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/widgets/flow_layout.h"
#include "kalahari/gui/widgets/shortcut_recorder.h"

#include <QAccessible>
#include <QAccessibleEvent>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMargins>
#include <QPoint>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>

namespace kalahari::gui {

using shortcuts_page::pathOf;

namespace {

constexpr int MESSAGE_SIDE_MARGIN = 8;  ///< Between the sides of a message and its text
constexpr int MESSAGE_END_MARGIN = 6;   ///< Above and under the text of a message
constexpr double MESSAGE_TINT = 0.12;   ///< How much of its color the message's background has

}  // namespace

void ShortcutsPage::createDetail() {
    auto* detail = new QGroupBox();
    detail->setObjectName(QStringLiteral("shortcutDetail"));
    m_detail = detail;
    auto* layout = new QVBoxLayout(detail);

    m_detailTitle = new QLabel();
    m_detailTitle->setObjectName(QStringLiteral("shortcutTitle"));
    m_detailTitle->setTextFormat(Qt::PlainText);
    m_detailTitle->setWordWrap(true);
    QFont titleFont = m_detailTitle->font();
    titleFont.setBold(true);
    m_detailTitle->setFont(titleFont);
    layout->addWidget(m_detailTitle);

    // The keys and the buttons that change them, beside the field or under it
    // (arrangeKeysRow)
    m_keysRow = new QGridLayout();
    m_keysRow->setColumnStretch(1, 1);
    m_keysLabel = new QLabel(tr("Shortcut:"));
    m_keysField = new ShortcutRecorder();
    m_keysField->setObjectName(QStringLiteral("shortcutKeys"));
    m_keysField->setReadOnly(true);
    // Shows the keys; Change... (or a click) records new ones into it
    m_keysField->setFocusPolicy(Qt::NoFocus);
    m_keysField->setAccessibleName(tr("Shortcut"));
    m_keysField->installEventFilter(this);
    m_changeButton = new QPushButton(tr("&Change..."));
    m_changeButton->setToolTip(tr("Press the new shortcut of the command"));
    m_removeButton = new QPushButton(tr("&Remove"));
    m_removeButton->setToolTip(tr("Leave the command without a shortcut"));
    m_restoreButton = new QPushButton(tr("Restore &Default"));
    m_restoreButton->setToolTip(tr("Give the command its default shortcut"));
    // In two lines where the page is narrower still
    m_keyButtons = new QWidget();
    auto* buttonsLayout = new FlowLayout(m_keyButtons);
    buttonsLayout->addWidget(m_changeButton);
    buttonsLayout->addWidget(m_removeButton);
    buttonsLayout->addWidget(m_restoreButton);
    m_keysRow->addWidget(m_keysLabel, 0, 0);
    m_keysRow->addWidget(m_keysField, 0, 1);
    m_keysRow->addWidget(m_keyButtons, 0, 2);
    layout->addLayout(m_keysRow);

    m_detailInfo = addNote(layout, QString());
    m_detailInfo->setObjectName(QStringLiteral("shortcutInfo"));
    m_detailInfo->setTextFormat(Qt::PlainText);

    // The message about the keys pressed, and the buttons that go on when it asks
    m_message = new QFrame();
    m_message->setObjectName(QStringLiteral("shortcutMessage"));
    auto* messageLayout = new QVBoxLayout(m_message);
    messageLayout->setContentsMargins(MESSAGE_SIDE_MARGIN, MESSAGE_END_MARGIN, MESSAGE_SIDE_MARGIN,
                                      MESSAGE_END_MARGIN);
    m_messageText = new QLabel();
    m_messageText->setObjectName(QStringLiteral("shortcutMessageText"));
    m_messageText->setTextFormat(Qt::RichText);
    m_messageText->setWordWrap(true);
    messageLayout->addWidget(m_messageText);
    auto* messageButtons = new QHBoxLayout();
    m_messageAcceptButton = new QPushButton();
    m_messageAcceptButton->setObjectName(QStringLiteral("shortcutMessageAccept"));
    m_messageCancelButton = new QPushButton(tr("Cancel"));
    m_messageCancelButton->setObjectName(QStringLiteral("shortcutMessageCancel"));
    // Esc on them closes the message, not the window
    m_messageAcceptButton->installEventFilter(this);
    m_messageCancelButton->installEventFilter(this);
    messageButtons->addWidget(m_messageAcceptButton);
    messageButtons->addWidget(m_messageCancelButton);
    messageButtons->addStretch();
    messageLayout->addLayout(messageButtons);
    m_message->hide();
    layout->addWidget(m_message);

    pageLayout()->addWidget(detail);
    // A new width may move the buttons of the keys
    detail->installEventFilter(this);

    connect(m_keysField, &ShortcutRecorder::recorded, this, &ShortcutsPage::assignKeys);
    connect(m_keysField, &ShortcutRecorder::recordingStopped, this, [this](bool escape) {
        showDetail();
        if (escape) {
            returnFocus();
        }
    });
    connect(m_changeButton, &QPushButton::clicked, this, [this]() { startChange(m_changeButton); });
    connect(m_removeButton, &QPushButton::clicked, this, [this]() { removeKeys(m_changeButton); });
    connect(m_restoreButton, &QPushButton::clicked, this, &ShortcutsPage::restoreDefault);
    connect(m_messageAcceptButton, &QPushButton::clicked, this, [this]() {
        // What the button does may show the next message
        const std::function<void()> accept = std::exchange(m_messageAccept, nullptr);
        if (accept) {
            accept();
        }
    });
    connect(m_messageCancelButton, &QPushButton::clicked, this, [this]() {
        hideMessage();
        returnFocus();
    });
}

void ShortcutsPage::arrangeKeysRow() {
    // The field as wide as the longest text it shows
    const int fieldWidth = shortcuts_page::lineEditWidth(m_keysField, m_widestKeys);
    const int spacing = std::max(m_keysRow->horizontalSpacing(), 0);
    const int besideWidth = m_keysLabel->sizeHint().width() + spacing + fieldWidth + spacing +
                            m_keyButtons->sizeHint().width();
    const QMargins margins = m_detail->layout()->contentsMargins();
    const int room = m_detail->contentsRect().width() - margins.left() - margins.right() -
                     scrollBarRoom();
    const bool under = room < besideWidth;
    if (under == m_keyButtonsUnder) {
        return;
    }
    m_keyButtonsUnder = under;
    m_keysRow->removeWidget(m_keyButtons);
    if (under) {
        m_keysRow->addWidget(m_keyButtons, 1, 1, Qt::AlignLeft);
    } else {
        m_keysRow->addWidget(m_keyButtons, 0, 2);
    }
}

// ============================================================================
// The selected command or fixed keys
// ============================================================================

void ShortcutsPage::showDetail() {
    const QTreeWidgetItem* item = m_list->currentItem();
    if (const Entry* entry = entryOf(item)) {
        showCommand(*entry);
        return;
    }

    // Fixed keys, a group or nothing: nothing to change
    m_keysField->setEnabled(false);
    m_changeButton->setEnabled(false);
    m_removeButton->setEnabled(false);
    m_restoreButton->setEnabled(false);

    const FixedKeyGroup* group = nullptr;
    const FixedKeys* fixed = fixedKeysOf(item, &group);
    if (fixed != nullptr) {
        m_detailTitle->setText(pathOf({group->title, fixed->label}));
        m_keysField->setText(fixed->keysText());
        m_keysField->setCursorPosition(0);
        m_keysField->setToolTip(fixed->keysText());
        m_detailInfo->setText(explanationOf(*group, fixed));
        return;
    }
    m_keysField->clear();
    m_keysField->setToolTip(QString());
    if (group != nullptr) {
        m_detailTitle->setText(group->title);
        m_detailInfo->setText(explanationOf(*group, nullptr));
    } else if (item != nullptr && shortcuts_page::kindOf(item) == shortcuts_page::ItemKind::Menu) {
        m_detailTitle->setText(item->text(0));
        m_detailInfo->setText(tr("Choose a command of the menu to see or change its shortcut."));
    } else {
        // The list says why nothing is shown
        m_detailTitle->clear();
        m_detailInfo->clear();
    }
}

void ShortcutsPage::showCommand(const Entry& entry) {
    const KeyboardShortcut keys = shortcutOf(entry.id);
    const KeyboardShortcut programKeys = defaultOf(entry.id);
    m_detailTitle->setText(pathOf({entry.menu, entry.label}));
    m_keysField->setEnabled(true);
    m_keysField->setToolTip(QString());
    m_changeButton->setEnabled(true);
    m_removeButton->setEnabled(!keys.isEmpty());
    m_restoreButton->setEnabled(keys != programKeys);
    if (!m_keysField->isRecording()) {
        m_keysField->setText(keys.isEmpty() ? tr("No shortcut")
                                            : ShortcutRules::shortcutText(keys));
        m_keysField->setCursorPosition(0);
    }

    QStringList info;
    if (!entry.available) {
        info.append(tr("The command is not available yet: its shortcut is reserved."));
    }
    if (programKeys.isEmpty()) {
        info.append(tr("Default: no shortcut."));
    } else if (const std::string owner = ownerOf(programKeys, entry.id); !owner.empty()) {
        info.append(tr("Default: %1 (now the shortcut of %2).")
                        .arg(ShortcutRules::shortcutText(programKeys), titleOf(owner)));
    } else {
        info.append(tr("Default: %1.").arg(ShortcutRules::shortcutText(programKeys)));
    }
    if (const QString note = entry.id == "file.exit" ? closeKeyNote() : QString();
        !note.isEmpty()) {
        info.append(note);
    }
    m_detailInfo->setText(info.join(QLatin1Char(' ')));
}

QString ShortcutsPage::closeKeyNote() const {
    switch (m_rules.platform()) {
    case ShortcutPlatform::Windows:
        return tr("Alt+F4 closes the window also without this shortcut: Windows does it.");
    case ShortcutPlatform::Linux:
        return tr("Alt+F4 closes the window also without this shortcut: the desktop does it.");
    case ShortcutPlatform::MacOS:
        break;
    }
    return {};
}

QString ShortcutsPage::explanationOf(const FixedKeyGroup& group, const FixedKeys* row) {
    if (group.local) {
        return tr("These keys work only while the list of the panel is active, so a command "
                  "may have them as well.");
    }
    if (group.system) {
        return row != nullptr
                   ? tr("A key of the system: the program does not get it or cannot change it.")
                   : tr("Keys of the system: the program does not get them or cannot change "
                        "them.");
    }
    return row != nullptr ? tr("A fixed key: it works as in other programs and cannot be changed.")
                          : tr("Fixed keys: they work as in other programs and cannot be changed.");
}

QString ShortcutsPage::changePrompt() {
    return tr("Press the new shortcut... (Esc – cancel)");
}

// ============================================================================
// Messages
// ============================================================================

void ShortcutsPage::showMessage(MessageKind kind, const QString& html, const QString& acceptText,
                                std::function<void()> accept) {
    m_messageKind = kind;
    m_messageAccept = std::move(accept);
    m_messageText->setText(html);
    const bool question = !acceptText.isEmpty();
    m_messageAcceptButton->setText(acceptText);
    m_messageAcceptButton->setVisible(question);
    m_messageCancelButton->setVisible(question);
    styleMessage();
    // The message takes the place of the note under the keys, which it is more important than
    m_detailInfo->hide();
    m_message->show();
    revealMessage();

    // Screen readers read it out
    m_message->setAccessibleName(QTextDocumentFragment::fromHtml(html).toPlainText());
    QAccessibleEvent alert(m_message, QAccessible::Alert);
    QAccessible::updateAccessibility(&alert);

    if (question) {
        m_messageAcceptButton->setFocus(Qt::OtherFocusReason);
    }
}

void ShortcutsPage::hideMessage() {
    m_message->hide();
    m_detailInfo->show();
    m_messageAccept = nullptr;
}

void ShortcutsPage::revealMessage() {
    // A page taller than a small screen scrolls: the message must not stay below the view.
    // The layouts settle first.
    QTimer::singleShot(0, this, [this]() {
        if (m_message->isHidden()) {
            return;
        }
        for (QWidget* parent = parentWidget(); parent != nullptr; parent = parent->parentWidget()) {
            auto* scrollArea = qobject_cast<QScrollArea*>(parent);
            if (scrollArea == nullptr || scrollArea->widget() == nullptr) {
                continue;
            }
            // Up or down only: the message starts at the left of the page. Its bottom, then
            // its top, which wins when it is taller than the view.
            const int left = scrollArea->horizontalScrollBar()->value();
            const int top = m_message->mapTo(scrollArea->widget(), QPoint(0, 0)).y();
            scrollArea->ensureVisible(left, top + m_message->height(), 0, 0);
            scrollArea->ensureVisible(left, top, 0, 0);
            return;
        }
    });
}

void ShortcutsPage::styleMessage() {
    const core::Theme& theme = core::ThemeManager::getInstance().getCurrentTheme();
    QColor background;
    QColor line;
    switch (m_messageKind) {
    case MessageKind::Information:
        line = theme.palette.highlight;
        background = core::mixedColor(theme.palette.base, line, MESSAGE_TINT);
        break;
    case MessageKind::Warning:
        line = theme.colors.infoBarBorder;
        background = theme.colors.infoBarBackground;
        break;
    case MessageKind::Error:
        line = theme.log.error;
        background = core::mixedColor(theme.palette.base, line, MESSAGE_TINT);
        break;
    }
    m_message->setStyleSheet(
        QStringLiteral("QFrame#shortcutMessage { background-color: %1; border: none; "
                       "border-left: 3px solid %2; border-radius: 2px; } "
                       "QLabel { background: transparent; color: %3; }")
            .arg(background.name(), line.name(), theme.palette.windowText.name()));
}

}  // namespace kalahari::gui
