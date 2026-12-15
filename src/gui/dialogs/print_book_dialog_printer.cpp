// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file print_book_dialog_printer.cpp
/// @brief File > Print: the printer chosen and the fields that follow it - its state, the ways
///        of both sides, the colors, the papers, the sources and the qualities; the window of
///        its driver; the paper as it lies and where the printer prints on it

#include "kalahari/editor/book_pages.h"  // IWYU pragma: keep (BookPages complete for paperSize())
#include "kalahari/editor/book_print.h"
#include "kalahari/gui/dialogs/print_book_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLatin1Char>
#include <QMarginsF>
#include <QPageSize>
#include <QPointF>
#include <QPushButton>
#include <QRadioButton>
#include <QRectF>
#include <QSignalBlocker>
#include <QSize>
#include <QSizeF>
#include <QSpinBox>
#include <QString>
#include <QVariant>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The state of a printer as the line under the list of the printers says it
QString stateName(PrintBookDialog::PrinterState state)
{
    QString name;
    switch (state) {
        case PrintBookDialog::PrinterState::Ready:
            //: The state of a printer. In Polish: Gotowa
            name = PrintBookDialog::tr("Ready");
            break;
        case PrintBookDialog::PrinterState::Printing:
            //: The state of a printer. In Polish: Drukuje
            name = PrintBookDialog::tr("Printing");
            break;
        case PrintBookDialog::PrinterState::Stopped:
            //: The state of a printer. In Polish: Zatrzymana
            name = PrintBookDialog::tr("Stopped");
            break;
        case PrintBookDialog::PrinterState::Error:
            //: The state of a printer. In Polish: Błąd
            name = PrintBookDialog::tr("Error");
            break;
    }
    return name;
}

/// The line under the list of the printers for @p printer: its state, its color, its sides
QString printerDescription(const PrintBookDialog::Printer& printer)
{
    //: Under the list of the printers; %1: its state, %2: its color, %3: its sides. In
    //: Polish: %1 · %2 · %3
    return PrintBookDialog::tr("%1 · %2 · %3")
        .arg(stateName(printer.state),
             printer.color
                 //: The color of a printer. In Polish: kolorowa
                 ? PrintBookDialog::tr("color")
                 //: The color of a printer. In Polish: czarno-biała
                 : PrintBookDialog::tr("black and white"),
             printer.duplex
                 //: The sides of a printer. In Polish: drukuje dwustronnie
                 ? PrintBookDialog::tr("prints on both sides")
                 //: The sides of a printer. In Polish: drukuje jednostronnie
                 : PrintBookDialog::tr("prints on one side"));
}

/// A quality of a printer as the list shows it: "600 dpi", "600 x 1200 dpi"
QString qualityName(const QSize& quality) {
    return quality.width() == quality.height()
               //: A quality of a printer; %1: its dots per inch. In Polish: %1 dpi
               ? PrintBookDialog::tr("%1 dpi").arg(quality.width())
               //: A quality of a printer; %1 and %2: its dots per inch across and down. In
               //: Polish: %1 × %2 dpi
               : PrintBookDialog::tr("%1 x %2 dpi").arg(quality.width()).arg(quality.height());
}

/// Choose the item of @p box of @p data, when it has one
void chooseData(QComboBox* box, const QVariant& data)
{
    if (const int index = box->findData(data); index >= 0) {
        box->setCurrentIndex(index);
    }
}

}  // namespace

const PrintBookDialog::Printer* PrintBookDialog::currentPrinter() const
{
    const int index = m_printerBox->currentIndex();
    return index >= 0 && index < m_printers.size() ? &m_printers.at(index) : nullptr;
}

void PrintBookDialog::showPrinter()
{
    const Printer* printer = currentPrinter();
    if (printer == nullptr) {
        //: Under the list of the printers, when the system has none. In Polish: System nie ma
        //: drukarki: dodaj ją w ustawieniach systemu.
        showNote(m_printerNote,
                 tr("The system has no printer: add one in the settings of the system."),
                 QStringLiteral("common.warning"));
    } else {
        showNote(m_printerNote, printerDescription(*printer),
                 printer->state == PrinterState::Error ? QStringLiteral("common.warning")
                                                       : QString());
    }

    showDuplexChoices(printer);
    showSourcesAndQualities(printer);

    // The window of the driver: where the system has one
    m_driverButton->setEnabled(printer != nullptr && m_driverWindow != nullptr);
    if (m_driverWindow != nullptr) {
        //: The tooltip of Printer Properties... In Polish: Okno sterownika drukarki: jego
        //: własne ustawienia, np. rodzaj papieru i oszczędzanie tonera
        m_driverButton->setToolTip(tr("The window of the printer's driver: its own settings, "
                                      "as the type of paper and saving the toner"));
    } else {
        //: The tooltip of Printer Properties... without such a window. In Polish: Okno
        //: sterownika drukarki jest dostępne tylko w Windows.
        m_driverButton->setToolTip(tr("The window of the printer's driver is there only on "
                                      "Windows."));
    }

    showColors(printer);
    showPapers(printer);
    showDuplex();
}

