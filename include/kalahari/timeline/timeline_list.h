// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_list.h
/// @brief A timeline as a table: when, the event, its thread, characters, place and chapters

#ifndef KALAHARI_TIMELINE_TIMELINE_LIST_H
#define KALAHARI_TIMELINE_TIMELINE_LIST_H

#include <kalahari/timeline/timeline_index.h>
#include <kalahari/timeline/timeline_look.h>

#include <QColor>
#include <QString>
#include <QTableWidget>

namespace kalahari::timeline {

class TimelineDocument;

/// @brief The events of a timeline in a table, in the order of time; the events without a
/// time after them
///
/// A cell changes with F2, a double click or typing; Tab goes to the next cell. Insert adds an
/// event after the selected one, Enter opens the window "Event", Delete deletes the event.
class TimelineList : public QTableWidget {
    Q_OBJECT

public:
    /// @brief The columns
    enum Column {
        When,        ///< When it happens
        Title,       ///< The event
        Thread,      ///< Its thread
        Characters,  ///< Its characters
        Place,       ///< Its place
        Book,        ///< The chapters that tell it
        COLUMNS      ///< The number of the columns
    };

    /// @brief The role of a cell's data that keeps the id of its event
    static constexpr int ID_ROLE = Qt::UserRole + 1;

    /// @brief The table of the events of @p document
    explicit TimelineList(TimelineDocument& document, QWidget* parent = nullptr);

    /// @brief The timeline it shows
    [[nodiscard]] TimelineDocument& document() { return m_document; }

    /// @brief Take the names of the characters, places and threads from @p index (nullptr: none),
    /// and fill the table again
    void setIndex(const TimelineIndex* index);
    /// @brief Draw the table in @p look, and fill it again
    void setLook(const TimelineLook& look);
    /// @brief Mark the events that match @p filter, and fill the table again
    void setHighlight(const QString& filter);
    /// @brief Fill the table again, once the events are handled (not while a cell changes)
    void refresh();

    /// @brief The event of the current row; empty: none (a gap)
    [[nodiscard]] QString currentId() const;

    /// @brief The text of column @p column of event @p id in the field that changes it
    [[nodiscard]] QString editText(const QString& id, int column) const;

    /// @brief Change column @p column of event @p id to @p value, as a cell does
    void applyEdit(const QString& id, int column, const QString& value);

    /// @brief Add an event after the selected one, and start typing its title
    void addAfterSelected();
    /// @brief Delete the selected event
    void removeSelected();

    /// @brief What the list says while the timeline has no events: how to add the first
    [[nodiscard]] static QString emptyHint();

signals:
    /// @brief What was done or went wrong, for the window to tell; @p undoable: Undo takes it back
    void told(const QString& message, bool undoable);
    /// @brief Enter on an event, or a change of its chapters: open the window "Event" of event @p
    /// id
    void eventRequested(const QString& id);
    /// @brief Ctrl+Enter on an event: open the chapter that tells event @p id
    void chapterRequested(const QString& id);

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void closeEditor(QWidget* editor, QAbstractItemDelegate::EndEditHint hint) override;

private:
    void rebuild();
    /// @brief The row of a long gap without events between @p previous and @p event, where
    /// the view draws such gaps short
    void addGapRow(const TimelineEvent& previous, const TimelineEvent& event);
    /// @brief The row of @p event, in @p dim when it does not match the filter; its index
    int addEventRow(const TimelineEvent& event, const QColor& dim);
    /// @brief What @p cell of @p event shows of it beside its text, by its column
    void styleCell(QTableWidgetItem& cell, const TimelineEvent& event, int column) const;
    /// @brief Starts typing the title of event @p id
    void startTitleOf(const QString& id);
    /// @brief The keys of the event of the current row, @p id: false for another key
    bool handleSelectedKey(const QKeyEvent& event, const QString& id, bool control);
    /// @brief The time of @p event typed as @p value; tells when it is not recognized
    void setWhen(const TimelineEvent& event, const QString& value);
    void sizeColumns();
    void showSelected();
    [[nodiscard]] QString cellText(const TimelineEvent& event, int column) const;

    TimelineDocument& m_document;
    const TimelineIndex* m_index;
    TimelineLook m_look;
    QString m_highlight;
    bool m_rebuildPending = false;
    bool m_filling = false;
    QString m_newId;      ///< A new event whose title is being typed
    QString m_editAfter;  ///< Start typing the title of this event after the next rebuild
};

}  // namespace kalahari::timeline

#endif  // KALAHARI_TIMELINE_TIMELINE_LIST_H
