// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file system_keys.h
/// @brief The keys of the writer that are not the same on Windows and Linux and on macOS, for
///        the tests of the whole program
///
/// The keys are written as write() takes them (keyboard.h), in the portable text of
/// QKeySequence: on macOS its Ctrl is Cmd, Meta is Control and Alt is Option. The keys of macOS
/// are those of project_docs/08_gui_design.md (Keyboard Shortcuts: macOS); where the design gave
/// none, the decision of 23.12 took them from Apple and Qt, and the design has them since.

#ifndef KALAHARI_TESTS_PROGRAM_SYSTEM_KEYS_H
#define KALAHARI_TESTS_PROGRAM_SYSTEM_KEYS_H

#include <QLatin1StringView>

#include <utility>

namespace kalahari::test {

/// @brief Whether the tests run on macOS, where the writer has the keys of macOS
#ifdef Q_OS_MACOS
inline constexpr bool ON_MACOS = true;
#else
inline constexpr bool ON_MACOS = false;
#endif

/// @brief What the writer presses, or what comes of it, on Windows and Linux and on macOS
template <typename Value>
struct BySystem {
    Value windowsAndLinux;  ///< On Windows and Linux
    Value macOS;            ///< On macOS
};

/// @brief The value of @p values for the system the tests run on
template <typename Value>
[[nodiscard]] constexpr Value onThisSystem(BySystem<Value> values) {
    if constexpr (ON_MACOS) {
        return std::move(values.macOS);
    } else {
        return std::move(values.windowsAndLinux);
    }
}

/// @brief The keys that add an element where the keys are: a card on the plot board, a node
///        on a mind map, an event on a timeline, a relation of a card. Insert; on macOS, whose
///        keyboards have no Insert, Cmd+Shift+Return, the key of Book > Add...
inline constexpr QLatin1StringView ADD_KEYS =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Insert}"),
                                             .macOS = QLatin1StringView("{Ctrl+Shift+Return}")});

/// @brief The keys of ADD_KEYS as the names of the tasks of the writer give them
inline constexpr QLatin1StringView ADD_NAME("Insert (macOS: Cmd+Shift+Return)");

/// @brief The keys that delete the element chosen: a card, an annotation, a node, a version, a
///        relation, an element of the Navigator. Delete; on macOS the key Delete of its
///        keyboards, which Qt calls Backspace: Mail deletes the messages chosen with it
inline constexpr QLatin1StringView DELETE_KEYS =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Delete}"),
                                             .macOS = QLatin1StringView("{Backspace}")});

/// @brief The keys of DELETE_KEYS as the names of the tasks of the writer give them
inline constexpr QLatin1StringView DELETE_NAME("Delete (macOS: Backspace)");

/// @brief The keys of File > Save Version...: Alt+Shift+S; on macOS Option+Shift+Cmd+S
inline constexpr QLatin1StringView SAVE_VERSION_KEYS = onThisSystem(
    BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Alt+Shift+S}"),
                                .macOS = QLatin1StringView("{Ctrl+Alt+Shift+S}")});

/// @brief The keys of File > Version History...: Alt+Shift+H; on macOS Option+Shift+Cmd+H
inline constexpr QLatin1StringView VERSION_HISTORY_KEYS = onThisSystem(
    BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Alt+Shift+H}"),
                                .macOS = QLatin1StringView("{Ctrl+Alt+Shift+H}")});

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_SYSTEM_KEYS_H
