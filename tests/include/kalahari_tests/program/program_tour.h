// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_tour.h
/// @brief The writer at work in the program, for the tests of the whole program: each window
///        the program shows done as the writer does it, what the tour finds checked against
///        the known defects of its suite

#ifndef KALAHARI_TESTS_PROGRAM_PROGRAM_TOUR_H
#define KALAHARI_TESTS_PROGRAM_PROGRAM_TOUR_H

#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/look.h"
#include "kalahari_tests/program/program.h"
#include "kalahari_tests/program/qt_messages.h"
#include "kalahari_tests/program/sealed_system.h"
#include "kalahari_tests/program/window_watch.h"

#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <utility>

class QPushButton;

namespace kalahari::test {

/// @brief The editor of the texts, as a finding names it
inline constexpr QLatin1StringView TEXT_WINDOW("kalahari::editor::BookEditor");

/// @brief The book window, as a finding names it
inline constexpr QLatin1StringView BOOK_WINDOW("kalahari::gui::MainWindow");

/// @brief How the writer answers a question of the program (MessageDialog)
enum class Answer {
    Accept,       ///< With the button that does the job: Save, Change...
    Alternative,  ///< The other way: Don't Save
    Close,        ///< With no button: the window closes as Esc closes it (Cancel)
};

/// @brief The program as the writer starts it, in the light theme and in English, its windows
///        watched: each window the program shows is done with the button that does its job, a
///        question answered as the tour says; another window (one that chooses a file) the
///        watch closes with Cancel. What the tour finds is checked against the known defects
///        of a suite (Findings).
class ProgramTour {
public:
    /// @brief The tour of the known defects of @p suite
    explicit ProgramTour(const QString& suite);

    /// @brief What the writer does in a window before its button: chooses the files in it
    using Preparing = std::function<void(QWidget& window)>;

    /// @brief The questions of the program answered with @p answer from now on
    void answerWith(Answer answer) { m_answer = answer; }

    /// @brief Do @p action, step @p step of the writer, each window it shows prepared with
    ///        @p prepare before its button
    /// @return The windows it showed
    QList<ShownWindow> run(const QString& step, const std::function<void()>& action,
                           const Preparing& prepare = {});

    /// @brief A finding @p check in @p window of @p element when the text, @p actual, is not
    ///        @p expected: where they part, with the text of each around it
    void compare(const QString& check, QLatin1StringView window, const QString& element,
                 const QString& expected, const QString& actual);

    /// @brief A finding @p check in @p window of @p element: @p detail
    void note(const QString& check, QLatin1StringView window, const QString& element,
              const QString& detail);

    /// @brief Task @p task of the writer left out here (doTasks()): its known defects are not
    ///        looked for
    void leaveOut(const QString& task) { m_findings.leaveOut(task); }

    /// @brief Report what the tour found
    void report() const { m_findings.report(); }

    /// @brief What the writer does in the window of the system that opens a file
    ///        (QFileDialog): chooses @p path and opens it
    [[nodiscard]] static Preparing choosingFile(const QString& path);

    /// @brief What the writer does in a menu or a window that has the keys: writes @p keys
    ///        there (keyboard.h write()), as the writer goes on writing in the small menu of
    ///        annotations
    [[nodiscard]] static Preparing typing(const QString& keys);

    /// @brief What the writer does with the access keys of a window: presses the key of each
    ///        of @p texts in turn (a tab, a button, a menu of the menu bar), the texts as the
    ///        program shows them, with "&" before the letter of the key
    [[nodiscard]] static Preparing pressing(const QStringList& texts);

    /// @brief What the writer does in a menu: chooses the items @p path in it from the
    ///        keyboard (window_openers.h chooseIn()), each as the writer reads it, without
    ///        its access key
    [[nodiscard]] static Preparing choosing(const QStringList& path);

    /// @brief What the writer does in a window of the program (KalahariDialog): the button
    ///        that does its job, as a question is answered with Answer::Accept
    [[nodiscard]] static Preparing accepting();

    /// @brief What the writer does in a window of the kind @p Window: @p act, with the window;
    ///        the other windows of the step are left as they are
    template <typename Window>
    [[nodiscard]] static Preparing inWindow(std::function<void(Window& window)> act) {
        return [act = std::move(act)](QWidget& window) {
            if (auto* shown = qobject_cast<Window*>(&window)) {
                act(*shown);
            }
        };
    }

private:
    /// The window @p window done as the writer does it
    void answer(QWidget& window) const;

    /// The button of @p window that does its job clicked, when @p window is a window of the
    /// program
    static void accept(QWidget& window);

    /// Button @p button clicked, when it is there and works
    static void click(QPushButton* button);

    Look m_look{.theme = "Light", .language = "en"};
    Program m_program;
    StartedLook m_started{m_look};
    SealedSystem m_system;
    QtMessages m_messages;
    Findings m_findings;
    WindowWatch m_watch;
    Answer m_answer = Answer::Accept;
    Preparing m_prepare;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_PROGRAM_TOUR_H