void PrintBookDialog::showDuplexChoices(const Printer* printer)
{
    // Both sides: by the printer, or by hand; the printer's way at first
    const QSignalBlocker blocker(m_duplexBox);
    const auto was = static_cast<Duplex>(m_duplexBox->currentData().toInt());
    const bool printerTurns = printer != nullptr && printer->duplex;
    m_duplexBox->clear();
    //: Two-sided printing. In Polish: Nie
    m_duplexBox->addItem(tr("No"), static_cast<int>(Duplex::None));
    if (printerTurns) {
        //: Two-sided printing. In Polish: Wzdłuż dłuższej krawędzi
        m_duplexBox->addItem(tr("Along the long edge"), static_cast<int>(Duplex::LongEdge));
        //: Two-sided printing. In Polish: Wzdłuż krótszej krawędzi
        m_duplexBox->addItem(tr("Along the short edge"), static_cast<int>(Duplex::ShortEdge));
    } else {
        //: Two-sided printing without a printer that does it. In Polish: Ręcznie – program
        //: poprosi o odwrócenie kartek
        m_duplexBox->addItem(tr("By hand – Kalahari asks to turn the sheets over"),
                             static_cast<int>(Duplex::Manual));
    }
    // The writer's choice when this printer has it, else the printer's own way
    int index = m_duplexBox->findData(static_cast<int>(was));
    if (index < 0 || was == Duplex::None) {
        index = printerTurns ? 1 : 0;
    }
    m_duplexBox->setCurrentIndex(index);
    m_ownDuplex = static_cast<Duplex>(m_duplexBox->currentData().toInt());
}

void PrintBookDialog::showColors(const Printer* printer)
{
    // Only gray for a black and white printer
    const QSignalBlocker blocker(m_colorBox);
    m_colorBox->clear();
    if (printer == nullptr || printer->color) {
        //: The color of the print. In Polish: Kolorowo
        m_colorBox->addItem(tr("In color"), true);
    }
    //: The color of the print. In Polish: W odcieniach szarości
    m_colorBox->addItem(tr("In shades of gray"), false);
    m_colorBox->setCurrentIndex(0);
}

void PrintBookDialog::showPapers(const Printer* printer)
{
    // Its own paper at first
    const QSignalBlocker blocker(m_paperBox);
    m_paperBox->clear();
    if (printer != nullptr) {
        int start = 0;
        for (int i = 0; i < printer->papers.size(); ++i) {
            m_paperBox->addItem(printer->papers.at(i).name(), i);
            if (printer->papers.at(i).isEquivalentTo(printer->paper)) {
                start = i;
            }
        }
        m_paperBox->setCurrentIndex(start);
    }
    m_paperBox->setEnabled(m_paperBox->count() > 0);
}

void PrintBookDialog::showSourcesAndQualities(const Printer* printer)
{
    // The paper sources and the qualities the system lists, the printer's own at first; none:
    // the rows go
    {
        const QSignalBlocker blocker(m_sourceBox);
        m_sourceBox->clear();
        if (printer != nullptr) {
            for (const PaperSource& source : printer->sources) {
                m_sourceBox->addItem(source.name, source.id);
            }
            m_sourceBox->setCurrentIndex(std::max(0, m_sourceBox->findData(printer->source)));
        }
        setRowVisible(m_sourceBox->parentWidget(), m_sourceBox->count() > 0);
    }
    {
        const QSignalBlocker blocker(m_qualityBox);
        m_qualityBox->clear();
        if (printer != nullptr && !printer->qualities.isEmpty()) {
            //: The quality of the print as the printer sets it. In Polish: Ustawienie drukarki
            m_qualityBox->addItem(tr("As the printer sets it"), QSize());
            for (const QSize& quality : printer->qualities) {
                m_qualityBox->addItem(qualityName(quality), quality);
            }
            m_qualityBox->setCurrentIndex(
                printer->quality.isValid()
                    ? std::max(0, m_qualityBox->findData(printer->quality))
                    : 0);
        }
        setRowVisible(m_qualityBox->parentWidget(), m_qualityBox->count() > 0);
    }
}

