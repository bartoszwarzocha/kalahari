// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_window.h
/// @brief For the tests of the commands of the documents: the main window's tabs and panels
/// with their coordinators, a book open until the test ends, and the windows the commands show

#ifndef KALAHARI_TESTS_GUI_DOCUMENT_WINDOW_H
#define KALAHARI_TESTS_GUI_DOCUMENT_WINDOW_H

#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/project_manager.h>
#include <kalahari/core/recent_books_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/statistics_collector.h>  // members of DocumentCoordinator
#include <kalahari/editor/style_resolver.h>
#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/dialogs/message_dialog.h>
#include <kalahari/gui/document_coordinator.h>
#include <kalahari/gui/navigator_coordinator.h>
#include <kalahari/gui/panels/dashboard_panel.h>
#include <kalahari/gui/panels/editor_panel.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/gui/panels/properties_panel.h>
#include <kalahari/gui/widgets/standalone_info_bar.h>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>

#include <cstdio>
#include <functional>

namespace kalahari::test {

/// @brief The dialog shown now, if any
inline QDialog* shownDialog() {
    if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
        return dialog;
    }
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        auto* dialog = qobject_cast<QDialog*>(widget);
        if (dialog && dialog->isVisible()) {
            return dialog;
        }
    }
    return nullptr;
}

/// @brief Write @p text in place of the text of @p panel, as the writer does: one edit, after
/// which the text differs from the saved text (EditorPanel::setText() loads a text, which is the
/// saved text then)
inline void write(gui::EditorPanel& panel, const QString& text) {
    panel.getBookEditor()->replaceWithKml(editor::ClipboardHandler::textToKml(text));
}

/// @brief The title and the texts of @p dialog, in one line
inline QString textsOf(const QDialog& dialog) {
    QStringList texts{dialog.windowTitle()};
    for (const QLabel* label : dialog.findChildren<QLabel*>()) {
        texts << label->text();
    }
    return texts.join(QLatin1Char(' '));
}

/// The ticks of 10 ms a test waits for the system to show a window before it answers the window
/// all the same, so that it never waits for ever
constexpr int SHOWN_TICKS = 200;

/// @brief Whether the system shows @p dialog on the screen
inline bool onScreen(const QDialog& dialog) {
    const QWindow* window = dialog.windowHandle();
    return window != nullptr && window->isExposed();
}

/// @brief The program's own window that saves a file, not the one of the system, until the
/// test ends: a test can choose the file in it on every system
class OwnFileDialogs {
public:
    OwnFileDialogs()
        : m_saved(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs)) {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    }
    ~OwnFileDialogs() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, m_saved); }
    OwnFileDialogs(const OwnFileDialogs&) = delete;
    OwnFileDialogs& operator=(const OwnFileDialogs&) = delete;

private:
    bool m_saved;
};

/// @brief Run @p command, accepting each dialog it shows with the button that does its job;
/// the title and the texts of each dialog go to @p said, one dialog a line
/// @return The number of dialogs the command showed
inline int accepting(const std::function<void()>& command, QStringList* said = nullptr) {
    int shown = 0;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown, said]() {
        QDialog* dialog = shownDialog();
        if (!dialog) {
            return;
        }
        ++shown;
        if (said) {
            said->append(textsOf(*dialog));
        }
        // The program's own dialogs answer with the button that does their job
        if (auto* own = qobject_cast<gui::dialogs::KalahariDialog*>(dialog)) {
            own->acceptButton()->click();
        } else {
            dialog->accept();
        }
    });
    timer.start();
    command();
    return shown;
}

/// @brief Run @p command, answering each window it shows once the system shows it: the
/// program's windows with the button of @p answer, the window that saves a file with the file
/// @p file, and its question whether to replace the file with Yes. The title and the texts of
/// each window go to @p said, one window a line.
/// @return The number of windows the command showed
inline int answering(const std::function<void()>& command,
                     gui::dialogs::MessageDialog::Answer answer, QStringList& said,
                     const QString& file = QString()) {
    using gui::dialogs::MessageDialog;
    int shown = 0;
    int waited = 0;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        QDialog* dialog = shownDialog();
        if (!dialog || dialog->property("handled").toBool()) {
            return;  // A window answered closes in its loop
        }
        if (!onScreen(*dialog) && ++waited < SHOWN_TICKS) {
            return;
        }
        waited = 0;
        dialog->setProperty("handled", true);
        ++shown;
        if (auto* files = qobject_cast<QFileDialog*>(dialog)) {
            said << files->windowTitle();
            if (auto* name = files->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))) {
                name->setText(file);
            } else {
                files->selectFile(file);
            }
            QMetaObject::invokeMethod(files, "accept", Qt::QueuedConnection);
            return;
        }
        QAbstractButton* button = nullptr;
        if (auto* question = qobject_cast<QMessageBox*>(dialog)) {
            said << question->text();
            button = question->button(QMessageBox::Yes);
        } else if (auto* message = qobject_cast<MessageDialog*>(dialog)) {
            said << textsOf(*message);
            button = answer == MessageDialog::Answer::Accept        ? message->acceptButton()
                     : answer == MessageDialog::Answer::Alternative ? message->alternativeButton()
                                                                    : message->cancelButton();
        } else {
            said << textsOf(*dialog);
        }
        if (button) {
            QMetaObject::invokeMethod(button, "click", Qt::QueuedConnection);
        } else {
            QMetaObject::invokeMethod(dialog, "reject", Qt::QueuedConnection);
        }
    });
    timer.start();
    command();
    return shown;
}

