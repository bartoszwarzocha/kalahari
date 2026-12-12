// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file print_book_dialog_sections.cpp
/// @brief File > Print: its sections - how they are made, the notes under them and the
///        summaries in their headers; the driver, paper and quality of the printer; the page of
///        the book

#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/book_export.h"
#include "kalahari/editor/book_pages.h"
#include "kalahari/editor/book_print.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/dialogs/book_output_dialog.h"
#include "kalahari/gui/dialogs/book_output_parts.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/print_book_dialog.h"
#include "kalahari/gui/widgets/collapsible_section.h"
#include "kalahari/gui/widgets/length_spin_box.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The size of a page of a book its own way, in millimeters: the smallest and the largest
constexpr double MIN_PAGE_SIDE = 50.0;
constexpr double MAX_PAGE_SIDE = 500.0;
/// The largest margin of a page, in millimeters
constexpr double MAX_MARGIN = 100.0;
/// Lengths closer than this are the same, in millimeters
constexpr double SAME_LENGTH = 1e-6;

/// The margins of the page and their settings, in the order of PrintBookDialog::Margin
constexpr std::array MARGIN_KEYS{
    "editor.margins.pageTop",   "editor.margins.pageBottom", "editor.margins.pageLeft",
    "editor.margins.pageRight", "editor.margins.pageInner",  "editor.margins.pageOuter"};

/// A quality of a printer as the list shows it: "600 dpi", "600 x 1200 dpi"
QString qualityName(const QSize& quality) {
    return quality.width() == quality.height()
               //: A quality of a printer; %1: its dots per inch. In Polish: %1 dpi
               ? PrintBookDialog::tr("%1 dpi").arg(quality.width())
               //: A quality of a printer; %1 and %2: its dots per inch across and down. In
               //: Polish: %1 × %2 dpi
               : PrintBookDialog::tr("%1 x %2 dpi").arg(quality.width()).arg(quality.height());
}

/// The dot between the parts of a summary in the header of a section
QString summaryDot()
{
    return QStringLiteral(" · ");
}

/// Choose the item of @p box of @p data, when it has one
void chooseData(QComboBox* box, const QVariant& data)
{
    if (const int index = box->findData(data); index >= 0) {
        box->setCurrentIndex(index);
    }
}

}  // namespace

QGridLayout* PrintBookDialog::newSection(const QString& title)
{
    auto* each = new CollapsibleSection(title, m_sectionsColumn);
    static_cast<QVBoxLayout*>(m_sectionsColumn->layout())->addWidget(each);
    m_sections.append(each);
    return each->grid();
}

