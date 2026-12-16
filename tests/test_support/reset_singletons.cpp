// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file reset_singletons.cpp
/// @brief Implementation of the test-only singleton reset helper (WS4.1).

#include "kalahari_tests/test_support/reset_singletons.h"

#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/art_provider.h>
#include <kalahari/core/icon_registry.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/theme_manager.h>
#include <kalahari/core/trusted_keys.h>
#include <kalahari/core/writing_journal.h>
#include <kalahari/gui/command_registry.h>

#include <QFile>
#include <QString>

namespace kalahari::test {

void resetSingletons() {
    // Order: configuration first, then derived visual state.
    core::SettingsManager::getInstance().resetToDefaults();
    core::TrustedKeys::getInstance().clear();
    commands().clear();  // the commands of the window of the tests

    // IconRegistry: compose the public reset paths (there is no single reset()).
    // Each of resetTheme(), resetAllCustomizations() and resetSizes() clears the
    // icon cache on its own, so calling all three returns the registry to a clean
    // baseline (theme, per-icon customizations, sizes, and cache).
    core::IconRegistry::getInstance().resetTheme();
    core::IconRegistry::getInstance().resetAllCustomizations();
    core::IconRegistry::getInstance().resetSizes();

    // ThemeManager: clear user color overrides. The active theme is intentionally
    // NOT switched to a fixed base here: no current test mutates the active theme,
    // and forcing a switch would change the baseline theme for the whole suite. If
    // a future test calls switchTheme(), it must restore a known theme itself (or
    // this hook should be extended to switch to a deterministic base).
    core::ThemeManager::getInstance().resetColorOverrides();

    // ArtProvider: new test-only reset (the only production change WS4.1 needs).
    core::ArtProvider::getInstance().reset();

    // Logger: intentionally left as-is (append-only, harmless between tests).

    // The writer's journal: none, as on a new computer. The writing of one test would be the
    // writing of the session of the next one, whose book window then shows the summary of the
    // session (a modal window) when its book closes
    const QString journal = core::WritingJournal::defaultPath();
    for (const QString& file : {journal, journal + QStringLiteral("-wal"),
                                journal + QStringLiteral("-shm")}) {
        QFile::remove(file);
    }
}

} // namespace kalahari::test
