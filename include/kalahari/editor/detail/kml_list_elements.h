// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_list_elements.h
/// @brief The list elements open while KML is written: by KmlSerializer and by the reading of
///        pasted HTML (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_KML_LIST_ELEMENTS_H
#define KALAHARI_EDITOR_DETAIL_KML_LIST_ELEMENTS_H

#include <kalahari/editor/text_lists.h>

#include <QString>

#include <optional>
#include <set>
#include <vector>

namespace kalahari::editor {

/// @brief The list elements open while KML is written, from the first level: a list of a
///        deeper level goes inside the item of the level above it
///
/// An item starts with closeUntil() and startItem(); a list closed and written again goes on
/// with continue="true" when nothing came between them.
class KmlListElements {
public:
    /// @param indent Written before the element of the first level
    /// @param newline Written after the end of the element of the first level
    explicit KmlListElements(QString indent = QString(), QString newline = QString());

    /// @brief Write the ends of the lists and of the item an item does not go on in: of
    ///        another list, of the levels below its own, and of its own level in another
    ///        format; the end of the item of its own level
    void closeUntil(const ListItem& item, QString& kml);

    /// @brief Whether an item's list starts its numbers anew on reading, after closeUntil():
    ///        no element of it is open, and it was written before but not just before (so
    ///        its item keeps its number)
    [[nodiscard]] bool startsAnew(const ListItem& item) const;

    /// @brief Write the starts of the lists of an item's levels that are not open, and the
    ///        start of the item with @p attributes and its own number, after closeUntil()
    void startItem(const ListItem& item, const QString& attributes, std::optional<int> value,
                   QString& kml);

    /// @brief Write the ends of all the lists open
    void closeAll(QString& kml);

private:
    /// @brief A list element open
    struct Open {
        int level = 0;          ///< Its level, from 0
        ListLevel format;       ///< The format of its level
        bool itemOpen = false;  ///< An item of it is open
    };

    void closeLast(QString& kml);
    void openLevels(const ListItem& item, QString& kml);

    QString m_indent;
    QString m_newline;
    std::vector<Open> m_open;
    int m_listId = 0;          ///< The list of the elements open
    int m_lastListId = 0;      ///< The list of the element of the first level closed last
    std::set<int> m_written;   ///< The lists written so far
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_KML_LIST_ELEMENTS_H