void PrintBookDialog::addBookPageSection()
{
    // The size and the margins of the page of the book: the settings of the editor
    //: A section of the window of the print: the size and the margins of the pages. In
    //: Polish: Strona ks&iążki
    QGridLayout* grid = newSection(tr("Boo&k Page"));
    QWidget* page = grid->parentWidget();
    m_pageSizeBox = new QComboBox(page);
    //: A size of the page of the book. In Polish: A4 (210 × 297 mm)
    m_pageSizeBox->addItem(tr("A4 (210 x 297 mm)"), QStringLiteral("A4"));
    //: A size of the page of the book. In Polish: A5 (148 × 210 mm)
    m_pageSizeBox->addItem(tr("A5 (148 x 210 mm)"), QStringLiteral("A5"));
    //: A size of the page of the book. In Polish: B5 (176 × 250 mm)
    m_pageSizeBox->addItem(tr("B5 (176 x 250 mm)"), QStringLiteral("B5"));
    //: A size of the page of the book. In Polish: 6 × 9 cali (152 × 229 mm)
    m_pageSizeBox->addItem(tr("6 x 9 in (152 x 229 mm)"), QStringLiteral("6x9"));
    //: A size of the page of the book. In Polish: Letter (8,5 × 11 cali)
    m_pageSizeBox->addItem(tr("Letter (8.5 x 11 in)"), QStringLiteral("Letter"));
    //: A size of the page of the book. In Polish: Legal (8,5 × 14 cali)
    m_pageSizeBox->addItem(tr("Legal (8.5 x 14 in)"), QStringLiteral("Legal"));
    //: A size of the page of the book of its own. In Polish: Własny
    m_pageSizeBox->addItem(tr("Custom"), QStringLiteral("Custom"));
    m_pageSizeBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //: In Polish: Ro&zmiar:
    addRow(grid, tr("Si&ze:"), newLine(page, {m_pageSizeBox}))->setBuddy(m_pageSizeBox);
    m_pageWidthBox = new LengthSpinBox(LengthUnit::Millimeters, MIN_PAGE_SIDE, MAX_PAGE_SIDE, page);
    m_pageHeightBox =
        new LengthSpinBox(LengthUnit::Millimeters, MIN_PAGE_SIDE, MAX_PAGE_SIDE, page);
    //: The width of a page of its own size. In Polish: Sz&erokość:
    addRow(grid, tr("Wi&dth:"), m_pageWidthBox);
    //: The height of a page of its own size. In Polish: Wy&sokość:
    addRow(grid, tr("&Height:"), m_pageHeightBox);

    // The margins two in a row, in the order of Settings: the top and the bottom one, the
    // left and the right one (or the inner and the outer one)
    auto* margins = new QWidget(page);
    auto* marginsLayout = new QGridLayout(margins);
    marginsLayout->setContentsMargins(0, 0, 0, 0);
    const std::array<std::pair<Margin, QString>, 6> labels = {{
        //: A margin of the page. In Polish: &Górny
        {Margin::Top, tr("&Top")},
        //: A margin of the page. In Polish: Doln&y
        {Margin::Bottom, tr("B&ottom")},
        //: A margin of the page. In Polish: Le&wy
        {Margin::Left, tr("Le&ft")},
        //: A margin of the page. In Polish: &Prawy
        {Margin::Right, tr("&Right")},
        //: A margin of the page at the binding. In Polish: Wewnę&trzny
        {Margin::Inner, tr("&Inner")},
        //: A margin of the page at the edge. In Polish: Zewnęt&rzny
        {Margin::Outer, tr("O&uter")},
    }};
    for (const auto& [margin, text] : labels) {
        auto* field = new LengthSpinBox(LengthUnit::Millimeters, 0.0, MAX_MARGIN, margins);
        auto* label = new QLabel(text, margins);
        label->setBuddy(field);
        // The inner one where the left one is: one of them shows
        int place = 0;
        switch (margin) {
            case Margin::Top:
                place = 0;
                break;
            case Margin::Bottom:
                place = 1;
                break;
            case Margin::Left:
            case Margin::Inner:
                place = 2;
                break;
            case Margin::Right:
            case Margin::Outer:
                place = 3;
                break;
        }
        marginsLayout->addWidget(label, place / 2, (place % 2) * 2);
        marginsLayout->addWidget(field, place / 2, ((place % 2) * 2) + 1);
        m_marginBoxes.append(field);
        const std::string key = MARGIN_KEYS.at(m_marginBoxes.size() - 1);
        connect(field, &QDoubleSpinBox::valueChanged, this, [field, key]() {
            core::SettingsManager::getInstance().set<double>(key, field->storedValue());
        });
    }
    marginsLayout->setColumnStretch(4, 1);
    //: Over the margins of the page. In Polish: Marginesy
    grid->addWidget(newRemark(page, tr("Margins")), grid->rowCount(), 0, 1, 2);
    grid->addWidget(margins, grid->rowCount(), 0, 1, 2);
    //: Mirror margins of the page. In Polish: L&ustrzane marginesy (lewe i prawe strony)
    m_mirrorBox = new QCheckBox(tr("&Mirror margins (left and right pages)"), page);
    grid->addWidget(m_mirrorBox, grid->rowCount(), 0, 1, 2);
    // Under the whole section, as the remarks over its parts
    FieldNote shared;
    shared.widget = newNote(page, &shared.icon, &shared.text);
    grid->addWidget(shared.widget, grid->rowCount(), 0, 1, 2);
    //: Under the page of the book in the window of the print. In Polish: Te same ustawienia
    //: co Ustawienia › Edytor › Strony i marginesy: zmiana dotyczy też widoku stron i eksportu
    //: do PDF.
    showNote(shared,
             tr("The same settings as Settings › Editor › Pages and Margins: a change changes "
                "also the view of the pages and the export to PDF."),
             QStringLiteral("common.warning"));
    endTab(grid);

    connect(m_pageSizeBox, &QComboBox::currentIndexChanged, this, [this]() {
        core::SettingsManager::getInstance().set<std::string>(
            "editor.page.size", m_pageSizeBox->currentData().toString().toStdString());
        showBookPage();
    });
    connect(m_pageWidthBox, &QDoubleSpinBox::valueChanged, this, [this]() {
        core::SettingsManager::getInstance().set<double>("editor.page.customWidth",
                                                         m_pageWidthBox->storedValue());
    });
    connect(m_pageHeightBox, &QDoubleSpinBox::valueChanged, this, [this]() {
        core::SettingsManager::getInstance().set<double>("editor.page.customHeight",
                                                         m_pageHeightBox->storedValue());
    });
    connect(m_mirrorBox, &QCheckBox::toggled, this, [this](bool mirrored) {
        core::SettingsManager::getInstance().set<bool>("editor.margins.mirrorEnabled",
                                                       mirrored);
        showBookPage();
    });
}

