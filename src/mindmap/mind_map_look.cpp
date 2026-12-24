// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_look.cpp
/// @brief How mind maps look and behave: the settings and the colors of the theme

#include <kalahari/mindmap/mind_map_look.h>

#include <kalahari/core/settings_manager.h>
#include <kalahari/core/theme.h>
#include <kalahari/core/theme_manager.h>
#include <kalahari/mindmap/mind_map.h>

#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <utility>

namespace kalahari::mindmap {

namespace {

constexpr double SMALL_TEXT = 0.92;
constexpr double LARGE_TEXT = 1.1;

std::string setting(const char* key, const char* fallback) {
    return core::SettingsManager::getInstance().get<std::string>(key, fallback);
}

QColor themeColor(const char* key, const QColor& fallback) {
    return core::ThemeManager::getInstance().editorColor(key, fallback);
}

/// The lines of the setting @p name ("curved", "straight", "elbow")
LineStyle lineStyleOf(const std::string& name) {
    if (name == "straight") {
        return LineStyle::Straight;
    }
    if (name == "elbow") {
        return LineStyle::Elbow;
    }
    return LineStyle::Curved;
}

/// The colors of the branches of the setting @p name ("none", "one", "each")
BranchColors branchColorsOf(const std::string& name) {
    if (name == "one") {
        return BranchColors::One;
    }
    if (name == "each") {
        return BranchColors::EachBranch;
    }
    return BranchColors::None;
}

/// The background of the setting @p name ("grid", "theme", "dots", "own")
MapBackground backgroundOf(const std::string& name) {
    if (name == "theme") {
        return MapBackground::Theme;
    }
    if (name == "dots") {
        return MapBackground::Dots;
    }
    if (name == "own") {
        return MapBackground::Own;
    }
    return MapBackground::Grid;
}

double textScaleOf(const std::string& name) {
    if (name == "small") {
        return SMALL_TEXT;
    }
    if (name == "large") {
        return LARGE_TEXT;
    }
    return 1.0;
}

OpenView openViewOf(const std::string& name) {
    if (name == "map") {
        return OpenView::Map;
    }
    if (name == "list") {
        return OpenView::List;
    }
    return OpenView::Last;
}

}  // namespace

std::map<std::string, nlohmann::json> MindMapSettings::defaults() {
    return {
        {NEW_LAYOUT, "right"}, {OPEN_ON, "last"},    {SHAPE, "rounded"},   {LINES, "curved"},
        {COLORS, "none"},      {BACKGROUND, "grid"}, {EDITOR_FONT, false}, {TEXT_SIZE, "medium"},
        {PASTE_TREE, true},    {PORTRAITS, true},    {NEW_FOLDED, false},  {ASK_RELATION_MAP, true},
    };
}

const std::array<const char*, MindMapColorKeys::MARKERS.size()>& markerIds() {
    static const std::array<const char*, MindMapColorKeys::MARKERS.size()> ids{
        MindMapNode::QUESTION, MindMapNode::IMPORTANT, MindMapNode::IDEA, MindMapNode::DONE,
        MindMapNode::CHECK};
    return ids;
}

QString markerSign(const QString& marker) {
    if (marker == QLatin1String(MindMapNode::QUESTION)) {
        return QStringLiteral("?");
    }
    if (marker == QLatin1String(MindMapNode::IMPORTANT)) {
        return QStringLiteral("!");
    }
    if (marker == QLatin1String(MindMapNode::IDEA)) {
        return {QChar(u'★')};
    }
    if (marker == QLatin1String(MindMapNode::DONE)) {
        return {QChar(u'✓')};
    }
    return {QChar(u'⌕')};
}

MindMapLook MindMapLook::current() {
    MindMapLook look;
    core::SettingsManager const& settings = core::SettingsManager::getInstance();
    look.shape = setting(MindMapSettings::SHAPE, "rounded") == "rectangle" ? NodeShape::Rectangle
                                                                           : NodeShape::Rounded;
    look.lines = lineStyleOf(setting(MindMapSettings::LINES, "curved"));
    look.colors = branchColorsOf(setting(MindMapSettings::COLORS, "none"));
    look.background = backgroundOf(setting(MindMapSettings::BACKGROUND, "grid"));
    look.editorFont = settings.get<bool>(MindMapSettings::EDITOR_FONT, false);
    look.portraits = settings.get<bool>(MindMapSettings::PORTRAITS, true);
    look.newFolded = settings.get<bool>(MindMapSettings::NEW_FOLDED, false);
    look.textScale = textScaleOf(setting(MindMapSettings::TEXT_SIZE, "medium"));

    const core::Theme& theme = core::ThemeManager::getInstance().getCurrentTheme();
    look.text = theme.palette.text;
    look.mutedText = theme.palette.placeholderText.isValid() ? theme.palette.placeholderText
                                                             : theme.palette.mid;
    look.mid = theme.palette.mid;
    look.selection = theme.palette.highlight;
    look.mapBackground = themeColor(MindMapColorKeys::BACKGROUND, theme.palette.base);
    look.dots = themeColor(MindMapColorKeys::DOTS, theme.palette.midlight);
    look.ownBackground = themeColor(MindMapColorKeys::OWN_BACKGROUND, theme.palette.alternateBase);
    look.root = themeColor(MindMapColorKeys::ROOT, theme.palette.text);
    look.rootText = themeColor(MindMapColorKeys::ROOT_TEXT, theme.palette.base);
    look.node = themeColor(MindMapColorKeys::NODE, theme.palette.base);
    look.connection = themeColor(MindMapColorKeys::CONNECTION, theme.palette.text);
    look.plain = themeColor(MindMapColorKeys::PLAIN, theme.palette.mid);
    look.drop = themeColor(MindMapColorKeys::DROP, theme.palette.highlight);
    look.markerText = themeColor(MindMapColorKeys::MARKER_TEXT, theme.palette.highlightedText);
    for (std::size_t i = 0; i < look.palette.size(); ++i) {
        look.palette.at(i) = themeColor(MindMapColorKeys::PALETTE.at(i), theme.palette.highlight);
    }
    for (std::size_t i = 0; i < look.markers.size(); ++i) {
        look.markers.at(i) = themeColor(MindMapColorKeys::MARKERS.at(i), theme.palette.highlight);
    }
    look.grid = themeColor(MindMapColorKeys::GRID, theme.palette.midlight);
    look.gridMajor = themeColor(MindMapColorKeys::GRID_MAJOR, theme.palette.mid);
    look.nodeLine = themeColor(MindMapColorKeys::NODE_LINE, theme.palette.mid);
    look.headerText = themeColor(MindMapColorKeys::HEADER_TEXT, theme.palette.text);
    look.frame = themeColor(MindMapColorKeys::FRAME, theme.palette.alternateBase);
    look.frameLine = themeColor(MindMapColorKeys::FRAME_LINE, theme.palette.mid);
    for (std::size_t i = 0; i < look.kinds.size(); ++i) {
        look.kinds.at(i) = themeColor(MindMapColorKeys::KINDS.at(i), theme.palette.button);
    }
    for (std::size_t i = 0; i < look.sockets.size(); ++i) {
        look.sockets.at(i) = themeColor(MindMapColorKeys::SOCKETS.at(i), theme.palette.mid);
    }
    return look;
}

QColor MindMapLook::paletteColor(const QString& key) const {
    bool number = false;
    const int index = key.toInt(&number) - 1;
    return number && index >= 0 && std::cmp_less(index, palette.size())
               ? palette.at(static_cast<std::size_t>(index))
               : QColor();
}

QColor MindMapLook::markerColor(const QString& marker) const {
    const auto& ids = markerIds();
    // An iterator of std::array, which is not a pointer with every compiler
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found = std::ranges::find_if(ids, [&marker](const char* id) {
        return marker == QLatin1String(id);
    });
    return found != ids.cend() ? markers.at(static_cast<std::size_t>(found - ids.cbegin()))
                               : mutedText;
}

MindMapLayout MindMapLook::newLayout() {
    return MindMap::layoutOf(QString::fromStdString(setting(MindMapSettings::NEW_LAYOUT, "right")))
        .value_or(MindMapLayout::Right);
}

OpenView MindMapLook::openView() {
    return openViewOf(setting(MindMapSettings::OPEN_ON, "last"));
}

}  // namespace kalahari::mindmap
