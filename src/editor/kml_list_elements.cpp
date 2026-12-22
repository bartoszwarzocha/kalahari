// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_list_elements.cpp
/// @brief The list elements open while KML is written

#include "kalahari/editor/detail/kml_list_elements.h"

#include <kalahari/editor/text_lists.h>

#include <QLatin1Char>
#include <QString>

#include <cstddef>
#include <optional>
#include <utility>

namespace kalahari::editor {

KmlListElements::KmlListElements(QString indent, QString newline)
    : m_indent(std::move(indent))
    , m_newline(std::move(newline))
{
}

void KmlListElements::closeUntil(const ListItem& item, QString& kml)
{
    if (!m_open.empty() && m_listId != item.id) {
        closeAll(kml);
    }
    while (!m_open.empty() && m_open.back().level > item.level) {
        closeLast(kml);
    }
    if (m_open.empty() || m_open.back().level != item.level) {
        return;
    }
    if (m_open.back().format != item.levelFormat()) {
        closeLast(kml);
    } else if (m_open.back().itemOpen) {
        kml += QStringLiteral("</li>");
        m_open.back().itemOpen = false;
    }
}

bool KmlListElements::startsAnew(const ListItem& item) const
{
    return m_open.empty() && m_written.contains(item.id) && item.id != m_lastListId;
}

void KmlListElements::startItem(const ListItem& item, const QString& attributes,
                                std::optional<int> value, QString& kml)
{
    openLevels(item, kml);
    m_listId = item.id;
    m_written.insert(item.id);
    kml += QStringLiteral("<li") + attributes;
    if (value) {
        kml += QStringLiteral(" value=\"") + QString::number(*value) + QLatin1Char('"');
    }
    kml += QLatin1Char('>');
    m_open.back().itemOpen = true;
}

void KmlListElements::closeAll(QString& kml)
{
    while (!m_open.empty()) {
        closeLast(kml);
    }
}

void KmlListElements::closeLast(QString& kml)
{
    if (m_open.back().itemOpen) {
        kml += QStringLiteral("</li>");
    }
    kml += QStringLiteral("</") + kmlListElementOf(m_open.back().format) + QLatin1Char('>');
    m_open.pop_back();
    if (m_open.empty()) {
        kml += m_newline;
        m_lastListId = m_listId;
        m_listId = 0;
    }
}

/// @brief Write the starts of the lists of an item's levels that are not open: the first one
///        goes on from the list closed just before it, when it is the same list
void KmlListElements::openLevels(const ListItem& item, QString& kml)
{
    const int first = m_open.empty() ? 0 : m_open.back().level + 1;
    for (int level = first; level <= item.level; ++level) {
        const ListLevel& format = item.definition.levels.at(static_cast<size_t>(level));
        if (level == 0) {
            kml += m_indent;
        }
        kml += QLatin1Char('<') + kmlListElementOf(format) + listLevelToKml(format, level);
        if (level == 0 && item.id == m_lastListId) {
            kml += QStringLiteral(" continue=\"true\"");
        }
        kml += QLatin1Char('>');
        m_open.push_back({.level = level, .format = format, .itemOpen = false});
    }
}

}  // namespace kalahari::editor
