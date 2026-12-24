// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file paste_target.h
/// @brief A view that takes Paste (Ctrl+V) of its own, such as the Navigator, which adds the
/// materials on the clipboard

#ifndef KALAHARI_GUI_PASTE_TARGET_H
#define KALAHARI_GUI_PASTE_TARGET_H

namespace kalahari::gui {

/// @brief A list or a tree that takes Paste of its own: EditCoordinator asks it, as it asks a
/// text field, whether Paste is enabled and what it does
class PasteTarget {
public:
    virtual ~PasteTarget() = default;

    /// @brief Whether Paste does something here now
    [[nodiscard]] virtual bool canPasteHere() const = 0;

    /// @brief Paste what the clipboard has
    virtual void pasteHere() = 0;

protected:
    PasteTarget() = default;
    PasteTarget(const PasteTarget&) = default;
    PasteTarget& operator=(const PasteTarget&) = default;
    PasteTarget(PasteTarget&&) = default;
    PasteTarget& operator=(PasteTarget&&) = default;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_PASTE_TARGET_H