CollapsibleSection* PrintBookDialog::section(Section which) const
{
    const auto index = static_cast<qsizetype>(which);
    return index < m_sections.size() ? m_sections.at(index) : nullptr;
}

LengthSpinBox* PrintBookDialog::marginBox(Margin margin) const
{
    const auto index = static_cast<qsizetype>(margin);
    return index < m_marginBoxes.size() ? m_marginBoxes.at(index) : nullptr;
}

QString PrintBookDialog::sectionNote(const FieldNote& note) const
{
    for (const QWidget* each = note.widget->parentWidget(); each != nullptr;
         each = each->parentWidget()) {
        if (const auto* section = qobject_cast<const CollapsibleSection*>(each)) {
            return note.widget->isVisibleTo(section->body()) ? note.text->text() : QString();
        }
    }
    return noteText(note);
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

void PrintBookDialog::showBookPage()
{
    if (m_pageSizeBox == nullptr) {
        return;
    }
    const auto& settings = core::SettingsManager::getInstance();
    const QString size = QString::fromStdString(settings.get<std::string>("editor.page.size"));
    const bool mirrored = settings.get<bool>("editor.margins.mirrorEnabled");
    const LengthUnit unit = currentLengthUnit();
    {
        const QSignalBlocker blocker(m_pageSizeBox);
        m_pageSizeBox->setCurrentIndex(std::max(0, m_pageSizeBox->findData(size)));
    }
    // A field that already shows its value stays as it is, so that its text does not change
    // while it is typed
    const auto show = [unit](LengthSpinBox* field, double value) {
        if (field->displayUnit() == unit && std::abs(field->storedValue() - value) < SAME_LENGTH) {
            return;
        }
        const QSignalBlocker blocker(field);
        field->setDisplayUnit(unit);
        field->setStoredValue(value);
    };
    show(m_pageWidthBox, settings.get<double>("editor.page.customWidth"));
    show(m_pageHeightBox, settings.get<double>("editor.page.customHeight"));
    for (qsizetype i = 0; i < m_marginBoxes.size(); ++i) {
        show(m_marginBoxes.at(i),
             settings.get<double>(MARGIN_KEYS.at(static_cast<size_t>(i))));
    }
    {
        const QSignalBlocker blocker(m_mirrorBox);
        m_mirrorBox->setChecked(mirrored);
    }
    // The width and the height for a size of its own; the inner and the outer margin for
    // mirror margins, else the left and the right one
    const bool custom = m_pageSizeBox->currentData().toString() == QLatin1String("Custom");
    setRowVisible(m_pageWidthBox, custom);
    setRowVisible(m_pageHeightBox, custom);
    for (const auto& [margin, shown] :
         {std::pair{Margin::Left, !mirrored}, std::pair{Margin::Right, !mirrored},
          std::pair{Margin::Inner, mirrored}, std::pair{Margin::Outer, mirrored}}) {
        LengthSpinBox* field = marginBox(margin);
        field->setVisible(shown);
        for (QLabel* label : field->parentWidget()->findChildren<QLabel*>()) {
            if (label->buddy() == field) {
                label->setVisible(shown);
            }
        }
    }
}

void PrintBookDialog::showSummaries()
{
    if (m_layoutTimer == nullptr) {
        return;  // the window is not made yet
    }
    const Choice now = choice();
    section(Section::Printer)->setSummary(printerSummary(now));
    section(Section::Content)->setSummary(contentSummary(now));
    section(Section::Pages)->setSummary(pagesSummary(now));
    section(Section::Sheet)->setSummary(sheetSummary(now));
    section(Section::BookPage)->setSummary(bookPageSummary());
    section(Section::Look)->setSummary(lookSummary(now));
}

QString PrintBookDialog::printerSummary(const Choice& now) const
{
    const Printer* printer = currentPrinter();
    if (printer == nullptr) {
        //: The summary of the section of the printer without one. In Polish: Brak drukarki
        return tr("No printer");
    }
    if (now.copies > 1) {
        //: The summary of the section of the printer; %1: the printer, %n: the copies, more
        //: than one. In Polish: %1 · %n kopie / kopii
        return tr("%1 · %n copies", nullptr, now.copies).arg(printer->name);
    }
    return printer->name;
}

QString PrintBookDialog::contentSummary(const Choice& now) const
{
    QString content;
    switch (now.content) {
        case Content::Front:
            //: The summary of what prints. In Polish: Tekst na wierzchu
            content = tr("Text in front");
            break;
        case Content::Book:
            //: The summary of what prints. In Polish: Cała książka
            content = tr("Whole book");
            break;
        case Content::Chosen:
            //: The summary of what prints. In Polish: %n wybrany tekst / wybrane teksty /
            //: wybranych tekstów
            content = tr("%n chosen texts", nullptr, static_cast<int>(now.chosen.size()));
            break;
        case Content::Set:
            //: The summary of what prints. In Polish: Zestaw dla wydawnictwa
            content = tr("Set for the publisher");
            break;
    }
    if (volumeBox() != nullptr && now.content != Content::Front) {
        content += summaryDot() + volumeBox()->currentText();
    }
    return content;
}

QString PrintBookDialog::pagesSummary(const Choice& now) const
{
    QString pages;
    switch (now.range) {
        case PageRange::All:
            //: The summary of the pages: all of them. In Polish: Wszystkie
            pages = tr("All");
            break;
        case PageRange::Current:
            pages = m_currentButton->text().remove(QLatin1Char('&'));
            break;
        case PageRange::Typed:
            //: The summary of the pages: a range; %1: as typed. In Polish: Zakres: %1
            pages = tr("Range: %1").arg(now.rangeText.trimmed());
            break;
    }
    if (now.parity == editor::PageParity::Odd) {
        //: The summary of the pages: the odd ones. In Polish: tylko nieparzyste
        pages += summaryDot() + tr("odd only");
    } else if (now.parity == editor::PageParity::Even) {
        //: The summary of the pages: the even ones. In Polish: tylko parzyste
        pages += summaryDot() + tr("even only");
    }
    if (now.reverse) {
        //: The summary of the pages: in the reverse order. In Polish: od końca
        pages += summaryDot() + tr("from the end");
    }
    return pages;
}

QString PrintBookDialog::sheetSummary(const Choice& now) const
{
    const QString dot = summaryDot();
    QString sheet = m_paperBox->currentText();
    switch (now.sheet.layout) {
        case editor::SheetLayout::OnePage:
            //: The summary of the sheet. In Polish: jedna strona
            sheet += dot + tr("one page") + dot;
            if (now.sheet.fit) {
                //: The summary of the sheet: the page fitted to it. In Polish: dopasowana
                sheet += tr("fitted");
            } else {
                //: The summary of the sheet: the page of its own size. In Polish: rzeczywisty
                //: rozmiar
                sheet += tr("actual size");
            }
            break;
        case editor::SheetLayout::TwoPages:
            //: The summary of the sheet. In Polish: dwie strony obok siebie
            sheet += dot + tr("two pages side by side");
            break;
        case editor::SheetLayout::Booklet:
            //: The summary of the sheet. In Polish: broszura
            sheet += dot + tr("booklet");
            break;
    }
    if (twoSided()) {
        //: The summary of the sheet: printed on both sides. In Polish: dwustronnie
        sheet += dot + tr("two-sided");
    }
    return sheet;
}

QString PrintBookDialog::bookPageSummary()
{
    const auto& settings = core::SettingsManager::getInstance();
    const LengthUnit unit = currentLengthUnit();
    const auto length = [&settings, unit](const char* key) {
        return lengthText(settings.get<double>(key), unit);
    };
    const bool mirrored = settings.get<bool>("editor.margins.mirrorEnabled");
    const QStringList margins = {
        length("editor.margins.pageTop"), length("editor.margins.pageBottom"),
        length(mirrored ? "editor.margins.pageInner" : "editor.margins.pageLeft"),
        length(mirrored ? "editor.margins.pageOuter" : "editor.margins.pageRight")};
    const bool same = std::ranges::all_of(margins, [&margins](const QString& each) {
        return each == margins.constFirst();
    });
    //: The summary of the page of the book: its margins; %1: one length, or the top, the
    //: bottom, the left and the right one. In Polish: marginesy %1
    const QString marginsText =
        tr("margins %1").arg(same ? margins.constFirst() : margins.join(QStringLiteral(" / ")));
    return pageSizeName() + summaryDot() + marginsText;
}

QString PrintBookDialog::lookSummary(const Choice& now) const
{
    QString font = fontBox()->currentData().toString();
    if (font.isEmpty()) {
        font = QString::fromStdString(
            core::SettingsManager::getInstance().get<std::string>("editor.fontFamily"));
    }
    if (now.runningHead == editor::RunningHead::None) {
        //: The summary of the look of the text. In Polish: bez żywej paginy
        return font + summaryDot() + tr("no running head");
    }
    //: The summary of the look of the text. In Polish: żywa pagina
    return font + summaryDot() + tr("running head");
}

void PrintBookDialog::showSpreadNote(const editor::SheetSide& shown, editor::SheetLayout layout)
{
    const editor::BookPages* pages = m_laidOut.pages.get();
    const std::vector<editor::PageSpread> none;
    const std::vector<editor::PageSpread>& spreads = pages != nullptr ? pages->spreads() : none;
    const auto has = [&shown](int page) {
        return std::ranges::find(shown, page) != shown.cend();
    };
    // The spread with a page on the side shown
    const auto onSide =
        std::ranges::find_if(spreads, [&has](const editor::PageSpread& spread) {
            return has(spread.page) || has(spread.page + 1);
        });
    const bool chosen =
        std::ranges::any_of(spreads, [this](const editor::PageSpread& spread) {
            return std::ranges::find(m_chosenPages, spread.page) !=
                   m_chosenPages.cend();
        });
    m_spreadButton->setVisible(chosen);
    QString text;
    QString icon;
    if (chosen && layout == editor::SheetLayout::Booklet) {
        //: Under the pages on a sheet, for a book with a spread. In Polish: W broszurze
        //: połówki rozkładówki leżą na różnych kartkach; po złożeniu stykają się w grzbiecie,
        //: tak jak w drukarni.
        text = tr("In a booklet the halves of a spread lie on different sheets; folded, they "
                  "meet at the spine, as at a print shop.");
    } else if (onSide != spreads.cend() && layout == editor::SheetLayout::TwoPages) {
        const QString title = literal(onSide->title);
        if (has(onSide->page) && has(onSide->page + 1)) {
            //: %1: the title of the spread. In Polish: Obie strony rozkładówki „%1” są na tej
            //: kartce.
            text = tr("Both pages of the spread \"%1\" are on this sheet.").arg(title);
        } else {
            //: %1: the title of the spread, %2 and %3: its pages. In Polish: Rozkładówka „%1”
            //: trafia na dwie kartki: strony %2 i %3 nie leżą obok siebie.
            text = tr("The spread \"%1\" goes onto two sheets: pages %2 and %3 do not lie side "
                      "by side.")
                       .arg(title, pageNumber(onSide->page), pageNumber(onSide->page + 1));
            icon = QStringLiteral("common.warning");
        }
    }
    showNote(m_spreadNote, text, icon);
}

}  // namespace kalahari::gui::dialogs
