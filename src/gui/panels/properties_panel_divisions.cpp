// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_divisions.cpp
/// @brief PropertiesPanel: the pages of a section of the book and of a part in it – their counts
///        and materials

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/panels/linked_materials_box.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLatin1String>
#include <QString>
#include <QVBoxLayout>

#include <initializer_list>
#include <optional>

namespace kalahari::gui {

QFormLayout* PropertiesPanel::addCounts(QVBoxLayout* layout, Counts& counts,
                                       const QString& statusTitle) {
    QWidget* parent = layout->parentWidget();
    auto* statsGroup = new QGroupBox(tr("Statistics"), parent);
    auto* statsLayout = properties::groupLayout<QFormLayout>(statsGroup);
    // The main texts of the book (chapters, stories...), or every element; their words
    counts.texts = new QLabel(properties::numberText(0), statsGroup);
    counts.textsTitle = new QLabel(statsGroup);
    statsLayout->addRow(counts.textsTitle, counts.texts);
    counts.words = new QLabel(properties::numberText(0), statsGroup);
    statsLayout->addRow(tr("Total Words:"), counts.words);
    layout->addWidget(statsGroup);

    auto* statusGroup = new QGroupBox(statusTitle, parent);
    auto* statusLayout = properties::groupLayout<QFormLayout>(statusGroup);
    counts.drafts = new QLabel(properties::numberText(0), statusGroup);
    counts.drafts->setToolTip(tr("Number of elements with Draft status"));
    statusLayout->addRow(tr("Draft:"), counts.drafts);
    counts.revisions = new QLabel(properties::numberText(0), statusGroup);
    counts.revisions->setToolTip(tr("Number of elements with Revision status"));
    statusLayout->addRow(tr("Revision:"), counts.revisions);
    counts.finals = new QLabel(properties::numberText(0), statusGroup);
    counts.finals->setToolTip(tr("Number of elements with Final status"));
    statusLayout->addRow(tr("Final:"), counts.finals);
    layout->addWidget(statusGroup);
    return statsLayout;
}

void PropertiesPanel::showCounts(const Counts& counts, const core::TextStatistics& statistics,
                                 int texts) {
    int draftCount = 0;
    int revisionCount = 0;
    int finalCount = 0;
    for (const auto& [status, number] : statistics.statuses) {
        if (status == QLatin1String("revision")) {
            revisionCount += number;
        } else if (status == QLatin1String("final")) {
            finalCount += number;
        } else {
            draftCount += number;
        }
    }

    counts.texts->setText(properties::numberText(texts));
    counts.words->setText(properties::numberText(statistics.words));
    counts.drafts->setText(properties::numberText(draftCount));
    counts.revisions->setText(properties::numberText(revisionCount));
    counts.finals->setText(properties::numberText(finalCount));
}

QWidget* PropertiesPanel::createDivisionPage(DivisionPage& division) {
    const properties::ScrollPage page = properties::scrollPage();
    // The name of the section or the title of the part, over its counts: the main texts of
    // the book in it, or the elements of the front and the back section (populateSectionFields(),
    // populatePartFields())
    division.title = properties::pageTitle(page.content);
    page.layout->addWidget(division.title);
    addCounts(page.layout, division.counts, tr("Status Breakdown"));
    // The materials about it (showSectionMaterials(), showPartMaterials())
    division.materials = createMaterialsBox(page.content);
    page.layout->addWidget(division.materials);
    page.layout->addStretch(1);
    return page.page;
}

void PropertiesPanel::showSectionProperties(core::BookPlace place) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showSectionProperties() - Section: {}",
                 core::bookPlaceName(place).toStdString());

    forgetShown();
    m_currentSection = place;
    populateSectionFields(place);
    showSectionMaterials();
    showPage(Page::Section);
}

void PropertiesPanel::showPartProperties(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showPartProperties() - Part: {}", partId.toStdString());

    forgetShown();
    m_currentPartId = partId;
    populatePartFields(partId);
    showPartMaterials();
    showPage(Page::Part);
}

