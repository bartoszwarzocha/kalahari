// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_cover.cpp
/// @brief New File: the part of a new material of the cover, and the part and the template of
/// a new text for publishers, of which a description and a tagline are materials of the cover

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/dialogs/publishing_choice.h"
#include "kalahari/gui/publishing_names.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QGroupBox>
#include <QLabel>
#include <QLatin1Char>
#include <QLineEdit>
#include <QString>
#include <QStringList>
#include <QToolButton>

#include <algorithm>
#include <string>

namespace kalahari::gui::dialogs {

QGroupBox* NewFileDialog::createCoverGroup(QWidget* parent)
{
    //: The parts of a new material of the cover, buttons that the arrows go through. In
    //: Polish: Rodzaj materiału okładki
    m_coverGroup = new QGroupBox(tr("Kind of Cover Material"), parent);
    // The group takes the layout when its buttons are in it
    auto* layout = new FlowLayout(nullptr, ROW_SPACING, ROW_SPACING);
    m_coverButtons = new QButtonGroup(m_coverGroup);
    const QStringList& parts = core::CoverMaterial::parts();
    for (qsizetype index = 0; index < parts.size(); ++index) {
        auto* button = new QToolButton(m_coverGroup);
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setText(CoverNames::partName(parts.at(index)));
        button->setProperty("iconId", CoverNames::partIconId(parts.at(index)));
        button->setIcon(core::ArtProvider::getInstance().getIcon(
            CoverNames::partIconId(parts.at(index)), core::IconContext::Menu));
        m_coverButtons->addButton(button, static_cast<int>(index));
        layout->addWidget(button);
    }
    m_coverGroup->setLayout(layout);

    // The part asked for, else the one chosen last, else a description
    QString start = m_book.coverPart;
    if (!parts.contains(start)) {
        start = QString::fromStdString(core::SettingsManager::getInstance().get<std::string>(
            COVER_PART_SETTING, core::CoverMaterial::BLURB));
    }
    if (!parts.contains(start)) {
        start = QString::fromLatin1(core::CoverMaterial::BLURB);
    }
    m_coverPart = start;
    m_coverButtons->button(static_cast<int>(parts.indexOf(start)))->setChecked(true);
    connect(m_coverButtons, &QButtonGroup::idToggled, this, [this](int index, bool checked) {
        if (checked) {
            m_coverPart = core::CoverMaterial::parts().value(index);
            onCoverPartChanged();
        }
    });
    // New icon colors or sizes redraw the icons
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
            m_coverGroup, [this]() {
                for (QAbstractButton* button : m_coverButtons->buttons()) {
                    button->setIcon(core::ArtProvider::getInstance().getIcon(
                        button->property("iconId").toString(), core::IconContext::Menu));
                }
            });
    m_coverGroup->hide();
    return m_coverGroup;
}

bool NewFileDialog::isCover(const NewFileKind* entry)
{
    return entry != nullptr && CoverNames::isCoverKind(entry->kind);
}

QString NewFileDialog::coverPart() const
{
    if (publishingGoesToCover()) {
        return m_publishing->part();
    }
    return isCover(chosen()) ? m_coverPart : QString();
}

QString NewFileDialog::publishingPart() const
{
    return isPublishing(chosen()) && !m_publishing->coverPart() ? m_publishing->part()
                                                                : QString();
}

QString NewFileDialog::publishingTemplate() const
{
    return isPublishing(chosen()) ? m_publishing->templateReference() : QString();
}

PublishingChoice* NewFileDialog::createPublishingGroup(QWidget* parent)
{
    // A description and a tagline go to the cover when the window offers its kind
    m_publishing = new PublishingChoice(m_book.publishingTemplates, coverEntry() != nullptr,
                                        parent);
    m_publishing->setPart(m_book.publishingPart);
    connect(m_publishing, &PublishingChoice::partChanged, this, [this]() {
        if (const NewFileKind* entry = chosen(); entry != nullptr && !m_titleChanged) {
            m_titleEdit->setText(startTitleOf(*entry));
        }
    });
    m_publishing->hide();
    return m_publishing;
}

bool NewFileDialog::isPublishing(const NewFileKind* entry)
{
    return entry != nullptr && PublishingNames::isPublishingKind(entry->kind);
}

bool NewFileDialog::publishingGoesToCover() const
{
    return isPublishing(chosen()) && m_publishing->coverPart();
}

const NewFileKind* NewFileDialog::coverEntry() const
{
    const auto found = std::ranges::find_if(m_book.kinds, [](const NewFileKind& entry) {
        return isCover(&entry) && entry.unavailable.isEmpty();
    });
    return found != m_book.kinds.cend() ? &*found : nullptr;
}

void NewFileDialog::setCoverPart(const QString& part)
{
    const qsizetype index = core::CoverMaterial::parts().indexOf(part);
    if (index >= 0) {
        m_coverButtons->button(static_cast<int>(index))->setChecked(true);
    }
}

void NewFileDialog::onCoverPartChanged()
{
    const NewFileKind* entry = chosen();
    if (!isCover(entry)) {
        return;
    }
    resetSource();
    if (!m_titleChanged) {
        m_titleEdit->setText(sourceTitle());
    }
    showSource();
    m_placeNote->setText(placeNoteOf(*entry));
}

QString NewFileDialog::placeNoteOf(const NewFileKind& entry) const
{
    QString note = entry.placeNote;
    if (isCover(&entry) && core::CoverMaterial::goesOnCover(m_coverPart)) {
        // A place of the cover by its name on the cover, one of the jacket with the jacket
        const QString place = core::CoverMaterial::defaultPlaceOf(m_coverPart, m_book.coverParts);
        const QString placeName = core::CoverMaterial::isJacketPlace(place)
                                      ? CoverNames::placeName(place)
                                      : CoverNames::shortPlaceName(place);
        //: Where a new material of the cover goes on the cover, after where it goes in the
        //: Workshop; %1 the place: back, front... In Polish: Na okładce: %1 – zmienisz to na
        //: karcie.
        note += QLatin1Char(' ') +
                tr("On the cover: %1 – you change it on the card.").arg(placeName.toLower());
    }
    return note;
}

void NewFileDialog::rememberParts()
{
    // The part of a material of the cover is the one the window starts with next time
    if (isCover(chosen())) {
        core::SettingsManager::getInstance().set<std::string>(COVER_PART_SETTING,
                                                              m_coverPart.toStdString());
    }
    // The part and the template of a text for publishers too
    if (isPublishing(chosen())) {
        m_publishing->keep();
    }
}

} // namespace kalahari::gui::dialogs