void PrintBookDialog::showDuplex()
{
    const Printer* printer = currentPrinter();
    const bool printerTurns = printer != nullptr && printer->duplex;
    const bool booklet = m_bookletButton->isChecked();
    // A booklet prints on both sides, along the short edge; the other sheets as the writer
    // chose
    {
        const QSignalBlocker blocker(m_duplexBox);
        Duplex shown = m_ownDuplex;
        if (booklet) {
            shown = printerTurns ? Duplex::ShortEdge : Duplex::Manual;
        }
        m_duplexBox->setCurrentIndex(std::max(0, m_duplexBox->findData(static_cast<int>(shown))));
    }
    m_duplexBox->setEnabled(!booklet);
    const auto duplex = static_cast<Duplex>(m_duplexBox->currentData().toInt());
    if (booklet && printerTurns) {
        //: Under both sides, for a booklet. In Polish: Broszura drukuje się dwustronnie,
        //: wzdłuż krótszej krawędzi.
        showNote(m_duplexNote, tr("A booklet prints on both sides, along the short edge."));
    } else if (booklet) {
        //: Under both sides, for a booklet without a printer that prints on both sides. In
        //: Polish: Broszura: najpierw przody kartek, potem program poprosi o odwrócenie stosu.
        showNote(m_duplexNote, tr("A booklet: the fronts of the sheets first, then Kalahari asks "
                                  "to turn the stack over."));
    } else if (duplex == Duplex::Manual) {
        //: Under both sides by hand. In Polish: Program wydrukuje przody kartek, a potem
        //: w swoim oknie poprosi o odwrócenie stosu i wydrukuje tyły.
        showNote(m_duplexNote, tr("Kalahari prints the fronts of the sheets, then asks in its own "
                                  "window to turn the stack over, and prints the backs."));
    } else {
        showNote(m_duplexNote, QString());
    }
    showPages();
}

bool PrintBookDialog::twoSided() const
{
    return static_cast<Duplex>(m_duplexBox->currentData().toInt()) != Duplex::None;
}

void PrintBookDialog::setDriverWindow(DriverWindow window)
{
    m_driverWindow = std::move(window);
    showPrinter();
}

void PrintBookDialog::showDriverWindow()
{
    if (!m_driverWindow || currentPrinter() == nullptr) {
        return;
    }
    const std::optional<DriverChoice> chosen = m_driverWindow(choice(), this);
    if (chosen) {
        dropFailure();
        showDriverChoice(*chosen);
    }
}

void PrintBookDialog::showDriverChoice(const DriverChoice& chosen)
{
    m_driverSettings = chosen.settings;
    choosePaper(chosen.paper);
    if (chosen.copies > 0) {
        m_copiesBox->setValue(std::min(chosen.copies, MAX_COPIES));
    }
    if (chosen.collate) {
        m_collateBox->setChecked(*chosen.collate);
    }
    if (chosen.color) {
        chooseData(m_colorBox, *chosen.color);
    }
    // A booklet keeps its way of both sides
    if (chosen.duplex && !m_bookletButton->isChecked()) {
        chooseData(m_duplexBox, static_cast<int>(*chosen.duplex));
    }
    if (chosen.source >= 0) {
        chooseData(m_sourceBox, chosen.source);
    }
    if (chosen.quality.isValid()) {
        chooseData(m_qualityBox, chosen.quality);
    }
    showPages();
}

void PrintBookDialog::choosePaper(const QPageSize& paper)
{
    const Printer* printer = currentPrinter();
    if (!paper.isValid() || printer == nullptr) {
        return;
    }
    for (int i = 0; i < m_paperBox->count(); ++i) {
        const int index = m_paperBox->itemData(i).toInt();
        if (index >= 0 && index < printer->papers.size() &&
            printer->papers.at(index).isEquivalentTo(paper)) {
            m_paperBox->setCurrentIndex(i);
            return;
        }
    }
}

QSizeF PrintBookDialog::paperSize() const
{
    const Choice now = choice();
    const QSizeF paper = now.paper.size(QPageSize::Point);
    const QSizeF page = m_laidOut.pages != nullptr ? m_laidOut.pages->pageSize() : QSizeF();
    return editor::sheetSideways(now.sheet, page) ? paper.transposed() : paper;
}

QRectF PrintBookDialog::printableRect() const
{
    const QRectF paper(QPointF(0, 0), paperSize());
    const Printer* printer = currentPrinter();
    if (printer == nullptr || !printer->margins) {
        return paper;
    }
    const Choice now = choice();
    const bool sideways = paper.width() > paper.height();
    const QString key = printer->name + QLatin1Char('\n') + now.paper.key() +
                        (sideways ? QStringLiteral("\nsideways") : QString());
    auto found = m_margins.constFind(key);
    if (found == m_margins.constEnd()) {
        found = m_margins.insert(key, printer->margins(now.paper, sideways));
    }
    return paper.marginsRemoved(*found);
}

}  // namespace kalahari::gui::dialogs
