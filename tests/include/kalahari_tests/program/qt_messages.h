// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file qt_messages.h
/// @brief The warnings and the errors of Qt while a test of the whole program runs

#ifndef KALAHARI_TESTS_PROGRAM_QT_MESSAGES_H
#define KALAHARI_TESTS_PROGRAM_QT_MESSAGES_H

#include "kalahari_tests/program/findings.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace kalahari::test {

/// @brief The warnings and the errors that Qt writes while it lives: the program used Qt in
///        a way Qt does not take (a layout given twice, a connection to a signal that is not
///        there, a database still in use...). They are written out as before too.
///
/// The messages of the platform of the tests about what it does not do itself (a window
/// manager, a keyboard of the system) are not the program's and do not count.
class QtMessages {
public:
    /// @brief Catch Qt's messages
    QtMessages();
    /// @brief Qt's messages go where they went before
    ~QtMessages();
    QtMessages(const QtMessages&) = delete;
    QtMessages& operator=(const QtMessages&) = delete;
    QtMessages(QtMessages&&) = delete;
    QtMessages& operator=(QtMessages&&) = delete;

    /// @brief The messages written since the last call, and none after it, each a finding of
    ///        the check "Qt warning" at step @p step: the step in place of the window, the
    ///        message in place of the element
    [[nodiscard]] QList<Finding> take(const QString& step);

private:
    static void receive(QtMsgType type, const QMessageLogContext& context, const QString& text);

    QtMessageHandler m_before;  ///< The handler before, which writes the messages out
    QtMessages* m_outer;        ///< The messages of an outer test: they get them again after this
    QStringList m_messages;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_QT_MESSAGES_H
