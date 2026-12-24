// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writer_task.h
/// @brief The tasks of the writer, for the tests of the whole program: what the writer does
///        and what comes of it, each with where the plan of the program says so

#ifndef KALAHARI_TESTS_PROGRAM_WRITER_TASK_H
#define KALAHARI_TESTS_PROGRAM_WRITER_TASK_H

#include <QLatin1StringView>
#include <QList>
#include <QString>

#include <functional>

class QWidget;

namespace kalahari::test {

class ProgramTour;
struct ShownWindow;
class TaskCheck;

/// @brief A task of the writer: what the writer does and what comes of it, as the plan of the
///        program, its mock-ups and the writer's decisions say it, never as the code does it
struct WriterTask {
    /// What the writer does, and what comes of it: "Shift+Enter starts a new line in the
    /// paragraph"
    QString name;
    /// Where that is said: an item of the plan with its change ("plan: PR #73"), a section of
    /// the specification of the editor ("spec 6.2"), a decision of the writer ("decision: Ctrl+4")
    QString source;
    /// The task done in a window of its own, its results checked
    std::function<void(TaskCheck& check)> run;
    /// Why the task is left out on macOS, where its keys are the second keys of Windows and
    /// mean something else or nothing (the keys of macOS: system_keys.h onThisSystem());
    /// empty: it is done on every system
    QString notOnMacOS{};
    /// The version of Qt the program needs for it (QT_VERSION_CHECK), as Qt's documentation
    /// gives the version of what the program does it with: in a program of an older Qt the
    /// task is left out; 0: any
    int needsQt = 0;
};

/// @brief The checks of a task: each one that fails is a finding of the tour named after the
///        task (WriterTask::name)
class TaskCheck {
public:
    /// @brief The checks of @p task in @p tour
    TaskCheck(ProgramTour& tour, const WriterTask& task) : m_tour(&tour), m_task(&task) {}

    /// @brief The tour of the task
    [[nodiscard]] ProgramTour& tour() const { return *m_tour; }

    /// @brief The writer writes @p keys (keyboard.h write()), a step of the tour, each window
    ///        they show prepared with @p prepare before its button
    /// @return The windows they showed
    QList<ShownWindow> write(const QString& keys,
                             const std::function<void(QWidget& window)>& prepare = {});

    /// @brief A finding in @p window of @p element unless @p done: what was there, @p found
    void expect(bool done, QLatin1StringView window, const QString& element,
                const QString& found);

    /// @brief A finding in @p window of @p element when the text, @p actual, is not
    ///        @p expected
    void compare(QLatin1StringView window, const QString& element, const QString& expected,
                 const QString& actual);

    /// @brief The checks made until now
    [[nodiscard]] int made() const { return m_made; }

private:
    ProgramTour* m_tour;       ///< Not null: the tour the task is done in
    const WriterTask* m_task;  ///< Not null: the task checked
    int m_made = 0;
};

/// @brief Each of @p tasks done in @p tour, in its order; each names its source and checks
///        something. On macOS the tasks without keys there are left out
///        (WriterTask::notOnMacOS), and so are the tasks a program of this version of Qt cannot
///        do: each named in a warning, with its reason, its known defects not looked for
void doTasks(ProgramTour& tour, const QList<WriterTask>& tasks);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WRITER_TASK_H
