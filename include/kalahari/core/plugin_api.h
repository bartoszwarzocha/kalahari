// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_api.h
/// @brief The kalahari_api module of the Python plugins: its classes and its contents
///
/// The module is defined once (definePluginApi()) and made twice: as a module built into the
/// program (PYBIND11_EMBEDDED_MODULE in plugin_api_embedded.cpp), which the plugins import in
/// the program's own interpreter, and as the extension module of src/bindings, which Python
/// scripts import.

#ifndef KALAHARI_CORE_PLUGIN_API_H
#define KALAHARI_CORE_PLUGIN_API_H

#include "kalahari/core/plugin_settings.h"

#include <nlohmann/json.hpp>
// Qt's "slots" keyword would break Python's headers when Qt's come first
#pragma push_macro("slots")
#undef slots
#include <pybind11/pybind11.h>
#pragma pop_macro("slots")

#include <string>

namespace kalahari::core {

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"  // pybind11's types are hidden, the structs are not
#endif

/// @brief kalahari_api.Command: a command of a plugin (core::PluginCommandInfo and its action)
struct ApiCommand {
    std::string id;            ///< Its identifier, unique among the commands of the plugin
    std::string label;         ///< Its name in the menu; "&" marks the access key
    pybind11::object execute;  ///< Called without arguments when the writer chooses it
    std::string tooltip;       ///< What it does, for the tooltip and the status bar
    std::string menu;          ///< Where it goes: a menu by its path ("TOOLS/Statistics")
    std::string shortcut;      ///< Its keys ("Ctrl+Shift+L"); empty: none
    std::string icon;          ///< An icon of the program or an SVG file of the plugin
                               ///< (relative path)
    bool needsBook = false;    ///< Greyed out while no book is open in the window
};

/// @brief kalahari_api.Panel: a panel of a plugin (core::PluginPanelInfo and its page)
struct ApiPanel {
    std::string id;            ///< Its identifier, unique among the panels of the plugin
    std::string title;         ///< Its name in View > Panels and on its tab
    pybind11::object content;  ///< Called without arguments; gives the page as rich text
    pybind11::object onLink;   ///< Called with the address of a link clicked; may be None
    std::string icon;          ///< As the icon of a Command; empty: the icon of the plugins
    std::string owner;         ///< The id of the plugin, set by the program when it reads the panel

    /// @brief Read the page of the panel again, in every window
    void refresh() const;
};

/// @brief kalahari_api.Setting: a setting of a plugin and its value
struct ApiSetting {
    PluginSettingInfo info;  ///< What it is: its id, label, description, default and limits
    std::string owner;       ///< The id of the plugin, set by the program when it reads the setting

    /// @brief The value the writer gave, or the default
    [[nodiscard]] pybind11::object value() const;
    /// @brief Remember a value; raises ValueError when the setting does not accept it
    void setValue(const pybind11::object& value) const;
};

/// @brief kalahari_api.ExportFormat: a format a plugin writes (core::ExportFormatInfo)
struct ApiExportFormat {
    std::string id;         ///< Its identifier, which export_document() gets
    std::string name;       ///< Its name in the list of the formats
    std::string extension;  ///< The extension of its files, without the dot
};

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

/// @brief Fill the module @p object with the API of the plugins
///
/// It takes the module as a PyObject: a function with a type of pybind11 (hidden) among its
/// parameters is hidden too, and the program and the extension module call this one from
/// outside kalahari_core.
void definePluginApi(PyObject* object);

/// @brief A value of a setting of a plugin, from Python, as JSON: None, bool, int, float or
///        str (a setting holds no lists or dicts); raises TypeError for anything else
[[nodiscard]] nlohmann::json jsonOf(const pybind11::handle& value);

/// @brief A JSON value of a setting of a plugin as a value of Python: a bool, an int, a float
///        or a str; None for anything else
[[nodiscard]] pybind11::object pythonOf(const nlohmann::json& value);

/// @brief The version of the API of the plugins: the "api_version" a manifest asks for
inline constexpr const char* PLUGIN_API_VERSION = "1.0.0";

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_PLUGIN_API_H
