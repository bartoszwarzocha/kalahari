// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_appearance.cpp
/// @brief Visual appearance configuration implementation (OpenSpec #00042 Phase 5)

#include <kalahari/editor/editor_appearance.h>

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/editor_types.h>

#include <QPageSize>
#include <QSizeF>

namespace kalahari::editor {

// =============================================================================
// PageLayout
// =============================================================================

QSizeF PageLayout::pageSizeMm() const
{
    // The standard sizes as Qt defines them; Qt has no 6 x 9 inch
    constexpr QSizeF TRADE_6X9_MM(152.4, 228.6);
    switch (pageSize) {
        case PageSize::A4:
            return QPageSize::size(QPageSize::A4, QPageSize::Millimeter);
        case PageSize::A5:
            return QPageSize::size(QPageSize::A5, QPageSize::Millimeter);
        case PageSize::B5:
            return QPageSize::size(QPageSize::B5, QPageSize::Millimeter);
        case PageSize::Trade6x9:
            return TRADE_6X9_MM;
        case PageSize::Letter:
            return QPageSize::size(QPageSize::Letter, QPageSize::Millimeter);
        case PageSize::Legal:
            return QPageSize::size(QPageSize::Legal, QPageSize::Millimeter);
        case PageSize::Custom:
            return {customWidth, customHeight};
    }
    return QPageSize::size(QPageSize::A4, QPageSize::Millimeter);
}

PageLayout::PageSize PageLayout::pageSizeFromId(const QString& id)
{
    for (const PageSize size : {PageSize::A4, PageSize::A5, PageSize::B5, PageSize::Trade6x9,
                                PageSize::Letter, PageSize::Legal, PageSize::Custom}) {
        if (pageSizeId(size) == id) {
            return size;
        }
    }
    return PageSize::A4;
}

QString PageLayout::pageSizeId(PageSize size)
{
    switch (size) {
        case PageSize::A4: return QStringLiteral("A4");
        case PageSize::A5: return QStringLiteral("A5");
        case PageSize::B5: return QStringLiteral("B5");
        case PageSize::Trade6x9: return QStringLiteral("6x9");
        case PageSize::Letter: return QStringLiteral("Letter");
        case PageSize::Legal: return QStringLiteral("Legal");
        case PageSize::Custom: return QStringLiteral("Custom");
    }
    return QStringLiteral("A4");
}

// =============================================================================
// EditorColors
// =============================================================================

const QColor& EditorColors::AnnotationColors::of(AnnotationKind kind) const
{
    switch (kind) {
        case AnnotationKind::Todo:
            return todo;
        case AnnotationKind::Note:
            return note;
        case AnnotationKind::Comment:
            break;
    }
    return comment;
}

}  // namespace kalahari::editor
