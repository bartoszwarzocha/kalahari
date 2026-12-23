// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file general_pages.cpp
/// @brief Settings pages: General, Appearance > General and Dashboard, Advanced

#include "kalahari/core/recent_books_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panel_tabs.h"
#include "kalahari/gui/panels/dashboard_panel.h"
#include "kalahari/gui/panels/log_panel.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/toolbar_manager.h"
#include "kalahari/gui/widgets/central_tabs.h"

#include <nlohmann/json_fwd.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

#include <utility>

namespace kalahari::gui {

using json = nlohmann::json;

namespace {

/// The range of the font of the program's windows, in points
constexpr int MIN_UI_FONT_SIZE = 8;
constexpr int MAX_UI_FONT_SIZE = 24;

}  // namespace

// ============================================================================
// General
// ============================================================================

GeneralPage::GeneralPage(QWidget* parent)
    : SettingsPage(parent)
{
    QFormLayout* startup = addGroup(tr("Startup"));
    QCheckBox* autoLoad = addCheckBox(startup, tr("Open last book on startup"),
                                      "startup.autoLoadLastProject");
    autoLoad->setToolTip(tr("Automatically open the most recently used book when Kalahari starts"));
    auto* startupBooks = new QComboBox();
    //: Settings > General > Startup: the books open when the program was closed open again,
    //: each in its window. In Polish: Wszystkie, każda w swoim oknie
    startupBooks->addItem(tr("All, each in its own window"), QStringLiteral("all"));
    //: The book opened last opens. In Polish: Tylko ostatnia
    startupBooks->addItem(tr("Only the last one"), QStringLiteral("last"));
    //: In Polish: Książki otwarte w chwili zamknięcia programu otwierają się znów, każda w swoim
    //: oknie, albo tylko książka otwarta ostatnio.
    startupBooks->setToolTip(tr("The books open when Kalahari was closed open again, each in its "
                                "own window, or only the book opened last."));
    //: In Polish: Gdy przy zamknięciu było otwartych kilka książek:
    QLabel* startupBooksLabel =
        addField(startup, tr("When several books were open at closing:"), startupBooks,
                 core::RecentBooksManager::STARTUP_BOOKS_KEY);
    // Only for the books opened at startup
    const auto followAutoLoad = [startupBooks, startupBooksLabel](bool on) {
        startupBooks->setEnabled(on);
        startupBooksLabel->setEnabled(on);
    };
    connect(autoLoad, &QCheckBox::toggled, this, followAutoLoad);
    followAutoLoad(autoLoad->isChecked());

    // The windows of their own of the tabs of the texts (DocumentWindows)
    //: Settings > General: the group of the options of the windows. In Polish: Okna
    QFormLayout* windows = addGroup(tr("Windows"));
    // A book opened while another one is open in the window (DocumentCoordinator)
    auto* otherBook = new QComboBox();
    //: Settings > General > Windows: the question Opening a Book each time. In Polish: Pytaj za
    //: każdym razem
    otherBook->addItem(tr("Ask every time"), QStringLiteral("ask"));
    //: In Polish: Otwieraj w nowym oknie
    otherBook->addItem(tr("Open in a new window"), QStringLiteral("new"));
    //: In Polish: Otwieraj w tym oknie (zamyka otwartą)
    otherBook->addItem(tr("Open in this window (closes the open one)"), QStringLiteral("this"));
    //: In Polish: Gdzie otwiera się książka wybrana, gdy w oknie jest otwarta inna. Ta sama
    //: książka nigdy nie otwiera się dwa razy: jej okno wychodzi na wierzch.
    otherBook->setToolTip(tr("Where a book opens while another one is open in the window. The "
                             "same book never opens twice: its window comes to the front."));
    //: In Polish: Książka otwierana, gdy inna jest otwarta:
    addField(windows, tr("Book opened while another is open:"), otherBook,
             DocumentCoordinator::OTHER_BOOK_KEY);
    // What a tab moved to a window of its own shows, with what it means under the list
    addChoice(windows,
              //: In Polish: Wygląd oderwanego okna:
              tr("Detached window:"),
              //: Settings > General > Windows: a tab moved to a window of its own shows the
              //: menus, the toolbars and the status bar. In Polish: Pełne okno
              {{.text = tr("Full window"), .value = QStringLiteral("full"),
                //: In Polish: Menu, paski narzędzi i pasek stanu, jak w oknie książki.
                .note = tr("The menus, the toolbars and the status bar, as in the book window.")},
               //: The Format toolbar and the status bar. In Polish: Samo pisanie
               {.text = tr("Writing only"), .value = QStringLiteral("writing"),
                //: In Polish: Pasek formatowania i pasek stanu.
                .note = tr("The Format toolbar and the status bar.")}},
              DocumentWindows::LOOK_KEY)
        ->setObjectName(QStringLiteral("detachedWindowLook"));
    auto* detachedClose = new QComboBox();
    //: In Polish: Karty wracają do okna książki
    detachedClose->addItem(tr("Its tabs return to the book window"), QStringLiteral("return"));
    //: In Polish: Teksty się zamykają
    detachedClose->addItem(tr("Its texts close"), QStringLiteral("close"));
    detachedClose->setToolTip(tr("What closing a window of its own of tabs does to its texts; "
                                 "unsaved changes are asked about"));
    //: In Polish: Zamknięcie oderwanego okna:
    addField(windows, tr("Closing a detached window:"), detachedClose,
             DocumentWindows::CLOSING_KEY);
    //: In Polish: Kartę odrywa się, przeciągając ją poza pasek kart albo z menu Okno.
    addNote(windows, tr("A tab goes to a window of its own when it is dragged off the bar of "
                        "the tabs, or from the Window menu."));

    QFormLayout* units = addGroup(tr("Units"));
    auto* lengthUnit = new QComboBox();
    lengthUnit->addItem(tr("Millimeters"), QStringLiteral("mm"));
    lengthUnit->addItem(tr("Centimeters"), QStringLiteral("cm"));
    lengthUnit->addItem(tr("Inches"), QStringLiteral("in"));
    lengthUnit->addItem(tr("Points"), QStringLiteral("pt"));
    lengthUnit->addItem(tr("Pixels"), QStringLiteral("px"));
    lengthUnit->setToolTip(tr("Unit of the margins, page sizes, spacing and other lengths "
                              "(icon and font sizes keep their own units)"));
    addField(units, tr("Length unit:"), lengthUnit, "ui.lengthUnit");
    connect(lengthUnit, &QComboBox::currentIndexChanged, this, [this, lengthUnit]() {
        emit lengthUnitChanged(lengthUnit->currentData().toString());
    });

    pageLayout()->addStretch();
}

// ============================================================================
// Appearance > General
// ============================================================================

AppearanceGeneralPage::AppearanceGeneralPage(QWidget* parent)
    : SettingsPage(parent)
{
    QFormLayout* form = addGroup(tr("General Appearance"));

    auto* language = new QComboBox();
    // Language names in their own language, so anyone can find theirs
    language->addItem(QStringLiteral("English"), QStringLiteral("en"));
    language->addItem(QStringLiteral("Polski"), QStringLiteral("pl"));
    addField(form, tr("Language:"), language, "ui.language");

    auto* uiFontSize = new QSpinBox();
    uiFontSize->setRange(MIN_UI_FONT_SIZE, MAX_UI_FONT_SIZE);
    uiFontSize->setSuffix(tr(" pt"));
    QLabel* uiFontSizeLabel = addField(form, tr("UI Font Size:"), uiFontSize, "appearance.uiFontSize");
    markNotUsedYet(uiFontSize, uiFontSizeLabel);

    QFormLayout* panels = addGroup(tr("Panels"));
    auto* paragraphPlace = new QComboBox();
    paragraphPlace->addItem(tr("In a panel of its own"),
                            QString::fromLatin1(DockCoordinator::PARAGRAPH_IN_PANEL));
    paragraphPlace->addItem(tr("At the bottom of the Properties panel"),
                            QString::fromLatin1(DockCoordinator::PARAGRAPH_IN_PROPERTIES));
    paragraphPlace->setToolTip(tr("Where the paragraph at the cursor and the styles of the book "
                                  "show: a tab of its own next to Properties, or the lower part "
                                  "of the Properties panel, which folds"));
    addField(panels, tr("Paragraph and styles:"), paragraphPlace, DockCoordinator::PARAGRAPH_PLACE_KEY);

    // The tabs of panels docked one over another (PanelTabs)
    auto* tabLook = new QComboBox();
    tabLook->addItem(tr("Icons only"), QString::fromLatin1(PanelTabs::LOOK_ICONS));
    tabLook->addItem(tr("Icons and names"), QString::fromLatin1(PanelTabs::LOOK_ICONS_AND_NAMES));
    tabLook->addItem(tr("Names only"), QString::fromLatin1(PanelTabs::LOOK_NAMES));
    tabLook->setToolTip(tr("What the tabs of the panels show"));
    addField(panels, tr("Panel tabs:"), tabLook, PanelTabs::LOOK_KEY);
    //: In Polish: Przy samych ikonach nazwa panelu jest w podpowiedzi.
    addFieldNote(panels, tr("With icons only, the name of a panel is in its tooltip."));

    auto* tabRows = new QComboBox();
    tabRows->addItem(tr("Wrap to the next row"), QString::fromLatin1(PanelTabs::ROWS_WRAP));
    tabRows->addItem(tr("Keep one row"), QString::fromLatin1(PanelTabs::ROWS_SINGLE));
    tabRows->setToolTip(tr("Tabs that do not fit the width of the panel: in more rows, or in "
                           "one row with shortened names"));
    addField(panels, tr("When tabs do not fit:"), tabRows, PanelTabs::ROWS_KEY);
    //: In Polish: W jednym wierszu za długie nazwy się skracają.
    addFieldNote(panels, tr("In one row, names that do not fit are shortened."));

    auto* tabSide = new QComboBox();
    tabSide->addItem(tr("Above the panels"), QString::fromLatin1(PanelTabs::SIDE_ABOVE));
    tabSide->addItem(tr("Below the panels"), QString::fromLatin1(PanelTabs::SIDE_BELOW));
    tabSide->setToolTip(tr("Where the tabs are: above the panel in front, or under it"));
    addField(panels, tr("Tab position:"), tabSide, PanelTabs::SIDE_KEY);

    // The tabs in the middle of the window (CentralTabs)
    QFormLayout* windowTabs = addGroup(tr("Tabs in the middle of the window"));
    auto* windowTabRows = new QComboBox();
    windowTabRows->addItem(tr("Keep one row, with arrows"),
                           QString::fromLatin1(CentralTabs::ROWS_SINGLE));
    windowTabRows->addItem(tr("Wrap to the next row"), QString::fromLatin1(CentralTabs::ROWS_WRAP));
    windowTabRows->setToolTip(tr("The tabs of the Dashboard, the chapters, the lists and the "
                                 "materials that do not fit the width of the window: in one row "
                                 "that scrolls with the arrows, or in more rows. The button to "
                                 "the right of the tabs switches it too"));
    addField(windowTabs, tr("When tabs do not fit:"), windowTabRows, CentralTabs::ROWS_KEY);

    pageLayout()->addStretch();
}

// ============================================================================
// Appearance > Dashboard
// ============================================================================

DashboardPage::DashboardPage(QWidget* parent)
    : SettingsPage(parent)
{
    QFormLayout* form = addGroup(tr("Dashboard Content"));

    addCheckBox(form, tr("Show Kalahari News"), "dashboard.showKalahariNews")
        ->setToolTip(tr("Display news and updates section on Dashboard"));
    addCheckBox(form, tr("Show Recent Books"), "dashboard.showRecentFiles")
        ->setToolTip(tr("Display recently opened books on Dashboard"));

    auto* maxItems = new QSpinBox();
    maxItems->setRange(DashboardPanel::MIN_ITEMS, DashboardPanel::MAX_ITEMS);
    maxItems->setToolTip(tr("Number of items to show in News and Recent Books sections (3-9)"));
    addField(form, tr("Maximum items per section:"), maxItems, "dashboard.maxItems");

    auto* iconSize = new QSpinBox();
    iconSize->setRange(DashboardPanel::MIN_ICON_SIZE, DashboardPanel::MAX_ICON_SIZE);
    iconSize->setSuffix(tr(" px"));
    iconSize->setToolTip(tr("Size of icons in Dashboard panels (24-64 pixels)"));
    addField(form, tr("Icon size:"), iconSize, "dashboard.iconSize");

    pageLayout()->addStretch();
}

// ============================================================================
// Advanced > General
// ============================================================================

AdvancedGeneralPage::AdvancedGeneralPage(bool diagnosticMode, QWidget* parent)
    : SettingsPage(parent)
{
    // Warning box in the theme's tooltip colors: readable in light and dark themes
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();
    auto* warning = new QLabel(
        tr("Warning: These settings are for advanced users and developers.\n"
           "Incorrect configuration may affect application stability."));
    warning->setWordWrap(true);
    warning->setStyleSheet(QStringLiteral("QLabel { color: %1; background-color: %2; font-weight: bold; "
                                          "padding: 10px; border: 1px solid %3; }")
        .arg(theme.palette.toolTipText.name(), theme.palette.toolTipBase.name(),
             theme.palette.mid.name()));
    pageLayout()->addWidget(warning);

    QFormLayout* form = addGroup(tr("Diagnostic Tools"));
    auto* diagnosticMenu = new QCheckBox(tr("Enable Diagnostic Menu"));
    diagnosticMenu->setToolTip(tr("Shows additional menu with debugging tools"));
    form->addRow(diagnosticMenu);
    //: In Polish: Na pasku menu pojawia się menu „Diagnostyka” z informacjami o systemie,
    //: podglądem dziennika i stanem składników. Tylko do końca tej sesji.
    addOptionNote(form, diagnosticMenu,
                  tr("Adds the Diagnostic menu to the menu bar, with the system information, "
                     "the log viewer and the status of the components. For this session "
                     "only."));

    // This session only: nothing is stored
    Binding binding;
    binding.key = []() { return std::string(); };
    binding.stored = [diagnosticMode]() { return json(diagnosticMode); };
    binding.shown = [diagnosticMenu]() { return json(diagnosticMenu->isChecked()); };
    binding.show = [diagnosticMenu](const json& value) {
        const QSignalBlocker blocker(diagnosticMenu);
        diagnosticMenu->setChecked(value.get<bool>());
    };
    binding.store = [this](const json& value) { emit diagnosticModeChanged(value.get<bool>()); };
    bindCustom(std::move(binding));

    connect(diagnosticMenu, &QCheckBox::toggled, this, [this, diagnosticMenu](bool checked) {
        if (!checked) {
            return;
        }
        const bool enable = dialogs::MessageDialog::confirm(this, tr("Enable Diagnostic Menu"),
            tr("Do you want to enable the diagnostic menu?\n\n"
               "This exposes advanced debugging tools."),
            tr("&Enable"), dialogs::MessageDialog::Kind::Warning,
            dialogs::MessageDialog::DefaultButton::Cancel);
        if (!enable) {
            diagnosticMenu->setChecked(false);
        }
    });

    pageLayout()->addStretch();
}

// ============================================================================
// Advanced > Log
// ============================================================================

AdvancedLogPage::AdvancedLogPage(QWidget* parent)
    : SettingsPage(parent)
{
    QFormLayout* form = addGroup(tr("Log Panel Settings"));

    auto* bufferSize = new QSpinBox();
    bufferSize->setRange(1, static_cast<int>(LogPanel::MAX_BUFFER_SIZE));
    bufferSize->setSuffix(tr(" lines"));
    bufferSize->setToolTip(tr("Higher values use more memory but keep more history"));
    addField(form, tr("Buffer Size (lines):"), bufferSize, "log.bufferSize")
        ->setToolTip(tr("Maximum number of log entries to keep in memory"));
    //: In Polish: Liczba komunikatów, które panel przechowuje w pamięci. Gdy się zapełni,
    //: najstarsze znikają; plik dziennika zachowuje wszystkie.
    addFieldNote(form, tr("The messages the panel keeps in memory; when it is full, the oldest "
                          "ones go. The log file keeps all of them."));

    QCheckBox* logButton = addCheckBox(form, tr("Show the Log button on the Panels toolbar"),
                                       ToolbarManager::LOG_BUTTON_KEY);
    const QString logButtonNote =
        tr("With the button hidden, View > Panels > Log (F4) opens the log panel");
    logButton->setToolTip(logButtonNote);
    addOptionNote(form, logButton, logButtonNote);

    QFormLayout* file = addGroup(tr("Log File"));
    //: In Polish: Plik kalahari.log zapisuje komunikaty bieżącej sesji: w folderze programu,
    //: a gdy program nie może tam zapisywać (instalacja dla wszystkich użytkowników, pakiety
    //: dla Linuksa, macOS) – w folderze jego ustawień. Przyciski panelu dziennika otwierają jego
    //: folder, kopiują dziennik do schowka i czyszczą panel.
    addNote(file, tr("The file kalahari.log keeps the messages of the current session: in the "
                     "folder of the program, or, where the program may not write there (an "
                     "installation for all users, the packages of Linux, macOS), in the folder "
                     "of its settings. The buttons of the log panel open its folder, copy the "
                     "log to the clipboard and clear the panel."));

    pageLayout()->addStretch();
}

} // namespace kalahari::gui
