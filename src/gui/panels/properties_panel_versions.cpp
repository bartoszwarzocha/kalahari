// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_versions.cpp
/// @brief PropertiesPanel: the group of the versions of a text, on the page of an element and of
///        the editor

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/version_texts.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QGroupBox>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>

#include <initializer_list>
#include <optional>

namespace kalahari::gui {

namespace {

/// @brief The side of the gear at the title of the group of the versions (pixels)
constexpr int GEAR_SIZE = 16;

}  // namespace

QGroupBox* PropertiesPanel::createVersionsGroup(QWidget* parent) {
    //: The group of the Properties panel with the versions of a text. In Polish: Wersje
    m_chapterVersionsGroup = new QGroupBox(tr("Versions"), parent);
    m_chapterVersionsGroup->setObjectName(QStringLiteral("chapterVersionsGroup"));
    auto* versionsLayout = properties::groupLayout<QVBoxLayout>(m_chapterVersionsGroup);
    m_versionsCountLabel = new QLabel(m_chapterVersionsGroup);
    m_versionsCountLabel->setObjectName(QStringLiteral("versionsCountLabel"));
    m_versionsCountLabel->setTextFormat(Qt::PlainText);
    m_versionsCountLabel->setWordWrap(true);
    versionsLayout->addWidget(m_versionsCountLabel);
    m_versionsLastLabel = new QLabel(m_chapterVersionsGroup);
    m_versionsLastLabel->setObjectName(QStringLiteral("versionsLastLabel"));
    m_versionsLastLabel->setTextFormat(Qt::PlainText);
    m_versionsLastLabel->setWordWrap(true);
    versionsLayout->addWidget(m_versionsLastLabel);
    // The buttons in two rows on a narrow panel
    auto* buttonRow = new QWidget(m_chapterVersionsGroup);
    auto* buttons =
        new FlowLayout(buttonRow, properties::GROUP_SPACING, properties::GROUP_SPACING);
    buttons->setContentsMargins(0, 0, 0, 0);
    //: The button of the group of the versions, as File > Save Version... In Polish: Zapisz
    //: wersję
    m_saveVersionButton = new QPushButton(tr("Save Version"), buttonRow);
    m_saveVersionButton->setObjectName(QStringLiteral("saveVersionButton"));
    //: The button of the group of the versions, as File > Version History... In Polish:
    //: Historia wersji...
    m_versionHistoryButton = new QPushButton(tr("Version History..."), buttonRow);
    m_versionHistoryButton->setObjectName(QStringLiteral("versionHistoryButton"));
    buttons->addWidget(m_saveVersionButton);
    buttons->addWidget(m_versionHistoryButton);
    versionsLayout->addWidget(buttonRow);
    connect(m_saveVersionButton, &QPushButton::clicked, this,
            [this]() { emit requestSaveVersion(m_versionsElementId); });
    connect(m_versionHistoryButton, &QPushButton::clicked, this,
            [this]() { emit requestVersionHistory(m_versionsElementId); });
    // Its settings: the gear at the end of the line of its title, as on the title bars of the
    // panels; Tab reaches it after the buttons
    m_versionSettingsButton = new QToolButton(m_chapterVersionsGroup);
    m_versionSettingsButton->setObjectName(QStringLiteral("versionSettingsButton"));
    m_versionSettingsButton->setAutoRaise(true);
    m_versionSettingsButton->setFixedSize(GEAR_SIZE, GEAR_SIZE);
    //: The gear at the title of the group of the versions in the Properties panel: Settings >
    //: Editor > Versions. In Polish: Ustawienia wersji
    m_versionSettingsButton->setToolTip(tr("Version Settings"));
    m_versionSettingsButton->setAccessibleName(m_versionSettingsButton->toolTip());
    connect(m_versionSettingsButton, &QToolButton::clicked, this,
            &PropertiesPanel::requestVersionSettings);
    m_chapterVersionsGroup->installEventFilter(this);
    updateVersionIcons();
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &PropertiesPanel::updateVersionIcons);
    m_chapterVersionsGroup->hide();

    // A version kept, renamed or deleted, and another theme, show in the group
    connect(&m_book, &core::ProjectManager::versionsChanged, this,
            [this](const QString& elementId) {
                if (elementId == m_versionsElementId) {
                    refreshVersions();
                }
            });
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged, this,
            &PropertiesPanel::refreshVersions);
    return m_chapterVersionsGroup;
}

