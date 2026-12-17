// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page_cover.cpp
/// @brief The card of a material: the data of a material of the cover – its volume, part,
/// place and state and the fields of its part

#include "kalahari/gui/panels/material_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/volume_materials.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/volume_names.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QStandardItemModel>

#include <functional>
#include <initializer_list>

namespace kalahari::gui {

namespace {

/// The titles of the elements @p ids of @p book, in their order
QStringList titlesOf(const core::ProjectManager& book, const QStringList& ids) {
    QStringList titles;
    for (const QString& id : ids) {
        if (const core::ProjectElement* element = book.findElement(id)) {
            titles << element->title;
        }
    }
    return titles;
}

/// Add heading @p text to @p box: an item in bold that cannot be chosen
void addHeadingItem(QComboBox* box, const QString& text) {
    box->addItem(text);
    const auto* model = qobject_cast<QStandardItemModel*>(box->model());
    if (model == nullptr) {
        return;
    }
    QStandardItem* item = model->item(model->rowCount() - 1);
    item->setFlags(Qt::NoItemFlags);
    QFont bold = box->font();
    bold.setBold(true);
    item->setFont(bold);
}

/// The last item of @p box greyed out
void disableLastItem(const QComboBox* box) {
    if (const auto* model = qobject_cast<QStandardItemModel*>(box->model())) {
        model->item(model->rowCount() - 1)->setEnabled(false);
    }
}

/// Fill @p box with @p values under their names (@p nameOf) and choose @p current; a value
/// this version does not know stays as it is
void fillChoices(QComboBox* box, std::initializer_list<const char*> values,
                 QString (*nameOf)(const QString&), const QString& current) {
    const QSignalBlocker blocker(box);
    box->clear();
    for (const char* value : values) {
        box->addItem(nameOf(QString::fromLatin1(value)), QString::fromLatin1(value));
    }
    if (box->findData(current) < 0) {
        box->addItem(current, current);
    }
    box->setCurrentIndex(box->findData(current));
}

/// The caption of the author of a material of the cover of part @p part
QString authorCaptionOf(const QString& part) {
    using core::CoverMaterial;
    if (part == QLatin1String(CoverMaterial::REFERENCE)) {
        //: Who made a reference picture, or where it comes from. In Polish: &Autor albo
        //: źródło:
        return MaterialPage::tr("&Author or source:");
    }
    if (part == QLatin1String(CoverMaterial::AUTHOR_PHOTO)) {
        //: Who took the photo of the author. In Polish: &Fotograf:
        return MaterialPage::tr("&Photographer:");
    }
    return MaterialPage::tr("&Author:");
}

}  // namespace

void MaterialPage::createCoverGroup() {
    //: The data of a material of the cover: its kind, place and state, and of an opinion its
    //: author and source. In Polish: Dane okładki
    m_coverGroup = new QGroupBox(tr("Cover Data"), this);
    m_coverGroup->setObjectName(QStringLiteral("coverDataGroup"));
    m_coverForm = new QFormLayout(m_coverGroup);
    m_coverForm->setContentsMargins(card::GROUP_MARGIN, card::GROUP_MARGIN, card::GROUP_MARGIN,
                                   card::GROUP_MARGIN);
    m_coverForm->setSpacing(card::GROUP_SPACING);
    const auto box = [this](const char* name) {
        auto* combo = new QComboBox(m_coverGroup);
        combo->setObjectName(QString::fromLatin1(name));
        return combo;
    };
    // A field saved when it loses the keys or with Enter
    const auto edit = [this](const char* name, QString core::CoverData::*field) {
        auto* line = new QLineEdit(m_coverGroup);
        line->setObjectName(QString::fromLatin1(name));
        connect(line, &QLineEdit::editingFinished, this, [this, line, field]() {
            const QString text = line->text().trimmed();
            saveCover([&text, field](core::CoverData& cover) { cover.*field = text; });
        });
        return line;
    };
    m_coverVolumeBox = box("coverVolumeBox");
    //: The volume of a series a material of the cover is for, or the whole series. In Polish:
    //: &Tom:
    m_coverForm->addRow(tr("&Volume:"), m_coverVolumeBox);
    m_coverPartBox = box("coverPartBox");
    //: The kind of a material of the cover: a description, a tagline... In Polish: &Rodzaj:
    m_coverForm->addRow(tr("&Kind:"), m_coverPartBox);
    m_coverPlaceBox = box("coverPlaceBox");
    //: Where a material goes on the cover. In Polish: &Miejsce na okładce:
    m_coverForm->addRow(tr("&Place on the cover:"), m_coverPlaceBox);
    m_coverStateBox = box("coverStateBox");
    //: Draft, chosen for the cover or rejected. In Polish: &Stan:
    m_coverForm->addRow(tr("S&tate:"), m_coverStateBox);
    m_coverAuthorEdit = edit("coverAuthorEdit", &core::CoverData::author);
    //: The author of an opinion or of a design. In Polish: &Autor:
    m_coverForm->addRow(tr("&Author:"), m_coverAuthorEdit);
    m_coverRoleEdit = edit("coverRoleEdit", &core::CoverData::role);
    //: Who the author of an opinion is: a critic, a writer. In Polish: &Kim jest:
    m_coverForm->addRow(tr("&Who they are:"), m_coverRoleEdit);
    m_coverSourceEdit = edit("coverSourceEdit", &core::CoverData::source);
    //: Where an opinion was printed or said. In Polish: Źródł&o:
    m_coverForm->addRow(tr("S&ource:"), m_coverSourceEdit);
    m_coverDateEdit = edit("coverDateEdit", &core::CoverData::date);
    //: In Polish: &Data:
    m_coverForm->addRow(tr("&Date:"), m_coverDateEdit);
    m_coverConsentBox = box("coverConsentBox");
    //: Whether the author of an opinion lets it be printed on the cover. In Polish: &Zgoda na
    //: druk:
    m_coverForm->addRow(tr("&Consent to print:"), m_coverConsentBox);
    m_coverLicenseEdit = edit("coverLicenseEdit", &core::CoverData::license);
    //: The license of a reference picture. In Polish: &Licencja:
    m_coverForm->addRow(tr("&License:"), m_coverLicenseEdit);
    m_coverAboutEdit = edit("coverAboutEdit", &core::CoverData::about);
    //: What a reference picture shows for the cover: colors, a typeface. In Polish: Dot&yczy:
    m_coverForm->addRow(tr("A&bout:"), m_coverAboutEdit);

    connect(m_coverPartBox, &QComboBox::activated, this, &MaterialPage::savePart);
    connect(m_coverStateBox, &QComboBox::activated, this, &MaterialPage::saveState);
    connect(m_coverVolumeBox, &QComboBox::activated, this, &MaterialPage::saveVolume);
    connect(m_coverPlaceBox, &QComboBox::activated, this, [this]() {
        const QString place = m_coverPlaceBox->currentData().toString();
        saveCover([&place](core::CoverData& cover) { cover.place = place; });
    });
    connect(m_coverConsentBox, &QComboBox::activated, this, [this]() {
        const QString consent = m_coverConsentBox->currentData().toString();
        saveCover([&consent](core::CoverData& cover) { cover.consent = consent; });
    });
    m_coverGroup->hide();
}

void MaterialPage::showCover(const core::ProjectElement& element) {
    using core::CoverMaterial;
    m_cover = CoverNames::isCoverMaterial(element);
    m_coverData = m_cover ? element.cover : core::CoverData{};
    showDescriptionTitle(element);
    m_coverGroup->setVisible(m_cover);
    if (!m_cover) {
        updateCounter();
        return;
    }
    const QString& part = m_coverData.part;
    fillParts(part);
    fillPlaces(part, m_coverData.place);
    fillChoices(m_coverStateBox, {"", CoverMaterial::CHOSEN, CoverMaterial::REJECTED},
                &CoverNames::stateName, m_coverData.state);
    fillChoices(m_coverConsentBox,
                {"", CoverMaterial::GRANTED, CoverMaterial::ASKED, CoverMaterial::REFUSED},
                &CoverNames::consentName, m_coverData.consent);
    showCoverFields();
    showCoverRows(part);
    m_bioRow->setVisible(part == QLatin1String(CoverMaterial::BIO));
    if (part == QLatin1String(CoverMaterial::BIO)) {
        updateBioButton();
    }
    showVolume(element);
    showTarget(part);
    updateCounter();
}

void MaterialPage::fillParts(const QString& part) {
    using core::CoverMaterial;
    // The parts among the texts or among the pictures; an unknown part may take any
    const QSignalBlocker partBlocker(m_coverPartBox);
    m_coverPartBox->clear();
    const bool known = CoverMaterial::parts().contains(part);
    for (const QString& each : CoverMaterial::parts()) {
        if (!known || CoverMaterial::canChange(part, each)) {
            m_coverPartBox->addItem(
                core::ArtProvider::getInstance().getIcon(CoverNames::partIconId(each),
                                                         core::IconContext::Menu),
                CoverNames::partName(each), each);
        }
    }
    if (!known) {
        m_coverPartBox->insertItem(0, CoverNames::groupName(part), part);
    }
    m_coverPartBox->setCurrentIndex(m_coverPartBox->findData(part));
}

void MaterialPage::showCoverFields() {
    // The fields keep what is typed in the one with the keys
    const auto show = [](QLineEdit* line, const QString& value) {
        if (!line->hasFocus()) {
            line->setText(value);
        }
    };
    show(m_coverAuthorEdit, m_coverData.author);
    show(m_coverRoleEdit, m_coverData.role);
    show(m_coverSourceEdit, m_coverData.source);
    show(m_coverDateEdit, m_coverData.date);
    show(m_coverLicenseEdit, m_coverData.license);
    show(m_coverAboutEdit, m_coverData.about);
    const bool readOnly = m_book.isReadOnly();
    for (QComboBox* combo : {m_coverVolumeBox, m_coverPartBox, m_coverPlaceBox, m_coverStateBox,
                             m_coverConsentBox}) {
        combo->setEnabled(!readOnly);
    }
    for (QLineEdit* line : {m_coverAuthorEdit, m_coverRoleEdit, m_coverSourceEdit,
                            m_coverDateEdit, m_coverLicenseEdit, m_coverAboutEdit}) {
        line->setReadOnly(readOnly);
    }
}

void MaterialPage::showCoverRows(const QString& part) {
    using core::CoverMaterial;
    // The rows of its part
    const bool opinion = part == QLatin1String(CoverMaterial::OPINION);
    const bool design = part == QLatin1String(CoverMaterial::DESIGN);
    const bool reference = part == QLatin1String(CoverMaterial::REFERENCE);
    const bool photo = part == QLatin1String(CoverMaterial::AUTHOR_PHOTO);
    const bool onCover = CoverMaterial::goesOnCover(part);
    m_coverForm->setRowVisible(m_coverPlaceBox, onCover);
    m_coverForm->setRowVisible(m_coverStateBox, onCover);
    m_coverForm->setRowVisible(m_coverAuthorEdit, opinion || design || reference || photo);
    m_coverForm->setRowVisible(m_coverRoleEdit, opinion);
    m_coverForm->setRowVisible(m_coverSourceEdit, opinion);
    m_coverForm->setRowVisible(m_coverDateEdit, opinion || design);
    m_coverForm->setRowVisible(m_coverConsentBox, opinion || photo);
    m_coverForm->setRowVisible(m_coverLicenseEdit, reference);
    m_coverForm->setRowVisible(m_coverAboutEdit, reference);
    if (auto* caption = qobject_cast<QLabel*>(m_coverForm->labelForField(m_coverAuthorEdit))) {
        caption->setText(authorCaptionOf(part));
    }
}

void MaterialPage::saveCover(const std::function<void(core::CoverData&)>& change) {
    if (m_updating || m_elementId.isEmpty() || !m_cover) {
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly()) {
        return;
    }
    core::CoverData cover = element->cover;
    change(cover);
    if (cover == element->cover) {
        return;
    }
    if (!m_book.setCover(m_elementId, cover)) {
        //: In Polish: Nie zapisano danych okładki
        dialogs::MessageDialog::warning(this, tr("Cover Data Not Saved"),
                                        tr("Failed to save changes."));
        // The project was put back as it was: the element is found again
        if (const core::ProjectElement* kept = m_book.findElement(m_elementId)) {
            showCover(*kept);
        }
        return;
    }
    if (const core::ProjectElement* saved = m_book.findElement(m_elementId)) {
        showCover(*saved);
    }
    emit changed(m_elementId);
}

void MaterialPage::savePart() {
    const QString part = m_coverPartBox->currentData().toString();
    const core::CoverParts parts = m_book.coverParts();
    saveCover([&part, &parts](core::CoverData& cover) {
        using core::CoverMaterial;
        if (cover.part == part) {
            return;
        }
        // A note has no place and state; a text that comes on the cover goes to the place of
        // its part; a design goes on the whole cover or jacket, and the rest not
        const bool known = CoverMaterial::places().contains(cover.place);
        const bool whole = CoverMaterial::isWhole(cover.place);
        if (!CoverMaterial::goesOnCover(part)) {
            cover.place.clear();
            cover.state.clear();
        } else if (!CoverMaterial::goesOnCover(cover.part)) {
            cover.place = CoverMaterial::defaultPlaceOf(part, parts);
        } else if (known && whole != (part == QLatin1String(CoverMaterial::DESIGN))) {
            cover.place.clear();
        }
        cover.part = part;
    });
}

void MaterialPage::fillPlaces(const QString& part, const QString& place) {
    const QSignalBlocker placeBlocker(m_coverPlaceBox);
    m_coverPlaceBox->clear();
    const core::CoverParts parts = m_book.coverParts();
    // The places of the cover, then those of the jacket, each under the name of its part
    for (const bool jacket : {false, true}) {
        addPlaceGroup(jacket, part, place, parts);
    }
    m_coverPlaceBox->addItem(CoverNames::placeName(QString()), QString());
    if (m_coverPlaceBox->findData(place) < 0) {
        // A place this version does not know stays as it is
        m_coverPlaceBox->addItem(place, place);
    }
    m_coverPlaceBox->setCurrentIndex(m_coverPlaceBox->findData(place));
}

void MaterialPage::addPlaceGroup(bool jacket, const QString& part, const QString& place,
                                 const core::CoverParts& parts) {
    using core::CoverMaterial;
    const QStringList& places =
        jacket ? CoverMaterial::jacketPlaces() : CoverMaterial::coverPlaces();
    const bool off = jacket && !parts.jacket;
    QString heading = CoverNames::placeGroupName(places.constFirst());
    if (off) {
        //: The heading of the places of the jacket in the box of the place, while the
        //: book has no jacket: %1 the name of the jacket. In Polish: %1 (wyłączona)
        heading = tr("%1 (turned off)", "the jacket").arg(heading);
    }
    addHeadingItem(m_coverPlaceBox, heading);
    const bool design = part == QLatin1String(CoverMaterial::DESIGN);
    const bool known = CoverMaterial::parts().contains(part);
    for (const QString& each : places) {
        // A design on the whole, the rest on its parts; a part this version does not know
        // takes any
        if (known && CoverMaterial::isWhole(each) != design && each != place) {
            continue;
        }
        addPlaceItem(each, place, CoverMaterial::isOn(each, parts), off);
    }
}

void MaterialPage::addPlaceItem(const QString& each, const QString& place, bool on, bool off) {
    QString name = CoverNames::placeName(each);
    if (!on && !off) {
        //: A place on a part of the cover turned off, in the box of the place: %1 the
        //: place. In Polish: %1 (wyłączone)
        name = tr("%1 (turned off)", "a place").arg(name);
    }
    m_coverPlaceBox->addItem(name, each);
    if (!on && each != place) {
        disableLastItem(m_coverPlaceBox);
    }
}

void MaterialPage::saveState() {
    if (m_updating || m_elementId.isEmpty() || !m_cover) {
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    const QString state = m_coverStateBox->currentData().toString();
    if (element == nullptr || m_book.isReadOnly() || element->cover.state == state) {
        return;
    }
    const QString title = element->title;
    QStringList drafts;
    if (!m_book.setCoverState(m_elementId, state, &drafts)) {
        //: In Polish: Nie zapisano stanu
        dialogs::MessageDialog::warning(this, tr("State Not Saved"),
                                        tr("Failed to save changes."));
        if (const core::ProjectElement* kept = m_book.findElement(m_elementId)) {
            showCover(*kept);
        }
        return;
    }
    emit message(CoverNames::stateMessage(title, state, titlesOf(m_book, drafts)));
    emit changed(m_elementId);
    for (const QString& id : drafts) {
        emit changed(id);
    }
}

void MaterialPage::showVolume(const core::ProjectElement& element) {
    const core::BookProject* project = m_book.project();
    const bool series = project != nullptr && m_book.isSeries();
    m_coverForm->setRowVisible(m_coverVolumeBox, series);
    if (series) {
        VolumeNames::fillBox(*m_coverVolumeBox, m_book,
                             core::VolumeMaterials::volumeOf(*project, element));
    }
}

void MaterialPage::saveVolume() {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (m_updating || !m_cover || element == nullptr || m_book.isReadOnly()) {
        return;
    }
    const QString volume = m_coverVolumeBox->currentData().toString();
    if (core::VolumeMaterials::volumeOf(*m_book.project(), *element) == volume) {
        return;
    }
    const QString title = element->title;
    QStringList drafts;
    if (!m_book.setMaterialBook(m_elementId, volume, &drafts)) {
        //: In Polish: Nie zapisano tomu
        dialogs::MessageDialog::warning(this, tr("Volume Not Saved"),
                                        tr("Failed to save changes."));
        if (const core::ProjectElement* kept = m_book.findElement(m_elementId)) {
            showCover(*kept);
        }
        return;
    }
    emit message(VolumeNames::changeMessage(title, m_coverVolumeBox->currentText(),
                                            titlesOf(m_book, drafts)));
    emit changed(m_elementId);
    for (const QString& id : drafts) {
        emit changed(id);
    }
}

}  // namespace kalahari::gui
