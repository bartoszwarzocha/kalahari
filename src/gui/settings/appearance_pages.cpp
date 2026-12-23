// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file appearance_pages.cpp
/// @brief Settings pages: Appearance > Theme and Icons

#include "kalahari/core/art_provider.h"
#include "kalahari/core/icon_registry.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/widgets/color_config_widget.h"

#include <nlohmann/json_fwd.hpp>

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMargins>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <exception>
#include <functional>
#include <set>
#include <utility>
#include <vector>

namespace kalahari::gui {

using json = nlohmann::json;

namespace {

/// The preview of the icons: its height, the room around the icons and between them
constexpr int ICON_PREVIEW_HEIGHT = 52;
constexpr QMargins ICON_PREVIEW_MARGINS{12, 8, 12, 8};
constexpr int ICON_PREVIEW_SPACING = 16;

/// The sizes of the icons, in pixels: the smallest, and the largest of each place (a toolbar
/// takes the largest icons, the status bar and the lists of choices the smallest)
constexpr int MIN_ICON_SIZE = 12;
constexpr int MAX_TOOLBAR_ICON_SIZE = 48;
constexpr int MAX_ICON_SIZE = 32;
constexpr int MAX_SMALL_ICON_SIZE = 24;

}  // namespace

// ============================================================================
// Appearance > Theme
// ============================================================================

ThemePage::ThemePage(QWidget* parent)
    : SettingsPage(parent)
    , m_themeCombo(new QComboBox())
{
    //: Settings > Appearance > Theme: the group of the choice of the theme. In Polish: Wygląd
    //: programu
    QFormLayout* look = addGroup(tr("Look of the Program"));
    auto* themeLabel = new QLabel(tr("Theme:"));
    themeLabel->setBuddy(m_themeCombo);
    m_themeCombo->addItem(tr("Light"), QStringLiteral("Light"));
    m_themeCombo->addItem(tr("Dark"), QStringLiteral("Dark"));
    look->addRow(themeLabel, m_themeCombo);
    addFieldNote(look, tr("Light or dark, in the whole program. Each theme keeps its own colors: "
                          "the fields below show those of the theme chosen here."));
    // Stored by apply(): reloading the theme stores its name
    bind(m_themeCombo, "appearance.theme").store = [](const json&) {};

    const auto group = [](QVBoxLayout* place, const QString& title) {
        auto* box = new QGroupBox(title);
        place->addWidget(box);
        return new QVBoxLayout(box);
    };
    // Section headings inside a group, in the theme's text color
    const QString headingStyle = QStringLiteral("font-weight: bold; margin-top: 8px; color: %1;")
        .arg(core::ThemeManager::getInstance().getCurrentTheme().palette.windowText.name());
    const auto heading = [&headingStyle](QVBoxLayout* layout, const QString& text) {
        auto* label = new QLabel(text);
        label->setStyleSheet(headingStyle);
        layout->addWidget(label);
    };
    using core::Theme;

    QVBoxLayout* icons = group(pageLayout(), tr("Icon Colors"));
    m_primaryColor = addColor(icons, tr("Primary"), tr("Primary icon color used for main icon elements"),
                              "icons.themes.", ".colorPrimary",
                              [](const Theme& t) { return t.colors.primary; });
    m_secondaryColor = addColor(icons, tr("Secondary"), tr("Secondary icon color used for icon accents"),
                                "icons.themes.", ".colorSecondary",
                                [](const Theme& t) { return t.colors.secondary; });
    connect(m_primaryColor, &ColorConfigWidget::colorChanged, this, &ThemePage::iconColorsChanged);
    connect(m_secondaryColor, &ColorConfigWidget::colorChanged, this, &ThemePage::iconColorsChanged);
    addNote(icons, tr("The icons of the menus, the toolbars and the Dashboard are drawn in these "
                      "two colors."));

    auto* reset = new QPushButton(tr("Reset to Theme Defaults"));
    reset->setToolTip(tr("Reset all colors to the default values for the selected theme"));
    connect(reset, &QPushButton::clicked, this, &ThemePage::resetToThemeDefaults);
    pageLayout()->addWidget(reset, 0, Qt::AlignLeft);
    addNote(pageLayout(), tr("Brings back the theme's own colors, also those under Advanced "
                             "Settings."));

    // The colors of the program's own parts, changed seldom
    QVBoxLayout* const advanced = advancedLayout();
    QVBoxLayout* ui = group(advanced, tr("UI Colors"));
    addColor(ui, tr("Tooltip Background"), tr("Background color for tooltips"),
             "themes.", ".ui.toolTipBase", [](const Theme& t) { return t.palette.toolTipBase; });
    addColor(ui, tr("Tooltip Text"), tr("Text color for tooltips"),
             "themes.", ".ui.toolTipText", [](const Theme& t) { return t.palette.toolTipText; });
    addColor(ui, tr("Placeholder Text"), tr("Color for placeholder text in input fields"),
             "themes.", ".ui.placeholderText", [](const Theme& t) { return t.palette.placeholderText; });
    addColor(ui, tr("Bright Text"), tr("High contrast text color for dark backgrounds"),
             "themes.", ".ui.brightText", [](const Theme& t) { return t.palette.brightText; });
    addColor(ui, tr("Info Header"), tr("Color for information panel headers"),
             "themes.", ".colors.infoHeader", [](const Theme& t) { return t.colors.infoHeader; });
    //: In Polish: Etykieta stylu własnego
    addColor(ui, tr("Own Style Tag"),
             //: In Polish: Tło etykiety „własny” przy własnych stylach na listach stylów
             tr("Background of the tag \"own\" after the styles of your own in the lists of "
                "styles"),
             "themes.", ".colors.styleTag", [](const Theme& t) { return t.colors.styleTag; });

    QVBoxLayout* palette = group(advanced, tr("Palette Colors"));
    const auto paletteColor = [&](const QString& label, const QString& toolTip, const char* key,
                                  QColor Theme::Palette::*field) {
        ColorConfigWidget* widget =
            addColor(palette, label, toolTip, "themes.", std::string(".palette.") + key,
                     [field](const Theme& t) { return t.palette.*field; });
        PaletteColor& color = m_paletteColors[key];
        color.widget = widget;
        color.field = [field](Theme& theme) -> QColor& { return theme.palette.*field; };
        color.binding = m_colors.back().binding;
        // A color the user picks is their own; the others made from it follow it
        connect(widget, &ColorConfigWidget::colorChanged, this, [this, name = std::string(key)]() {
            m_paletteColors[name].follows = false;
            followThemeColor();
        });
        // One that follows the theme's color keeps none of its own
        Binding* binding = color.binding;
        binding->store = [this, binding, name = std::string(key)](const json& value) {
            auto& settings = core::SettingsManager::getInstance();
            if (m_paletteColors[name].follows) {
                settings.removeKey(binding->key());
            } else {
                settings.set<json>(binding->key(), value);
            }
        };
    };
    heading(palette, tr("Basic Colors"));
    paletteColor(tr("Window"), tr("General background color for windows and panels"),
                 "window", &Theme::Palette::window);
    paletteColor(tr("Window Text"), tr("General text color used throughout the interface"),
                 "windowText", &Theme::Palette::windowText);
    paletteColor(tr("Base"), tr("Background color for input fields and text editors"),
                 "base", &Theme::Palette::base);
    paletteColor(tr("Alternate Base"), tr("Alternating row background color in lists and tables"),
                 "alternateBase", &Theme::Palette::alternateBase);
    paletteColor(tr("Text"), tr("Text color for input fields and text editors"),
                 "text", &Theme::Palette::text);
    heading(palette, tr("Button Colors"));
    paletteColor(tr("Button"), tr("Background color for buttons"), "button", &Theme::Palette::button);
    paletteColor(tr("Button Text"), tr("Text color for buttons"), "buttonText", &Theme::Palette::buttonText);
    heading(palette, tr("Selection Colors"));
    paletteColor(tr("Highlight"), tr("Background color for selected items"),
                 "highlight", &Theme::Palette::highlight);
    paletteColor(tr("Highlighted Text"), tr("Text color for selected items"),
                 "highlightedText", &Theme::Palette::highlightedText);
    heading(palette, tr("3D Effect Colors"));
    paletteColor(tr("Light"), tr("Lightest color for 3D effects (bevels, shadows)"),
                 "light", &Theme::Palette::light);
    paletteColor(tr("Midlight"), tr("Color between Light and Button for 3D effects"),
                 "midlight", &Theme::Palette::midlight);
    paletteColor(tr("Mid"), tr("Medium color for borders and dividers"), "mid", &Theme::Palette::mid);
    paletteColor(tr("Dark"), tr("Darker color for 3D effects"), "dark", &Theme::Palette::dark);
    paletteColor(tr("Shadow"), tr("Darkest color for shadows"), "shadow", &Theme::Palette::shadow);
    heading(palette, tr("Link Colors"));
    paletteColor(tr("Link"), tr("Color for hyperlinks"), "link", &Theme::Palette::link);
    paletteColor(tr("Link Visited"), tr("Color for visited hyperlinks"),
                 "linkVisited", &Theme::Palette::linkVisited);

    QVBoxLayout* log = group(advanced, tr("Log Panel Colors"));
    const auto logColor = [&](const QString& label, const QString& toolTip, const char* key,
                              QColor Theme::LogColors::*field) {
        addColor(log, label, toolTip, "themes.", std::string(".log.") + key,
                 [field](const Theme& t) { return t.log.*field; });
    };
    logColor(tr("Trace"), tr("Color for TRACE level log messages (diagnostic mode only)"),
             "trace", &Theme::LogColors::trace);
    logColor(tr("Debug"), tr("Color for DEBUG level log messages (diagnostic mode only)"),
             "debug", &Theme::LogColors::debug);
    logColor(tr("Info"), tr("Color for INFO level log messages"), "info", &Theme::LogColors::info);
    logColor(tr("Warning"), tr("Color for WARNING level log messages"), "warning", &Theme::LogColors::warning);
    logColor(tr("Error"), tr("Color for ERROR level log messages"), "error", &Theme::LogColors::error);
    logColor(tr("Critical"), tr("Color for CRITICAL level log messages"),
             "critical", &Theme::LogColors::critical);
    logColor(tr("Background"), tr("Background color of the log panel"),
             "background", &Theme::LogColors::background);

    pageLayout()->addStretch();

    connect(m_themeCombo, &QComboBox::currentIndexChanged, this, &ThemePage::onThemeChanged);
    // The selection and the links follow the Primary icon color as it changes
    connect(m_primaryColor, &ColorConfigWidget::colorChanged, this, &ThemePage::followThemeColor);
    whenLoaded([this]() { startFollowing(false); });
}

ColorConfigWidget* ThemePage::addColor(QLayout* section, const QString& label, const QString& toolTip,
                                       const std::string& keyPrefix, const std::string& keySuffix,
                                       std::function<QColor(const core::Theme&)> themeColor) {
    auto* widget = new ColorConfigWidget(label);
    widget->setToolTip(toolTip);
    section->addWidget(widget);

    // The key follows the theme chosen in the combo box; a color that is not stored
    // shows the theme file's value
    Binding& binding = bind(widget, keyPrefix + "Light" + keySuffix);
    binding.key = [this, keyPrefix, keySuffix]() { return keyPrefix + themeName() + keySuffix; };
    binding.stored = [this, keyPrefix, keySuffix, themeColor]() {
        const std::string key = keyPrefix + themeName() + keySuffix;
        auto& settings = core::SettingsManager::getInstance();
        if (settings.hasKey(key)) {
            return settings.get<json>(key);
        }
        try {
            // As the program shows it: the selection and the links in the user's icon color
            const core::Theme theme =
                core::ThemeManager::getInstance().storedTheme(QString::fromStdString(themeName()));
            return json(themeColor(theme).name().toStdString());
        } catch (const std::exception& e) {
            core::Logger::getInstance().warn("ThemePage: Cannot load theme '{}': {}", themeName(), e.what());
            return json(core::ThemeManager::getInstance().getCurrentTheme().colors.primary.name().toStdString());
        }
    };
    binding.store = [binding = &binding](const json& value) {
        core::SettingsManager::getInstance().set<json>(binding->key(), value);
    };
    m_colors.push_back({.widget = widget, .themeColor = std::move(themeColor), .binding = &binding});
    return widget;
}

std::string ThemePage::themeName() const {
    return m_themeCombo->currentData().toString().toStdString();
}

void ThemePage::onThemeChanged() {
    for (const ColorField& color : m_colors) {
        reload(*color.binding);
    }
    startFollowing(false);
    emit iconColorsChanged();
}

void ThemePage::startFollowing(bool reset) {
    core::Theme theme;
    try {
        theme = core::ThemeManager::getInstance().loadTheme(QString::fromStdString(themeName()));
    } catch (const std::exception& e) {
        core::Logger::getInstance().warn("ThemePage: Cannot load theme '{}': {}", themeName(),
                                         e.what());
    }
    const auto& settings = core::SettingsManager::getInstance();
    for (auto& [key, color] : m_paletteColors) {
        color.follows = theme.themeColorPalette.count(key) != 0 &&
                        (reset || !settings.hasKey(color.binding->key()));
    }
}

void ThemePage::followThemeColor() {
    core::Theme theme;
    try {
        theme = core::ThemeManager::getInstance().loadTheme(QString::fromStdString(themeName()));
    } catch (const std::exception& e) {
        core::Logger::getInstance().warn("ThemePage: Cannot load theme '{}': {}", themeName(),
                                         e.what());
        return;
    }
    // The colors as the page shows them; the user's own ones stay
    theme.colors.primary = m_primaryColor->color();
    std::set<std::string> own;
    for (auto& [key, color] : m_paletteColors) {
        color.field(theme) = color.widget->color();
        if (!color.follows) {
            own.insert(key);
        }
    }
    theme.followThemeColor(own);
    const auto& settings = core::SettingsManager::getInstance();
    for (auto& [key, color] : m_paletteColors) {
        if (!color.follows) {
            continue;
        }
        color.widget->setColor(color.field(theme));
        // Without a stored color of its own nothing changes: the program makes it the same.
        // A stored one (Reset to Theme Defaults) is a change even when its color is the same:
        // applying the page removes it, so the color follows the theme's color again
        if (!settings.hasKey(color.binding->key())) {
            color.binding->loaded = color.binding->shown();
        } else {
            color.binding->loaded = json();
        }
    }
}

void ThemePage::resetToThemeDefaults() {
    core::Theme defaults;
    try {
        defaults = core::ThemeManager::getInstance().loadTheme(m_themeCombo->currentData().toString());
    } catch (const std::exception& e) {
        core::Logger::getInstance().warn("ThemePage: Cannot load theme '{}': {}", themeName(), e.what());
        return;
    }
    for (const ColorField& color : m_colors) {
        color.widget->setColor(color.themeColor(defaults));
    }
    // The selection and the links follow the theme's color again
    startFollowing(true);
    followThemeColor();
    emit iconColorsChanged();
}

std::vector<std::string> ThemePage::apply() {
    std::vector<std::string> written = SettingsPage::apply();
    if (!written.empty()) {
        // Theme switch and colors in one pass, from the stored colors: the same result
        // as after a restart
        core::ThemeManager::getInstance().reloadTheme(m_themeCombo->currentData().toString());
    }
    return written;
}

std::pair<QColor, QColor> ThemePage::iconColors() const {
    return {m_primaryColor->color(), m_secondaryColor->color()};
}

// ============================================================================
// Appearance > Icons
// ============================================================================

IconsPage::IconsPage(QWidget* parent)
    : SettingsPage(parent)
    , m_iconStyle(new QComboBox())
    , m_primary(core::ArtProvider::getInstance().getPrimaryColor())
    , m_secondary(core::ArtProvider::getInstance().getSecondaryColor())
{
    auto& artProvider = core::ArtProvider::getInstance();

    QFormLayout* style = addGroup(tr("Icon Style"));
    m_iconStyle->addItem(tr("Two-tone (Default)"), QStringLiteral("twotone"));
    m_iconStyle->addItem(tr("Filled"), QStringLiteral("filled"));
    m_iconStyle->addItem(tr("Outlined"), QStringLiteral("outlined"));
    m_iconStyle->addItem(tr("Rounded"), QStringLiteral("rounded"));
    addField(style, tr("Icon Style:"), m_iconStyle, "appearance.iconTheme");
    // ArtProvider stores the style and redraws the icons
    lastBinding().store = [&artProvider](const json& value) {
        artProvider.setIconTheme(QString::fromStdString(value.get<std::string>()));
    };

    auto* preview = new QWidget();
    preview->setAutoFillBackground(true);
    QPalette previewPalette = preview->palette();
    previewPalette.setColor(QPalette::Window, palette().color(QPalette::Base));
    preview->setPalette(previewPalette);
    preview->setFixedHeight(ICON_PREVIEW_HEIGHT);
    m_previewLayout = new QHBoxLayout(preview);
    m_previewLayout->setContentsMargins(ICON_PREVIEW_MARGINS);
    m_previewLayout->setSpacing(ICON_PREVIEW_SPACING);
    m_previewLayout->setAlignment(Qt::AlignCenter);
    style->addRow(tr("Preview:"), preview);
    connect(m_iconStyle, &QComboBox::currentIndexChanged, this, &IconsPage::updatePreview);

    QFormLayout* sizes = addGroup(tr("Icon Sizes"));
    const auto size = [&](const QString& label, core::IconContext context, int core::IconSizeConfig::*field,
                          const char* key, int maximum) {
        auto* spin = new QSpinBox();
        spin->setRange(MIN_ICON_SIZE, maximum);
        spin->setSingleStep(2);
        spin->setSuffix(tr(" px"));
        addField(sizes, label, spin, key);
        // The icon registry holds the sizes in use; ArtProvider stores them and redraws
        Binding& binding = lastBinding();
        binding.stored = [field]() { return json(core::IconRegistry::getInstance().getSizes().*field); };
        binding.store = [&artProvider, context](const json& value) {
            artProvider.setIconSize(context, value.get<int>());
        };
    };
    size(tr("Toolbar:"), core::IconContext::Toolbar, &core::IconSizeConfig::toolbar,
         "icons.sizes.toolbar", MAX_TOOLBAR_ICON_SIZE);
    size(tr("Menu:"), core::IconContext::Menu, &core::IconSizeConfig::menu, "icons.sizes.menu",
         MAX_ICON_SIZE);
    size(tr("Navigator/Tree:"), core::IconContext::TreeView, &core::IconSizeConfig::treeView,
         "icons.sizes.treeView", MAX_ICON_SIZE);
    size(tr("Tab Bar:"), core::IconContext::TabBar, &core::IconSizeConfig::tabBar,
         "icons.sizes.tabBar", MAX_ICON_SIZE);
    size(tr("Buttons:"), core::IconContext::Button, &core::IconSizeConfig::button,
         "icons.sizes.button", MAX_ICON_SIZE);
    size(tr("Status Bar:"), core::IconContext::StatusBar, &core::IconSizeConfig::statusBar,
         "icons.sizes.statusBar", MAX_SMALL_ICON_SIZE);
    size(tr("Combo Boxes:"), core::IconContext::ComboBox, &core::IconSizeConfig::comboBox,
         "icons.sizes.comboBox", MAX_SMALL_ICON_SIZE);

    pageLayout()->addStretch();
}

void IconsPage::setPreviewColors(const QColor& primary, const QColor& secondary) {
    m_primary = primary;
    m_secondary = secondary;
    updatePreview();
}

void IconsPage::updatePreview() {
    utils::clearLayout(m_previewLayout);

    const QString iconTheme = m_iconStyle->currentData().toString();
    constexpr int ICON_SIZE = 24;  // Qt scales for the screen's DPI
    const QStringList sampleIcons = {
        QStringLiteral("file.new"), QStringLiteral("file.open"), QStringLiteral("file.save"),
        QStringLiteral("edit.undo"), QStringLiteral("edit.redo"), QStringLiteral("edit.copy")};

    for (const QString& cmdId : sampleIcons) {
        // Drawn in the colors shown on the Theme page, not the cached theme colors
        const QIcon icon = core::IconRegistry::getInstance().getIconWithColors(
            cmdId, iconTheme, ICON_SIZE, m_primary, m_secondary);
        if (icon.isNull()) {
            continue;
        }
        auto* iconLabel = new QLabel();
        iconLabel->setPixmap(icon.pixmap(ICON_SIZE, ICON_SIZE));
        iconLabel->setFixedSize(ICON_SIZE, ICON_SIZE);
        iconLabel->setToolTip(cmdId);
        m_previewLayout->addWidget(iconLabel);
    }
}

} // namespace kalahari::gui