void PropertiesPanel::showVersions(const QString& elementId) {
    m_versionsElementId = elementId;
    auto& pm = m_book;
    const std::optional<core::ChapterVersions> versions = pm.versionsOf(elementId);
    const core::ProjectElement* element = pm.findElement(elementId);
    m_chapterVersionsGroup->setVisible(versions.has_value() && element != nullptr);
    if (!versions || element == nullptr) {
        return;
    }
    const core::KindWords kind = wordsOf(m_book, *element);
    const QList<core::ChapterVersion> list = versions->list();
    const bool enabled = versionsEnabled();
    if (!enabled) {
        // The group stays, with its gear: the versions kept can be read and restored
        //: The group of the versions while Settings > Editor > Versions > Create Versions of
        //: the Texts is off. In Polish: Tworzenie wersji jest wyłączone
        m_versionsCountLabel->setText(tr("Creating versions is turned off"));
        m_versionsLastLabel->setText(
            list.isEmpty()
                //: In Polish: Nie ma zapisanych wersji.
                ? tr("There are no saved versions.")
                //: In Polish: %n zapisaną wersję / zapisane wersje / zapisanych wersji można
                //: czytać i przywracać w historii.
                : tr("%n saved version(s) can be read and restored in the history.", nullptr,
                     static_cast<int>(list.size())));
    } else if (list.isEmpty()) {
        //: In Polish: Jeszcze nie ma wersji
        m_versionsCountLabel->setText(tr("No versions yet"));
        //: In Polish: Wersja zachowa tekst {kind:genitive} taki, jak teraz w edytorze.
        m_versionsLastLabel->setText(core::fillWords(
            tr("A version keeps the text of the {kind} as it is in the editor now."),
            {{QStringLiteral("kind"), kind}}));
    } else {
        //: %Ln: how many versions, %1: when the last one was kept (today, 14:52). In Polish:
        //: %Ln wersja / wersje / wersji, ostatnia: %1
        m_versionsCountLabel->setText(
            tr("%Ln version(s), the last one: %1", nullptr, static_cast<int>(list.size()))
                .arg(versionTime(list.first().created)));
        m_versionsLastLabel->setText(versionTitle(list.first(), kind));
    }
    m_versionsLastLabel->setStyleSheet(
        QStringLiteral("color: %1;").arg(SettingsPage::noteColor().name()));

    // No new version while versions are turned off, nor in a book open read-only: the button
    // says why
    QString whyNotSave;
    if (!enabled) {
        whyNotSave = versionsOffReason();
    } else if (pm.isReadOnly()) {
        whyNotSave = readOnlyReason();
    }
    m_saveVersionButton->setEnabled(whyNotSave.isEmpty());
    m_saveVersionButton->setToolTip(
        !whyNotSave.isEmpty()
            ? whyNotSave
            //: In Polish: Zachowaj tekst {kind:genitive} taki, jak teraz w edytorze, jako
            //: wersję
            : core::fillWords(tr("Keep the text of the {kind} as it is in the editor now as a "
                                 "version"),
                              {{QStringLiteral("kind"), kind}}));
    //: In Polish: Przeczytaj, porównaj albo przywróć wersje {kind:genitive}
    m_versionHistoryButton->setToolTip(
        core::fillWords(tr("Read, compare or restore the versions of the {kind}"),
                        {{QStringLiteral("kind"), kind}}));
}

void PropertiesPanel::refreshVersions() {
    const Page page = currentPage();
    if (page == Page::Chapter || page == Page::Editor) {
        showVersions(m_versionsElementId);
    }
}

void PropertiesPanel::placeVersionSettingsButton() {
    // In the middle of the line of the title, at the right end of the frame
    card::placeAtTitle(m_chapterVersionsGroup, m_versionSettingsButton);
}

void PropertiesPanel::updateVersionIcons() {
    auto& art = core::ArtProvider::getInstance();
    m_saveVersionButton->setIcon(
        art.getIcon(QStringLiteral("file.saveVersion"), core::IconContext::Button));
    m_versionHistoryButton->setIcon(
        art.getIcon(QStringLiteral("file.versionHistory"), core::IconContext::Button));
    m_versionSettingsButton->setIcon(art.getIcon(QStringLiteral("dock.settings")));
}

}  // namespace kalahari::gui
