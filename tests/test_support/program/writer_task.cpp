// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writer_task.cpp
/// @brief The tasks of the writer

#include "kalahari_tests/program/writer_task.h"

#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/program_tour.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace kalahari::test {

namespace {

/// Whether the system has keys of its own for the text and the commands with Alt (macOS)
#ifdef Q_OS_MACOS
constexpr bool OWN_KEYS_OF_MACOS = true;
#else
constexpr bool OWN_KEYS_OF_MACOS = false;
#endif

}  // namespace

QList<ShownWindow> TaskCheck::write(const QString& keys,
                                   const std::function<void(QWidget& window)>& prepare) {
    return m_tour.run(keys, [&keys] { kalahari::test::write(keys); }, prepare);
}

void TaskCheck::expect(bool done, QLatin1StringView window, const QString& element,
                       const QString& found) {
    ++m_made;
    if (!done) {
        m_tour.note(m_task.name, window, element, found);
    }
}

void TaskCheck::compare(QLatin1StringView window, const QString& element,
                        const QString& expected, const QString& actual) {
    ++m_made;
    m_tour.compare(m_task.name, window, element, expected, actual);
}

void doTasks(ProgramTour& tour, const QList<WriterTask>& tasks) {
    QStringList left;    // Of macOS, with keys of its own
    QStringList oldQt;   // Of a newer Qt
    for (const WriterTask& task : tasks) {
        INFO("Task: " << task.name.toStdString() << " (" << task.source.toStdString() << ")");
        REQUIRE_FALSE(task.source.isEmpty());
        if (OWN_KEYS_OF_MACOS && task.keys == TaskKeys::WindowsAndLinux) {
            left << task.name;
        } else if (QT_VERSION < task.needsQt) {
            oldQt << task.name;
        } else {
            TaskCheck check(tour, task);
            task.run(check);
            CHECK(check.made() > 0);
        }
    }
    QString done = QStringLiteral("%1 tasks of the writer done")
                       .arg(tasks.size() - left.size() - oldQt.size());
    if (!left.isEmpty()) {
        done += QStringLiteral("; left out on macOS, with keys of its own: ") +
                left.join(QStringLiteral("; "));
    }
    if (!oldQt.isEmpty()) {
        done += QStringLiteral("; left out in a program of Qt %1, which cannot do them: ")
                    .arg(QStringLiteral(QT_VERSION_STR)) +
                oldQt.join(QStringLiteral("; "));
    }
    WARN(done.toStdString());
}

}  // namespace kalahari::test
