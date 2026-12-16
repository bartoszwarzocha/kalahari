// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file call_on.h
/// @brief callOn(): a callback on a part of the book window made after it; used only by the
///        sources of MainWindow

#ifndef KALAHARI_GUI_DETAIL_CALL_ON_H
#define KALAHARI_GUI_DETAIL_CALL_ON_H

#include <functional>

namespace kalahari::gui {

/// @brief A callback that runs @p method of the object that @p object points to, when it
///        points to one
///
/// @p object is read when the callback runs: the commands are made before the parts of the
/// window that do them.
template <typename Object>
std::function<void()> callOn(Object* const& object, void (Object::*method)()) {
    return [&object, method]() {
        if (object != nullptr) {
            (object->*method)();
        }
    };
}

} // namespace kalahari::gui

#endif // KALAHARI_GUI_DETAIL_CALL_ON_H
