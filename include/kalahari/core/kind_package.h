// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kind_package.h
/// @brief What a package of book types says of a kind of elements: its form, names, places,
/// title and what only some forms have

#ifndef KALAHARI_CORE_KIND_PACKAGE_H
#define KALAHARI_CORE_KIND_PACKAGE_H

#include "kalahari/core/book_type_package.h"

#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <optional>

namespace kalahari::core::kind_package {

/// @brief The kind @p id of the package in @p directory, read from its object @p value
/// ("kinds": {"chapter": {"form": "text", ...}}); nullopt when the id or the value cannot be a
/// kind, with the problems found added to @p problems
[[nodiscard]] std::optional<ElementKind> readKind(const QString& id, const QJsonValue& value,
                                                  const QString& directory,
                                                  QStringList& problems);

}  // namespace kalahari::core::kind_package

#endif  // KALAHARI_CORE_KIND_PACKAGE_H
