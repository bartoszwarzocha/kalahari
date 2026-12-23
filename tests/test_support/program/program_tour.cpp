// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_tour.cpp
/// @brief The writer at work in the program

#include "kalahari_tests/program/program_tour.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/window_openers.h"
#include "kalahari_tests/program/window_watch.h"

#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/dialogs/message_dialog.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QKeySequence>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <functional>

namespace kalahari::test {

namespace {

/// The characters of each text shown around the place where two texts part
constexpr qsizetype AROUND = 40;

/// The button of @p window with text @p text clicked, when its access key pressed it: such a
/// button is down for a moment and clicks after it (QAbstractButton::animateClick()), and
/// the writer waits for what it does
void clickedAfterKey(const QWidget& window, const QString& text) {
    const QList<QAbstractButton*> buttons = window.findChildren<QAbstractButton*>();
    const auto down = std::ranges::find_if(buttons, [&text](const QAbstractButton* button) {
        return button->isDown() && button->text() == text;
    });
    if (down == buttons.cend()) {
        return;
    }
    const QPointer<QAbstractButton> button(*down);
    INFO("The button " << text.toStdString() << " clicks after its access key");
    REQUIRE(waitUntil([&button] { return button.isNull() || !button->isDown(); }));
}

/// Where text @p actual parts from text @p expected, with the text of each around it
QString partingOf(const QString& expected, const QString& actual) {
    const qsizetype at = std::ranges::mismatch(expected, actual).in1 - expected.cbegin();
    const qsizetype from = std::max<qsizetype>(0, at - AROUND);
    return QStringLiteral("at %1: %2 | against | %3")
        .arg(at)
        .arg(expected.mid(from, 2 * AROUND), actual.mid(from, 2 * AROUND));
}

}  // namespace

ProgramTour::ProgramTour(const QString& suite)
    : m_findings(suite, m_look.name()),
      m_watch([this](QWidget& window, const QStringList& /*way*/) { answer(window); }) {}

QList<ShownWindow> ProgramTour::run(const QString& step, const std::function<void()>& action,
                                    const Preparing& prepare) {
    m_prepare = prepare;
    const QList<ShownWindow> shown = m_watch.run(step, action);
    m_prepare = nullptr;
    m_findings.add(m_messages.take(step), step);
    return shown;
}

void ProgramTour::compare(const QString& check, QLatin1StringView window,
                          const QString& element, const QString& expected,
                          const QString& actual) {
    if (actual != expected) {
        note(check, window, element, partingOf(expected, actual));
    }
}

void ProgramTour::note(const QString& check, QLatin1StringView window, const QString& element,
                       const QString& detail) {
    m_findings.add(
        {Finding{.check = check, .window = QString(window), .element = element, .detail = detail}},
        element);
}

void ProgramTour::answer(QWidget& window) const {
    if (m_prepare) {
        m_prepare(window);
    }
    const auto* question = qobject_cast<gui::dialogs::MessageDialog*>(&window);
    if (question != nullptr && m_answer != Answer::Accept) {
        if (m_answer == Answer::Alternative) {
            click(question->alternativeButton());
        }
        return;
    }
    accept(window);
}

void ProgramTour::accept(QWidget& window) {
    if (const auto* own = qobject_cast<gui::dialogs::KalahariDialog*>(&window)) {
        click(own->acceptButton());
    }
}

ProgramTour::Preparing ProgramTour::choosingFile(const QString& path) {
    return [path](QWidget& window) {
        auto* files = qobject_cast<QFileDialog*>(&window);
        if (files == nullptr) {
            return;
        }
        // The path in the field of the name of the file, as the writer pastes it there (the
        // field has the keys, so QFileDialog::selectFile() leaves it as it is), then Open
        auto* name = files->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"));
        REQUIRE(name != nullptr);
        name->setText(QDir::toNativeSeparators(path));
        const auto* buttons = files->findChild<QDialogButtonBox*>();
        REQUIRE(buttons != nullptr);
        const QList<QAbstractButton*> all = buttons->buttons();
        const auto open = std::ranges::find_if(all, [buttons](QAbstractButton* button) {
            return buttons->buttonRole(button) == QDialogButtonBox::AcceptRole;
        });
        REQUIRE(open != all.cend());
        REQUIRE((*open)->isEnabled());
        (*open)->click();
    };
}

ProgramTour::Preparing ProgramTour::typing(const QString& keys) {
    return [keys](QWidget& /*window*/) { write(keys); };
}

ProgramTour::Preparing ProgramTour::pressing(const QStringList& texts) {
    return [texts](QWidget& window) {
        for (const QString& text : texts) {
            const QKeySequence key = QKeySequence::mnemonic(text);
            INFO("The access key of " << text.toStdString());
            REQUIRE_FALSE(key.isEmpty());
            press(key);
            clickedAfterKey(window, text);
        }
    };
}

ProgramTour::Preparing ProgramTour::choosing(const QStringList& path) {
    return [path](QWidget& window) {
        auto* menu = qobject_cast<QMenu*>(&window);
        INFO("The items " << path.join(QStringLiteral(" > ")).toStdString() << " in "
                          << classOf(window).toStdString());
        REQUIRE(menu != nullptr);
        REQUIRE(chooseIn(*menu, path).has_value());
    };
}

ProgramTour::Preparing ProgramTour::accepting() {
    return [](QWidget& window) { accept(window); };
}

void ProgramTour::click(QPushButton* button) {
    if (button != nullptr && button->isEnabled()) {
        button->click();
    }
}

}  // namespace kalahari::test
