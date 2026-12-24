// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file chapter_window.h
/// @brief For the tests of the book window: a window with a chapter of a new novel in front,
///        the keys in its text, until the test ends, and the windows its commands open

#ifndef KALAHARI_TESTS_GUI_CHAPTER_WINDOW_H
#define KALAHARI_TESTS_GUI_CHAPTER_WINDOW_H

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/test_support/built_in_book_types.h"
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/gui/command.h>
#include <kalahari/gui/command_registry.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/editor_panel.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDialog>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>
#include <memory>
#include <string>

namespace kalahari::test {

/// Why a test of the book window is skipped on a screen
inline constexpr const char* NEEDS_OFFSCREEN =
    "needs an active window without a window on screen: run with QT_QPA_PLATFORM=offscreen";

/// A book window with the chapter "The Storm" of a new novel in front, the keys in its text
class ChapterWindow {
public:
    /// Make the novel, open the chapter and give it the keys
    ChapterWindow() {
        core::ProjectManager::loadBookTypes({test::builtInBookTypes()});
        m_window = std::make_unique<gui::MainWindow>();
        m_window->show();
        m_window->activateWindow();
        REQUIRE(waitUntil([this] { return QApplication::activeWindow() == m_window.get(); }));
        core::ProjectManager& book = m_window->book();
        REQUIRE(book.createProject({.parentDir = m_folder.path(), .title = QStringLiteral("Rain"),
                                    .author = QStringLiteral("Author"),
                                    .language = QStringLiteral("en"), .createSubfolder = false,
                                    .typeId = QStringLiteral("kalahari.novel")}));
        m_chapter = book.addElement(book.chapterKindFor(core::BookPlace::Main),
                                    QStringLiteral("The Storm"), core::BookPlace::Main);
        REQUIRE_FALSE(m_chapter.isEmpty());
        m_window->openChapter(m_chapter, QStringLiteral("The Storm"));
        REQUIRE(m_window->getCurrentEditor() != nullptr);
        REQUIRE(text() != nullptr);
        giveKeys();
    }
    /// Close the book, without saving it
    ~ChapterWindow() { m_window->book().closeProject(false); }
    ChapterWindow(const ChapterWindow&) = delete;
    ChapterWindow& operator=(const ChapterWindow&) = delete;
    ChapterWindow(ChapterWindow&&) = delete;
    ChapterWindow& operator=(ChapterWindow&&) = delete;

    /// The book window
    [[nodiscard]] gui::MainWindow& window() const { return *m_window; }
    /// The text of the chapter
    [[nodiscard]] editor::BookEditor* text() const {
        return m_window->getCurrentEditor()->getBookEditor();
    }
    /// The id of the chapter
    [[nodiscard]] const QString& chapter() const { return m_chapter; }

    /// The keys back in the text of the chapter
    void giveKeys() const {
        m_window->activateWindow();
        text()->setFocus(Qt::OtherFocusReason);
        REQUIRE(waitUntil([this] { return QApplication::focusWidget() == text(); }));
    }

    /// Close the windows and the menus opened over the book window, the keys back in the text
    void closeOthers() const {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (widget != m_window.get() && widget->isVisible()) {
                widget->close();
            }
        }
        REQUIRE(waitUntil([] { return QApplication::activePopupWidget() == nullptr; }));
        giveKeys();
    }

    /// The tabs of the documents of the window, the chapter's among them
    [[nodiscard]] QTabWidget* tabs() const {
        for (QWidget* widget = m_window->getCurrentEditor(); widget != nullptr;
             widget = widget->parentWidget()) {
            if (auto* tabs = qobject_cast<QTabWidget*>(widget)) {
                return tabs;
            }
        }
        return nullptr;
    }

    /// The text of the chapter: @p paragraphs, as the writer wrote them
    void write(const QStringList& paragraphs) const {
        text()->replaceWithKml(kmlOf(paragraphs));
    }

    /// Run command @p id; whether it ran
    bool run(const char* id) const {
        return m_window->commands().executeCommand(id) == gui::CommandExecutionResult::Success;
    }

    /// Why command @p id is greyed out now, as its tooltip says it
    [[nodiscard]] std::string whyNot(const char* id) const {
        const gui::Command* command = m_window->commands().getCommand(id);
        REQUIRE(command != nullptr);
        REQUIRE(command->disabledReason);
        return command->disabledReason().toStdString();
    }

    /// Whether command @p id is enabled now
    [[nodiscard]] bool enabled(const char* id) const {
        const gui::Command* command = m_window->commands().getCommand(id);
        REQUIRE(command != nullptr);
        return !command->isEnabled || command->isEnabled();
    }

    /// Whether command @p id is checked now
    [[nodiscard]] bool checked(const char* id) const {
        const gui::Command* command = m_window->commands().getCommand(id);
        REQUIRE(command != nullptr);
        return command->isChecked && command->isChecked();
    }

    /// What the status bar says now
    [[nodiscard]] std::string status() const {
        return m_window->statusBar()->currentMessage().toStdString();
    }

private:
    // The summary of the writing session would ask when the book closes
    ChangedSetting<bool> m_noSummary{"stats.sessionSummary", false};
    QTemporaryDir m_folder;
    std::unique_ptr<gui::MainWindow> m_window;
    QString m_chapter;
};

/// Do @p open over @p window, closing each window it opens over the book window; the classes
/// of the windows it opened
inline QStringList closingWindows(const ChapterWindow& window, const std::function<void()>& open) {
    QStringList shown;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (modal == nullptr || modal->property("closedByTest").toBool()) {
            return;
        }
        modal->setProperty("closedByTest", true);
        shown << QString::fromLatin1(modal->metaObject()->className());
        QMetaObject::invokeMethod(modal, qobject_cast<QDialog*>(modal) != nullptr ? "reject" : "close",
                                  Qt::QueuedConnection);
    });
    timer.start();
    open();
    // A window opened with open() is still there
    REQUIRE(waitUntil([] { return QApplication::activeModalWidget() == nullptr; }, 5000));
    window.giveKeys();
    return shown;
}

/// Run command @p id of @p window, closing each window it opens over the book window; the
/// classes of the windows it opened
inline QStringList closingWindows(const ChapterWindow& window, const char* id) {
    return closingWindows(window, [&window, id]() { window.run(id); });
}

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_CHAPTER_WINDOW_H