void PropertiesPanel::populateSectionFields(core::BookPlace place) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populateSectionFields() - Section: {}",
                 core::bookPlaceName(place).toStdString());

    auto& pm = m_book;
    const core::ProjectBook* book = pm.book();
    if (book == nullptr) {
        logger.warn("PropertiesPanel: No project open, cannot populate section fields");
        return;
    }

    // The section, with the name the book gives it, and its elements
    m_sectionPage.title->setText(book->sectionName(place));

    // Text elements of the section, with those in its parts. The main section counts the main
    // texts of the book (its chapters, stories...), the front and the back one their elements
    // (a title page, an afterword)
    const core::TextStatistics statistics =
        pm.statisticsOf(pm.project()->elementsIn(place, pm.currentBookIndex()));
    const core::KindRef mainKind =
        place == core::BookPlace::Main ? pm.mainTextKind() : core::KindRef{};
    if (mainKind) {
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)}};
        //: The number of the main texts of the book: "Stories:". In Polish: {Main:plural}:
        m_sectionPage.counts.textsTitle->setText(core::fillWords(tr("{Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w tej sekcji
        m_sectionPage.counts.texts->setToolTip(
            core::fillWords(tr("Number of {main:plural} in this section"), nouns));
    } else {
        m_sectionPage.counts.textsTitle->setText(tr("Elements:"));
        m_sectionPage.counts.texts->setToolTip(tr("Number of elements in this section"));
    }
    m_sectionPage.counts.words->setToolTip(tr("Total word count in this section"));
    showCounts(m_sectionPage.counts, statistics, statistics.mainTexts(mainKind));

    logger.debug("PropertiesPanel: Section fields populated - {} chapters, {} words",
                 statistics.elements, statistics.words);
}

void PropertiesPanel::populatePartFields(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populatePartFields() - Part: {}", partId.toStdString());

    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("PropertiesPanel: No project open, cannot populate part fields");
        return;
    }

    const core::ProjectElement* part = pm.findElement(partId);
    if (part == nullptr) {
        logger.warn("PropertiesPanel: Part not found: {}", partId.toStdString());
        return;
    }

    m_partPage.title->setText(part->title);

    // Text elements of the part. It counts the main texts of the book (chapters, stories...),
    // and the kind of the part names it: "Number of stories in this division"
    const core::TextStatistics statistics = pm.statisticsOf(part->elements);
    const core::KindRef mainKind = pm.mainTextKind();
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)},
                                                {QStringLiteral("group"), wordsOf(m_book, *part)}};
    const Counts& counts = m_partPage.counts;
    if (mainKind) {
        counts.textsTitle->setText(core::fillWords(tr("{Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w {group:m=tym|f=tej|n=tym|p=tych}
        //: {group:locative}
        counts.texts->setToolTip(core::fillWords(
            tr("Number of {main:plural} in {group:s=this|p=these} {group}"), nouns));
    } else {
        counts.textsTitle->setText(tr("Elements:"));
        //: In Polish: Liczba elementów w {group:m=tym|f=tej|n=tym|p=tych} {group:locative}
        counts.texts->setToolTip(core::fillWords(
            tr("Number of elements in {group:s=this|p=these} {group}"), nouns));
    }
    //: In Polish: Liczba słów w {group:m=tym|f=tej|n=tym|p=tych} {group:locative}
    counts.words->setToolTip(
        core::fillWords(tr("Total word count in {group:s=this|p=these} {group}"), nouns));
    showCounts(counts, statistics, statistics.mainTexts(mainKind));

    logger.debug("PropertiesPanel: Part fields populated - {} chapters, {} words",
                 statistics.elements, statistics.words);
}

void PropertiesPanel::showSectionMaterials() {
    const core::BookProject* project = m_book.project();
    //: In Polish: Brak powiązanych materiałów.
    m_sectionPage.materials->showLinked(project != nullptr && m_currentSection
                                            ? project->sectionLink(*m_currentSection)
                                            : QString(),
                                        tr("No linked materials."));
}

void PropertiesPanel::showPartMaterials() {
    const core::ProjectElement* part = m_book.findElement(m_currentPartId);
    if (part == nullptr) {
        return;
    }
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(m_book, *part)}};
    m_partPage.materials->showLinked(
        m_currentPartId,
        core::fillWords(tr("{Kind:s=This|p=These} {kind} {kind:s=has|p=have} no linked "
                           "materials."),
                        nouns));
}

void PropertiesPanel::refreshPart() {
    if (m_book.findElement(m_currentPartId) != nullptr) {
        populatePartFields(m_currentPartId);
        showPartMaterials();
    } else {
        showProjectProperties();
    }
}

}  // namespace kalahari::gui
