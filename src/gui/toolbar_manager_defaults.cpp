// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_defaults.cpp
/// @brief ToolbarManager: the built-in toolbars, their names and their default commands

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/gui/detail/toolbar_manager_internal.h"

#include <QObject>

namespace kalahari::gui {

using toolbars::STATS_TOOLBAR_ID;
using toolbars::VERSIONS_TOOLBAR_COMMANDS;

QString ToolbarManager::ToolbarConfig::menuText() const {
    return QObject::tr(label.c_str());
}

void ToolbarManager::initializeConfigs() {
    // File Toolbar
    m_configs["file"] = {
        .id = "file",
        .label = QT_TRANSLATE_NOOP("QObject", "&File Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = false,  // its commands are on Quick Actions
        .commandIds =
            {"file.new", "file.open.file", "file.new.project", "file.open", "file.save",
             "file.saveAs", "file.saveAll", "file.close"}};

    // Edit Toolbar
    m_configs["edit"] = {
        .id = "edit",
        .label = QT_TRANSLATE_NOOP("QObject", "&Edit Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 1
        .commandIds =
            {"edit.undo", "edit.redo", SEPARATOR_ID,
             "edit.cut", "edit.copy", "edit.paste", "edit.selectAll"}};

    // Book Toolbar
    m_configs["book"] = {
        .id = "book",
        .label = QT_TRANSLATE_NOOP("QObject", "&Book Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"book.newChapter", "book.newCharacter", "book.newLocation", "view.plotBoard",
             "book.properties"}};

    // Panels Toolbar (panel toggles): standing by the right edge of the window, next to the
    // panels on the right
    m_configs["view"] = {
        .id = "view",
        .label = QT_TRANSLATE_NOOP("QObject", "&Panels Toolbar"),
        .defaultArea = Qt::RightToolBarArea,
        .defaultVisible = true,
        .commandIds =
            {"view.dashboard", SEPARATOR_ID, "view.navigator", "view.properties", "view.paragraph",
             "view.search", "view.assistant", "view.annotations", "view.footnotes", "view.figures",
             "view.statistics", "view.log"}};

    // Tools Toolbar: the switches of the text as you type together, as in the Tools menu
    m_configs["tools"] = {
        .id = "tools",
        .label = QT_TRANSLATE_NOOP("QObject", "&Tools Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"tools.spellcheck", "tools.grammar", "tools.autocorrect", "tools.stats.wordCount"}};

    // Views Toolbar: the view modes, the switches on top of them (and the paper, the text
    // frame border, the formatting marks, the pilcrow button of other editors, and the
    // numbers on the margin) and the zoom, as in the View menu
    m_configs["views"] = {
        .id = "views",
        .label = QT_TRANSLATE_NOOP("QObject", "&Views Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"view.mode.continuous", "view.mode.page", SEPARATOR_ID,
             "view.mode.distraction-free", "view.focus", "view.typewriter", "view.darkPaper",
             "view.textFrameBorder", "view.showFormattingMarks", "view.repetitionMarks",
             "view.marginNumbers.lines", "view.marginNumbers.paragraphs", SEPARATOR_ID,
             "view.zoomOut", "view.zoomIn", "view.resetZoom", "view.zoomPageWidth",
             "view.zoomWholePage"}};

    // Writing Statistics Toolbar: the statistics of writing in one place - the statistics bar, the
    // Statistics panel (also on the Panels toolbar, with the other panels), the tabs of the
    // goals, of the schedule and of the challenges and badges, a new challenge, and the settings
    // of the statistics
    m_configs[STATS_TOOLBAR_ID] = {
        .id = STATS_TOOLBAR_ID,
        .label = QT_TRANSLATE_NOOP("QObject", "&Writing Statistics Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"view.showStatsBar", "view.statistics", SEPARATOR_ID, "tools.writingGoals",
             "tools.writingSchedule", "tools.challenges", "tools.addChallenge", SEPARATOR_ID,
             "tools.statsSettings"}};

    // Format Toolbar (text formatting - essential for writer's IDE)
    // Special widget IDs: WIDGET_FONT_COMBO_ID, WIDGET_FONT_SIZE_ID
    m_configs["format"] = {
        .id = "format",
        .label = QT_TRANSLATE_NOOP("QObject", "F&ormat Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 1
        .commandIds =
            {WIDGET_FONT_COMBO_ID, WIDGET_FONT_SIZE_ID, SEPARATOR_ID,
             "format.bold", "format.italic", "format.underline", "format.strikethrough",
             SEPARATOR_ID,
             "format.alignLeft", "format.alignCenter", "format.alignRight", "format.justify",
             SEPARATOR_ID,
             "format.bullets", "format.numbering", SEPARATOR_ID,
             "format.clearFormatting"}};

    // Insert Toolbar: every command of the Insert menu, in groups as the menu has them - the
    // elements, the captions and the cross-references, the notes, the annotations, the
    // characters and quick insert, the date and the fields, the breaks (the buttons that do not
    // fit are under the arrow at its end)
    m_configs["insert"] = {
        .id = "insert",
        .label = QT_TRANSLATE_NOOP("QObject", "&Insert Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 1
        .commandIds =
            {"insert.image", "insert.table", "insert.link", SEPARATOR_ID,
             "insert.caption", "insert.crossReference", "insert.figureList", SEPARATOR_ID,
             "insert.footnote", "insert.endnote", SEPARATOR_ID,
             "insert.annotation", "insert.comment", "insert.todo", "insert.note", SEPARATOR_ID,
             "insert.specialChar", "insert.quickCharacter", "insert.noBreakSpace",
             "insert.nonBreakingHyphen", "insert.optionalHyphen", "insert.enDash", "insert.emDash",
             "insert.quickInsert", "insert.clipping", SEPARATOR_ID,
             "insert.dateTime", "insert.field", SEPARATOR_ID,
             "insert.horizontalLine", "insert.sceneBreak", "insert.pageBreak"}};

    // Styles Toolbar (quick paragraph styles)
    m_configs["styles"] = {
        .id = "styles",
        .label = QT_TRANSLATE_NOOP("QObject", "&Styles Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"format.style.heading1", "format.style.heading2", "format.style.heading3",
             "format.style.body", "format.style.quote", "format.style.code"}};

    // Quick Actions Toolbar (OpenSpec #00037 - Phase C)
    // Consolidated toolbar with most frequently used actions for rapid access: every command
    // of the File toolbar, in its order, as text editors have them. Backup Now, Save Version
    // and Version History show here only while Versions and Backups does not have them
    // (VERSION_BUTTONS_KEY)
    // Note: Undo/Redo are in Edit toolbar, not duplicated here
    m_configs["quickActions"] = {
        .id = "quickActions",
        .label = QT_TRANSLATE_NOOP("QObject", "&Quick Actions"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 1
        .commandIds =
            {"file.new", "file.open.file", "file.new.project", "file.open", "file.save",
             "file.saveAs", "file.saveAll", "file.close",
             SEPARATOR_ID,
             "edit.find", SEPARATOR_ID,
             "tools.backupNow", "file.saveVersion", "file.versionHistory", SEPARATOR_ID,
             "edit.settings", "tools.toolbarManager"}};

    // Versions and Backups Toolbar: the versions of the texts, and the backups of the book,
    // right after Quick Actions; the writer can move it or hide it, or have its buttons on
    // Quick Actions instead (VERSION_BUTTONS_KEY)
    m_configs[VERSIONS_TOOLBAR_ID] = {
        .id = VERSIONS_TOOLBAR_ID,
        .label = QT_TRANSLATE_NOOP("QObject", "Versions &and Backups Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 1
        .commandIds =
            {VERSIONS_TOOLBAR_COMMANDS[0], VERSIONS_TOOLBAR_COMMANDS[1], SEPARATOR_ID,
             VERSIONS_TOOLBAR_COMMANDS[2]}};

    // Help Toolbar (OpenSpec #00037 - Phase D)
    // Quick access to help resources, keyboard shortcuts, updates, and about info
    m_configs["help"] = {
        .id = "help",
        .label = QT_TRANSLATE_NOOP("QObject", "&Help Toolbar"),
        .defaultArea = Qt::TopToolBarArea,
        .defaultVisible = true,  // in row 2
        .commandIds =
            {"help.manual", "help.shortcuts", "help.checkUpdates", "help.about"}};
}

} // namespace kalahari::gui
