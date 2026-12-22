// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sealed_system.cpp
/// @brief The system around the program, sealed for the tests of the whole program

#include "kalahari_tests/program/sealed_system.h"

#include <kalahari/gui/utils/file_associations.h>
#include <kalahari/gui/utils/file_location.h>

#include <QDesktopServices>
#include <QObject>
#include <QUrl>

namespace kalahari::test {

namespace {

/// The kinds of addresses the program gives QDesktopServices::openUrl() itself
constexpr const char* SCHEMES[] = {"http", "https", "mailto", "file"};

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

SealedSystem::SealedSystem()
    : m_associations(gui::fileAssociationSystem().hasSettingsWindow()),
      m_addresses(std::make_unique<AddressBook>()) {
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