/// @brief Keeps the recent books of the test run as they were
class RecentBooks {
public:
    RecentBooks() : m_saved(core::RecentBooksManager::getInstance().getRecentFiles()) {}
    ~RecentBooks() {
        try {
            auto& recent = core::RecentBooksManager::getInstance();
            recent.clearRecentFiles();
            for (auto it = m_saved.crbegin(); it != m_saved.crend(); ++it) {
                recent.addRecentFile(*it);
            }
        } catch (...) {
            // A destructor may not throw: the later tests then find the books of this one
            std::fputs("RecentBooks: the recent books of the test run are lost\n", stderr);
        }
    }
    RecentBooks(const RecentBooks&) = delete;
    RecentBooks& operator=(const RecentBooks&) = delete;

private:
    QStringList m_saved;
};

/// @brief A new novel with a chapter of its own, open in ProjectManager until the test ends
struct OpenNovel {
    QTemporaryDir dir;
    core::ProjectManager& pm = test::book();
    QString chapterId;

    explicit OpenNovel(const QString& title) {
        REQUIRE(dir.isValid());
        core::ProjectManager::loadBookTypes(
            {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
        REQUIRE(pm.createProject({.parentDir = dir.path(), .title = title,
                                  .author = QStringLiteral("Author"),
                                  .language = QStringLiteral("en"), .createSubfolder = false,
                                  .typeId = QStringLiteral("kalahari.novel")}));
        chapterId = pm.addElement(pm.chapterKindFor(core::BookPlace::Main),
                                  QStringLiteral("The Storm"), core::BookPlace::Main);
        REQUIRE_FALSE(chapterId.isEmpty());
    }
    ~OpenNovel() {
        try {
            pm.closeProject(false);
        } catch (...) {
            // A destructor may not throw: the later tests then find this book open
            std::fputs("OpenNovel: the book of the test is still open\n", stderr);
        }
    }
    OpenNovel(const OpenNovel&) = delete;
    OpenNovel& operator=(const OpenNovel&) = delete;

    /// The file of the chapter, as it is on the disk
    [[nodiscard]] QByteArray chapterFile() const {
        const core::ProjectElement* chapter = pm.findElement(chapterId);
        REQUIRE(chapter != nullptr);
        QFile file(pm.filePathOf(*chapter));
        REQUIRE(file.open(QIODevice::ReadOnly));
        return file.readAll();
    }
};

/// @brief The main window's tabs and panels, with the commands of the documents
struct Window {
    // Not the window's own, as in test_dock_layout.cpp (QTBUG-137524)
    QStatusBar statusBar;
    QMainWindow window;
    QTabWidget* tabs = new QTabWidget(&window);
    gui::NavigatorPanel* navigatorPanel = new gui::NavigatorPanel(kalahari::test::book(), &window);
    gui::PropertiesPanel* properties = new gui::PropertiesPanel(kalahari::test::book(), &window);
    gui::DashboardPanel* dashboard = new gui::DashboardPanel(kalahari::test::commands(), &window);
    gui::StandaloneInfoBar* infoBar = new gui::StandaloneInfoBar(&window);
    gui::NavigatorCoordinator navigator{kalahari::test::book(),
                                        kalahari::test::commands(),
                                        navigatorPanel,
                                        properties,
                                        tabs,
                                        &statusBar,
                                        &window};
    gui::DocumentCoordinator documents{
        kalahari::test::book(),
        kalahari::test::commands(),
        {.mainWindow = &window,
         .centralTabs = tabs,
         .navigatorPanel = navigatorPanel,
         .navigatorCoordinator = &navigator,
         .standaloneInfoBar = infoBar,
         .statusBar = &statusBar},
        []() {},
        [this]() { return !documents.unsavedDocumentNames().isEmpty(); },
        &window};

    Window() { navigator.refreshNavigator(); }

    /// The editors close before the coordinators, as in the main window: an editor tells the
    /// statistics of the writing, which the coordinators keep, that it closes. These are also
    /// the editors of the tabs closed meanwhile, deleted later.
    ~Window() {
        for (gui::EditorPanel* editor : window.findChildren<gui::EditorPanel*>()) {
            delete editor;
        }
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    /// The editor of the tab with @p index
    [[nodiscard]] gui::EditorPanel* editor(int index) const {
        auto* editor = qobject_cast<gui::EditorPanel*>(tabs->widget(index));
        REQUIRE(editor != nullptr);
        return editor;
    }

    /// Open @p chapterId in a tab and write @p text in it
    void writeChapter(const QString& chapterId, const QString& text) {
        navigator.onElementSelected(chapterId, QStringLiteral("The Storm"));
        REQUIRE(tabs->count() > 0);
        write(*editor(tabs->currentIndex()), text);
        REQUIRE(navigator.isChapterDirty(chapterId));
    }

    /// Open the file @p path outside the book in a tab and write @p text in it
    gui::EditorPanel* writeFile(const QString& path, const QString& text) {
        documents.openStandaloneFile(path);
        gui::EditorPanel* file = editor(tabs->currentIndex());
        REQUIRE(file->property("standaloneFilePath").toString() == path);
        write(*file, text);
        REQUIRE(file->property("dirty").toBool());
        return file;
    }
};

} // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_DOCUMENT_WINDOW_H
