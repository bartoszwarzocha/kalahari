// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file qt_messages.cpp
/// @brief The warnings and the errors of Qt while a test of the whole program runs

#include "kalahari_tests/program/qt_messages.h"

namespace kalahari::test {

namespace {

/// The messages that receive() gives now
QtMessages*& current() {
    static QtMessages* messages = nullptr;
    return messages;
}

/// Whether @p text is a message of Qt's platform about a part of a window system it does not
/// have: QPlatformWindow and QPlatformIntegration write them for each such call
bool aboutThePlatform(const QString& text) {
    return text.startsWith(QStringLiteral("This plugin does not support"));
}

}  // namespace

QtMessages::QtMessages() : m_before(qInstallMessageHandler(&QtMessages::receive)),
                           m_outer(current()) {
    current() = this;
}

QtMessages::~QtMessages() {
    current() = m_outer;
    qInstallMessageHandler(m_before);
}

QStringList QtMessages::take() {
    QStringList messages;
    messages.swap(m_messages);
    return messages;
}

void QtMessages::receive(QtMsgType type, const QMessageLogContext& context, const QString& text) {
    QtMessages* messages = current();
    if (messages == nullptr) {
        return;
    }
    if (type != QtDebugMsg && type != QtInfoMsg && !aboutThePlatform(text)) {
        messages->m_messages << text;
    }
    if (messages->m_before != nullptr) {
        messages->m_before(type, context, text);
    }
}

}  // namespace kalahari::test
