// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_package.h
/// @brief What a package of book types says of the styles: the paragraph and character styles
/// of its styles file, with the properties that StyleResolver applies

#ifndef KALAHARI_CORE_STYLE_PACKAGE_H
#define KALAHARI_CORE_STYLE_PACKAGE_H

#include "kalahari/core/book_type_package.h"

#include <QStringList>

namespace kalahari::core::style_package {

/// @brief Read the paragraph and character styles of @p package from its styles file
///        (BookTypePackage::stylesFile in BookTypePackage::directory)
/// @param problems Gets one line per problem: "<field>: <what is wrong>"
void readStyles(BookTypePackage& package, QStringList& problems);

}  // namespace kalahari::core::style_package

#endif  // KALAHARI_CORE_STYLE_PACKAGE_H
