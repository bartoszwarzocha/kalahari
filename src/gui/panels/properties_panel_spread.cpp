// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_spread.cpp
/// @brief PropertiesPanel: a spread on the page of an element – its settings in short and its pages
///        in the book

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/project_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/widgets/length_spin_box.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPalette>
#include <QString>

#include <optional>

namespace kalahari::gui {

QGroupBox* PropertiesPanel::createSpreadGroup(QWidget* parent) {
    // The settings of a spread in short; its card has them (showSpread())
    //: The group of the Properties panel with a spread. In Polish: Rozkładówka
    m_spreadGroup = new QGroupBox(tr("Spread"), parent);
    m_spreadGroup->setObjectName(QStringLiteral("spreadGroup"));
    auto* spreadLayout = properties::groupLayout<QFormLayout>(m_spreadGroup);
    const auto addSpreadRow = [this, spreadLayout](const QString& label) {
        auto* value = new QLabel(m_spreadGroup);
        value->setWordWrap(true);
        value->setTextFormat(Qt::PlainText);
        spreadLayout->addRow(label, value);
        return value;
    };
    //: In Polish: Obraz:
    m_spreadPicture = addSpreadRow(tr("Picture:"));
    m_spreadPicture->setObjectName(QStringLiteral("spreadPictureLabel"));
    //: Where the picture of a spread lies. In Polish: Zajmuje:
    m_spreadArea = addSpreadRow(tr("Takes:"));
    //: How the picture fits its area. In Polish: Dopasowanie:
    m_spreadFit = addSpreadRow(tr("Fit:"));
    //: In Polish: Zapas na grzbiet:
    m_spreadGutter = addSpreadRow(tr("Room at the spine:"));
    //: In Polish: Ustawienia są na karcie, obok rozkładówki.
    auto* spreadHint = new QLabel(tr("The settings are on the card, beside the spread."),
                                  m_spreadGroup);
    spreadHint->setWordWrap(true);
    spreadHint->setForegroundRole(QPalette::PlaceholderText);
    spreadLayout->addRow(spreadHint);
    m_spreadGroup->hide();

    // A spread changed on its card: its group here
    connect(&m_book, &core::ProjectManager::spreadChanged, this,
            [this](const QString& elementId) {
                const core::ProjectElement* element = m_book.findElement(elementId);
                if (elementId == m_currentChapterId && currentPage() == Page::Chapter &&
                    element != nullptr) {
                    showSpread(*element);
                }
            });
    return m_spreadGroup;
}

void PropertiesPanel::setPageNumbers(const BookPageNumbers* pages) {
    m_pageNumbers = pages;
    if (pages != nullptr) {
        connect(pages, &BookPageNumbers::counted, this, [this]() {
            if (currentPage() == Page::Chapter) {
                showChapterPages();
            }
        });
    }
}

void PropertiesPanel::showSpread(const core::ProjectElement& element) {
    const core::SpreadData spread = core::ProjectManager::spreadOf(element);
    const core::ProjectElement* picture =
        spread.picture.isEmpty() ? nullptr : m_book.findElement(spread.picture);
    QString pictureName;
    if (picture == nullptr) {
        //: A spread without a picture. In Polish: brak
        pictureName = tr("none");
    } else {
        pictureName = picture->title.isEmpty() ? picture->file : picture->title;
    }
    m_spreadPicture->setText(pictureName);
    m_spreadArea->setText(spread.toEdges()
                              //: In Polish: do krawędzi papieru
                              ? tr("to the edges of the paper")
                              //: In Polish: w marginesach
                              : tr("within the margins"));
    m_spreadFit->setText(spread.fills()
                             //: In Polish: wypełnij
                             ? tr("fill")
                             //: In Polish: cały obraz
                             : tr("the whole picture"));
    m_spreadGutter->setText(lengthText(spread.gutter, LengthUnit::Millimeters));
}

void PropertiesPanel::showChapterPages() {
    const core::ProjectElement* element =
        m_currentChapterId.isEmpty() ? nullptr : m_book.findElement(m_currentChapterId);
    if (element == nullptr || !core::ProjectManager::isSpread(*element)) {
        return;
    }
    const std::optional<TextFirstPage> first =
        m_pageNumbers != nullptr ? m_pageNumbers->firstPageOf(m_currentChapterId) : std::nullopt;
    m_chapterPagesLabel->setText(
        first ? QStringLiteral("%1–%2").arg(first->index + 1).arg(first->index + 2)
              //: The pages of a spread before the pages of the book are counted (in the Page
              //: Layout view or on the card of a spread). In Polish: jeszcze nie policzone
              : tr("not counted yet"));
}

}  // namespace kalahari::gui
