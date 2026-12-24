// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sealed_system.cpp
/// @brief The system around the program, sealed for the tests of the whole program

#include "kalahari_tests/program/sealed_system.h"

#include <kalahari/gui/utils/file_associations.h>
#include <kalahari/gui/utils/file_location.h>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QGuiApplication>
#include <QObject>
#include <QUrl>
#include <QWidget>
#include <QWindow>

namespace kalahari::test {

namespace {

/// The kinds of addresses the program gives QDesktopServices::openUrl() itself
constexpr std::array SCHEMES = {"http", "https", "mailto", "file"};

}  // namespace

/// @brief What the program gave the system, in the order it came; the receiver of the
///        addresses of QDesktopServices
class AddressBook : public QObject {
    Q_OBJECT

public:
    AddressBook() {
        for (const char* scheme : SCHEMES) {
            QDesktopServices::setUrlHandler(QString::fromLatin1(scheme), this, "open");
        }
    }
    ~AddressBook() override {
        for (const char* scheme : SCHEMES) {
            QDesktopServices::unsetUrlHandler(QString::fromLatin1(scheme));
        }
    }
    AddressBook(const AddressBook&) = delete;
    AddressBook& operator=(const AddressBook&) = delete;
    AddressBook(AddressBook&&) = delete;
    AddressBook& operator=(AddressBook&&) = delete;

    /// The note of something given to the system
    void note(const QString& what) { m_given << what; }

    [[nodiscard]] const QStringList& given() const { return m_given; }

public slots:
    /// An address of QDesktopServices::openUrl()
    void open(const QUrl& url) { note(QStringLiteral("address: ") + url.toString()); }

private:
    QStringList m_given;
};

/// @brief The window manager of the system: a window that closes in front puts the window it
///        was over in front again, so the keys go back where they were, as every system does
///        (Qt's offscreen platform leaves the closed window in front: qoffscreenwindow.cpp,
///        setVisible(), Qt 6.9)
class WindowManager : public QObject {
public:
    WindowManager() { QCoreApplication::instance()->installEventFilter(this); }
    ~WindowManager() override = default;
    WindowManager(const WindowManager&) = delete;
    WindowManager& operator=(const WindowManager&) = delete;
    WindowManager(WindowManager&&) = delete;
    WindowManager& operator=(WindowManager&&) = delete;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Hide) {
            frontAfter(qobject_cast<const QWidget*>(watched));
        }
        return QObject::eventFilter(watched, event);
    }

private:
    /// The window under @p closed in front, when @p closed, a window over another, was in
    /// front; a menu gives the keys back itself
    static void frontAfter(const QWidget* closed) {
        if (closed == nullptr || !closed->isWindow() || closed->windowType() == Qt::Popup ||
            closed->parentWidget() == nullptr) {
            return;
        }
        if (closed->windowHandle() != nullptr &&
            QGuiApplication::focusWindow() == closed->windowHandle()) {
            closed->parentWidget()->window()->activateWindow();
        }
    }
};

SealedSystem::SealedSystem()
    : m_associations(gui::fileAssociationSystem().hasSettingsWindow()),
      m_addresses(std::make_unique<AddressBook>()),
      m_windows(std::make_unique<WindowManager>()) {
    AddressBook* addresses = m_addresses.get();
    gui::setBrowserForTests([addresses](const QUrl& url) {
        addresses->note(QStringLiteral("browser: ") + url.toString());
        return true;
    });
    gui::setFileManagerForTests([addresses](const QString& path) {
        addresses->note(QStringLiteral("file manager: ") + path);
        return true;
    });
    gui::setFileOpenerForTests([addresses](const QString& path) {
        addresses->note(QStringLiteral("open: ") + path);
        return true;
    });
}

SealedSystem::~SealedSystem() {
    gui::setFileOpenerForTests(nullptr);
    gui::setFileManagerForTests(nullptr);
    gui::setBrowserForTests(nullptr);
}

QStringList SealedSystem::given() const {
    QStringList given = m_addresses->given();
    for (int opened = 0; opened < m_associations.system->settingsOpened; ++opened) {
        given << QStringLiteral("settings of the system");
    }
    return given;
}

}  // namespace kalahari::test

#include "sealed_system.moc"

#include <array>
#include <memory>
