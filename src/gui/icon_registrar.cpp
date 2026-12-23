// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file icon_registrar.cpp
/// @brief The icons of the program, in one table, and their registration with IconRegistry

#include "kalahari/gui/icon_registrar.h"

#include "kalahari/core/icon_registry.h"
#include "kalahari/core/logger.h"

#include <QString>

#include <array>

namespace kalahari::gui {

namespace {

/// @brief An icon of the program, of the Material Design icons (twotone)
struct ProgramIcon {
    const char* id;    ///< The command or the place that shows it
    const char* file;  ///< Its file in resources/icons/twotone/, without ".svg"
    const char* name;  ///< Its name in the list of the icons
};

/// @brief All the icons of the program, by the menus and the places that show them
constexpr auto ICONS = std::to_array<ProgramIcon>({
    // -------------------------------------------------------------------------
    // FILE MENU ICONS (Material Design twotone style)
    // -------------------------------------------------------------------------
    {.id = "file.new", .file = "note_add", .name = "New File"},
    {.id = "file.new.project", .file = "create_new_folder", .name = "New Book"},
    {.id = "file.open", .file = "folder_open", .name = "Open File"},
    {.id = "file.close", .file = "close", .name = "Close Book"},
    {.id = "file.save", .file = "save", .name = "Save"},
    {.id = "file.saveAs", .file = "save_as", .name = "Save As"},
    {.id = "file.saveAll", .file = "save_all", .name = "Save All"},
    {.id = "file.saveVersion", .file = "update", .name = "Save Version"},
    {.id = "file.versionHistory", .file = "history", .name = "Version History"},
    // The versions in the list of Version History, by where they come from
    {.id = "version.manual", .file = "draw", .name = "Version Saved by the Writer"},
    {.id = "version.save", .file = "schedule", .name = "Version Kept on Saving"},
    {.id = "version.replaceAll", .file = "find_replace", .name = "Version Kept before Replace All"},
    {.id = "version.restore", .file = "history", .name = "Version Kept before Restoring"},
    {.id = "file.exit", .file = "logout", .name = "Exit"},
    {.id = "file.open.file", .file = "description", .name = "Open File"},
    {.id = "file.import.docx", .file = "upload_file", .name = "Import DOCX"},
    {.id = "file.import.markdown", .file = "article", .name = "Import Markdown"},
    {.id = "file.import.pdf", .file = "picture_as_pdf", .name = "Import PDF"},
    {.id = "file.import.text", .file = "text_snippet", .name = "Import Text"},
    {.id = "file.import.plugin", .file = "extension", .name = "Import Other Formats"},
    {.id = "file.import.scrivener", .file = "integration_instructions", .name = "Import Scrivener"},
    {.id = "file.import.archive", .file = "folder_open", .name = "Import Project Archive"},
    {.id = "file.export.docx", .file = "download", .name = "Export DOCX"},
    {.id = "file.export.pdf", .file = "picture_as_pdf", .name = "Export PDF"},
    {.id = "file.export.markdown", .file = "code", .name = "Export Markdown"},
    {.id = "file.export.epub", .file = "auto_stories", .name = "Export EPUB"},
    {.id = "file.export.latex", .file = "functions", .name = "Export LaTeX"},
    {.id = "file.export.icml", .file = "view_quilt", .name = "Export InDesign ICML"},
    {.id = "file.export.settings", .file = "tune", .name = "Export Settings"},
    {.id = "file.export.archive", .file = "drive_file_move", .name = "Export Project Archive"},
    {.id = "file.print", .file = "print", .name = "Print"},

    // -------------------------------------------------------------------------
    // EDIT MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "edit.undo", .file = "undo", .name = "Undo"},
    {.id = "edit.redo", .file = "redo", .name = "Redo"},
    {.id = "edit.cut", .file = "content_cut", .name = "Cut"},
    {.id = "edit.cutToClippings", .file = "move_to_inbox", .name = "Cut to Clippings"},
    {.id = "edit.copy", .file = "content_copy", .name = "Copy"},
    {.id = "edit.paste", .file = "content_paste", .name = "Paste"},
    // As Word's paste options: a brush keeps the source's look, plain text leaves it
    {.id = "edit.pasteSourceFormatting", .file = "brush", .name = "Paste with Source Formatting"},
    {.id = "edit.pasteMergeFormatting", .file = "style", .name = "Paste and Merge Formatting"},
    {.id = "edit.pasteTextOnly", .file = "text_snippet", .name = "Paste Text Only"},
    {.id = "edit.pasteSpecial", .file = "content_paste_go", .name = "Paste Special"},
    {.id = "edit.delete", .file = "delete", .name = "Delete"},
    // The pencil: the icon set has no icon of its own for renaming
    {.id = "edit.rename", .file = "edit", .name = "Rename"},
    {.id = "edit.selectAll", .file = "select_all", .name = "Select All"},
    {.id = "edit.selectWord", .file = "highlight_alt", .name = "Select Word"},
    {.id = "edit.selectParagraph", .file = "segment", .name = "Select Paragraph"},
    {.id = "edit.find", .file = "search", .name = "Find"},
    {.id = "edit.findNext", .file = "navigate_next", .name = "Find Next"},
    {.id = "edit.findPrevious", .file = "navigate_before", .name = "Find Previous"},
    {.id = "edit.findReplace", .file = "find_replace", .name = "Find & Replace"},
    {.id = "edit.findInBook", .file = "search", .name = "Find in Book"},
    {.id = "edit.goTo", .file = "arrow_forward", .name = "Go To"},
    {.id = "edit.nextTodo", .file = "navigate_next", .name = "Next To Do"},
    {.id = "edit.previousTodo", .file = "navigate_before", .name = "Previous To Do"},
    {.id = "edit.preferences", .file = "settings", .name = "Preferences"},
    {.id = "edit.settings", .file = "settings", .name = "Settings"},

    // -------------------------------------------------------------------------
    // BOOK MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "book.addElement", .file = "add_box", .name = "Add Element"},
    {.id = "book.newChapter", .file = "article", .name = "New Chapter"},
    {.id = "book.newVolume", .file = "book", .name = "New Volume"},
    {.id = "book.takeOutVolume", .file = "create_new_folder", .name = "Take Out as a Book"},
    {.id = "book.joinVolume", .file = "layers", .name = "Join Book as Volume"},
    {.id = "book.newSpread", .file = "auto_stories", .name = "New Spread"},
    {.id = "book.spread", .file = "auto_stories", .name = "Spread"},
    {.id = "spread.fold", .file = "align_horizontal_center", .name = "Spine Band"},
    {.id = "spread.guides", .file = "text_frame", .name = "Picture Area"},
    {.id = "book.newScene", .file = "theaters", .name = "New Scene"},
    {.id = "book.newCharacter", .file = "person", .name = "New Character"},
    {.id = "book.newLocation", .file = "place", .name = "New Location"},
    {.id = "book.newItem", .file = "add_box", .name = "New Item"},
    {.id = "book.newMindMap", .file = "account_tree", .name = "New Mind Map"},
    {.id = "book.newTimeline", .file = "timeline", .name = "New Timeline"},
    {.id = "book.linkParagraphCard", .file = "link", .name = "Link Paragraph with Card"},
    {.id = "book.openCardAtCursor", .file = "folder_open", .name = "Open Card at Cursor"},
    {.id = "book.chapterBreak", .file = "horizontal_split", .name = "Chapter Break"},
    {.id = "book.sceneBreak", .file = "more_horiz", .name = "Scene Break"},
    {.id = "book.dictionary", .file = "abc", .name = "Book Dictionary"},
    {.id = "book.properties", .file = "tune", .name = "Book Properties"},

    // -------------------------------------------------------------------------
    // INSERT MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "insert.image", .file = "add_photo_alternate", .name = "Insert Image"},
    {.id = "insert.table", .file = "table_chart", .name = "Insert Table"},
    {.id = "insert.caption", .file = "subtitles", .name = "Insert Caption"},
    {.id = "insert.crossReference", .file = "shortcut", .name = "Insert Cross-Reference"},
    {.id = "insert.figureList", .file = "photo_library", .name = "Insert List of Figures"},
    {.id = "insert.link", .file = "link", .name = "Insert Link"},
    {.id = "insert.footnote", .file = "short_text", .name = "Insert Footnote"},
    {.id = "insert.endnote", .file = "notes", .name = "Insert Endnote"},
    {.id = "insert.footnoteSettings", .file = "format_list_numbered", .name = "Footnote Layout"},
    {.id = "insert.annotation", .file = "edit_note", .name = "Add Annotation"},
    {.id = "insert.comment", .file = "add_comment", .name = "Add Comment"},
    {.id = "insert.todo", .file = "check_circle", .name = "Add To Do"},
    {.id = "insert.note", .file = "sticky_note_2", .name = "Add Note"},
    {.id = "insert.specialChar", .file = "emoji_symbols", .name = "Insert Special Character"},
    {.id = "insert.quickCharacter", .file = "bolt", .name = "Quick Character"},
    {.id = "insert.quickInsert", .file = "text_snippet", .name = "Quick Insert"},
    {.id = "insert.clipping", .file = "outbox", .name = "Clipping from the Workshop"},
    {.id = "clipping.restore", .file = "input", .name = "Restore to Its Place"},
    {.id = "clipping.showOrigin", .file = "place", .name = "Go to Its Place"},
    {.id = "insert.dateTime", .file = "schedule", .name = "Insert Date/Time"},
    {.id = "insert.field", .file = "data_object", .name = "Insert Field"},
    {.id = "insert.date", .file = "event", .name = "Today's Date as Text"},
    {.id = "insert.time", .file = "schedule", .name = "Current Time as Text"},
    {.id = "insert.horizontalLine", .file = "horizontal_rule", .name = "Insert Horizontal Line"},
    {.id = "insert.sceneBreak", .file = "more_horiz", .name = "Insert Scene Break"},
    {.id = "insert.pageBreak", .file = "horizontal_split", .name = "Insert Page Break"},
    // Material has no icons of the hyphen and the dashes: theirs are the program's own, of
    // their lengths, the non-breaking hyphen with a tie under it
    {.id = "insert.noBreakSpace", .file = "space_bar", .name = "Insert Non-breaking Space"},
    {.id = "insert.nonBreakingHyphen",
     .file = "non_breaking_hyphen",
     .name = "Insert Non-breaking Hyphen"},
    {.id = "insert.optionalHyphen", .file = "wrap_text", .name = "Insert Optional Hyphen"},
    {.id = "insert.enDash", .file = "en_dash", .name = "Insert En Dash"},
    {.id = "insert.emDash", .file = "em_dash", .name = "Insert Em Dash"},

    // -------------------------------------------------------------------------
    // FORMAT MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "format.font", .file = "text_format", .name = "Font"},
    {.id = "format.style.heading1", .file = "looks_one", .name = "Heading 1"},
    {.id = "format.style.heading2", .file = "looks_two", .name = "Heading 2"},
    {.id = "format.style.heading3", .file = "looks_3", .name = "Heading 3"},
    {.id = "format.style.body", .file = "subject", .name = "Normal"},
    {.id = "format.style.quote", .file = "format_quote", .name = "Block Quote"},
    {.id = "format.style.dialogue", .file = "forum", .name = "Dialogue"},
    {.id = "format.style.code", .file = "code", .name = "Code Block"},
    {.id = "format.style.new", .file = "add_box", .name = "New Style"},
    {.id = "format.style.modify", .file = "edit", .name = "Modify Style"},
    {.id = "format.style.delete", .file = "delete", .name = "Delete Style"},
    {.id = "format.style.manage", .file = "style", .name = "Manage Styles"},
    {.id = "format.bold", .file = "format_bold", .name = "Bold"},
    {.id = "format.italic", .file = "format_italic", .name = "Italic"},
    {.id = "format.underline", .file = "format_underlined", .name = "Underline"},
    {.id = "format.strikethrough", .file = "strikethrough_s", .name = "Strikethrough"},
    {.id = "format.superscript", .file = "superscript", .name = "Superscript"},
    {.id = "format.subscript", .file = "subscript", .name = "Subscript"},
    {.id = "format.smallCaps", .file = "text_fields", .name = "Small Caps"},
    {.id = "format.allCaps", .file = "abc", .name = "All Caps"},
    {.id = "format.case.sentence", .file = "short_text", .name = "Sentence case"},
    {.id = "format.case.lower", .file = "text_decrease", .name = "lowercase"},
    {.id = "format.case.upper", .file = "text_increase", .name = "UPPERCASE"},
    {.id = "format.case.capitalize", .file = "title", .name = "Capitalize Each Word"},
    {.id = "format.case.toggle", .file = "swap_vert", .name = "tOGGLE cASE"},
    {.id = "format.alignLeft", .file = "format_align_left", .name = "Align Left"},
    {.id = "format.alignCenter", .file = "format_align_center", .name = "Align Center"},
    {.id = "format.alignRight", .file = "format_align_right", .name = "Align Right"},
    {.id = "format.justify", .file = "format_align_justify", .name = "Justify"},
    {.id = "format.tabGuide.toggle",
     .file = "align_horizontal_center",
     .name = "Set or Remove Tab Guide"},
    {.id = "format.tabGuide.moveLeft", .file = "arrow_back", .name = "Move Tab Guide Left"},
    {.id = "format.tabGuide.moveRight", .file = "arrow_forward", .name = "Move Tab Guide Right"},
    {.id = "format.tabGuide.removeAll", .file = "close", .name = "Remove All Tab Guides"},
    {.id = "format.increaseIndent", .file = "format_indent_increase", .name = "Increase Indent"},
    {.id = "format.decreaseIndent", .file = "format_indent_decrease", .name = "Decrease Indent"},
    {.id = "format.bullets", .file = "format_list_bulleted", .name = "Bullets"},
    {.id = "format.numbering", .file = "format_list_numbered", .name = "Numbering"},
    {.id = "format.bulletsNumbering",
     .file = "format_list_numbered",
     .name = "Bullets and Numbering"},
    {.id = "format.page", .file = "fit_page", .name = "Page Size and Margins"},
    {.id = "format.listSets", .file = "view_list", .name = "Pick List Set"},
    {.id = "format.fontColor", .file = "format_color_text", .name = "Font Color"},
    {.id = "format.highlightColor", .file = "border_color", .name = "Highlight Color"},
    {.id = "format.copyFormatting", .file = "format_paint", .name = "Copy Formatting"},
    {.id = "format.pasteFormatting", .file = "brush", .name = "Paste Formatting"},
    // The items of the color submenus (gui/widgets/color_menu.h)
    {.id = "format.noColor", .file = "format_color_reset", .name = "No Color"},
    {.id = "format.moreColors", .file = "palette", .name = "More Colors"},
    {.id = "format.clearFormatting", .file = "format_clear", .name = "Clear Formatting"},
    {.id = "format.paragraph", .file = "notes", .name = "Paragraph"},

    // -------------------------------------------------------------------------
    // TABLE MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "table.insert", .file = "table_chart", .name = "Insert Table"},
    {.id = "table.insertRowsAbove", .file = "arrow_upward", .name = "Insert Rows Above"},
    {.id = "table.insertRowsBelow", .file = "arrow_downward", .name = "Insert Rows Below"},
    {.id = "table.insertColumnsLeft", .file = "arrow_back", .name = "Insert Columns to the Left"},
    {.id = "table.insertColumnsRight",
     .file = "arrow_forward",
     .name = "Insert Columns to the Right"},
    {.id = "table.deleteRows", .file = "delete", .name = "Delete Rows"},
    {.id = "table.deleteColumns", .file = "delete", .name = "Delete Columns"},
    {.id = "table.deleteTable", .file = "delete", .name = "Delete Table"},
    {.id = "table.selectCell", .file = "highlight_alt", .name = "Select Cell"},
    {.id = "table.selectRow", .file = "view_list", .name = "Select Row"},
    {.id = "table.selectColumn", .file = "view_module", .name = "Select Column"},
    {.id = "table.selectTable", .file = "select_all", .name = "Select Table"},
    {.id = "table.mergeCells", .file = "zoom_out_map", .name = "Merge Cells"},
    {.id = "table.splitCells", .file = "horizontal_split", .name = "Split Cells"},
    {.id = "table.distributeRows", .file = "swap_vert", .name = "Distribute Rows Evenly"},
    {.id = "table.distributeColumns", .file = "swap_horiz", .name = "Distribute Columns Evenly"},
    {.id = "table.headerRows", .file = "view_headline", .name = "Repeat Header Rows"},
    {.id = "table.sort", .file = "sort", .name = "Sort"},
    {.id = "table.textToTable", .file = "grid_on", .name = "Text to Table"},
    {.id = "table.tableToText", .file = "subject", .name = "Table to Text"},
    {.id = "table.caption", .file = "subtitles", .name = "Insert Caption"},
    {.id = "table.properties", .file = "tune", .name = "Table Properties"},

    // -------------------------------------------------------------------------
    // IMAGE MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "image.properties", .file = "image", .name = "Image Properties"},
    {.id = "image.addCaption", .file = "subtitles", .name = "Insert Caption"},
    {.id = "image.altText", .file = "notes", .name = "Alternative Text"},
    {.id = "image.wrapInline", .file = "view_agenda", .name = "In the Text"},
    {.id = "image.wrapSquareLeft", .file = "format_align_right", .name = "Image on the Left"},
    {.id = "image.wrapSquareRight", .file = "format_align_left", .name = "Image on the Right"},
    {.id = "image.wrapTopBottom", .file = "horizontal_split", .name = "Text Above and Below"},
    {.id = "image.rotateRight", .file = "rotate_right", .name = "Rotate Right 90°"},
    {.id = "image.rotateLeft", .file = "rotate_left", .name = "Rotate Left 90°"},
    {.id = "image.flipHorizontal", .file = "swap_horiz", .name = "Flip Horizontally"},
    {.id = "image.flipVertical", .file = "swap_vert", .name = "Flip Vertically"},
    {.id = "image.rotateOptions", .file = "tune", .name = "More Rotation Options"},
    {.id = "image.filterNone", .file = "image", .name = "Original"},
    {.id = "image.filterGrayscale", .file = "contrast", .name = "Grayscale"},
    {.id = "image.filterSepia", .file = "brush", .name = "Sepia"},
    {.id = "image.filterBlackWhite", .file = "contrast_square", .name = "Black and White"},
    {.id = "image.filterWash", .file = "format_color_reset", .name = "Washout"},
    {.id = "image.colorOptions", .file = "tune", .name = "Colors and Brightness"},
    {.id = "image.filterAll", .file = "photo_filter", .name = "Same Filter for All Images"},
    {.id = "image.crop", .file = "crop", .name = "Crop"},
    {.id = "image.originalSize", .file = "fit_screen", .name = "Original Size"},
    {.id = "image.change", .file = "swap_horizontal_circle", .name = "Change Image"},
    {.id = "image.saveAs", .file = "save_as", .name = "Save as Image"},

    // -------------------------------------------------------------------------
    // TOOLS MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "tools.stats.full", .file = "analytics", .name = "Full Statistics"},
    {.id = "tools.stats.wordCount", .file = "label", .name = "Word Count"},
    {.id = "tools.spellcheck", .file = "spellcheck", .name = "Spellcheck"},
    {.id = "tools.nextMisspelling", .file = "fact_check", .name = "Next Misspelling"},
    {.id = "tools.grammar", .file = "grading", .name = "Grammar Check"},
    {.id = "tools.autocorrect", .file = "auto_fix_normal", .name = "Auto-correct"},
    {.id = "tools.repetitions", .file = "repeat", .name = "Word Repetitions"},
    {.id = "tools.nextRepetition", .file = "repeat", .name = "Next Repetition"},
    {.id = "tools.backupNow", .file = "backup", .name = "Backup Now"},
    {.id = "tools.autoSaveSettings", .file = "sync", .name = "Auto-Save Settings"},
    {.id = "tools.plugins.manager", .file = "extension", .name = "Plugin Manager"},
    {.id = "tools.plugins.updates", .file = "system_update", .name = "Plugin Updates"},
    {.id = "tools.plugins.reload", .file = "refresh", .name = "Reload Plugins"},
    {.id = "tools.challenges", .file = "emoji_events", .name = "Writing Challenges"},
    {.id = "tools.addChallenge", .file = "add_challenge", .name = "Add Challenge"},
    {.id = "tools.writingGoals", .file = "track_changes", .name = "Writing Goals"},
    {.id = "tools.writingSchedule", .file = "calendar_month", .name = "Writing Schedule"},
    {.id = "tools.statsSettings", .file = "tune", .name = "Statistics Settings"},
    // The button on the graph of the statistics bar that puts now in the middle
    {.id = "stats.nowInMiddle", .file = "align_horizontal_center", .name = "Now in the Middle"},
    {.id = "tools.readability", .file = "auto_stories", .name = "Readability Analysis"},
    {.id = "tools.publishing.linkPoint", .file = "link", .name = "Link to a Point"},
    {.id = "publishing.changeTemplate", .file = "edit", .name = "Change Template"},
    {.id = "tools.toolbarManager", .file = "build", .name = "Toolbar Manager"},

    // -------------------------------------------------------------------------
    // ASSISTANT MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "assistant", .file = "pets", .name = "AI Assistant"},
    {.id = "assistant.ask", .file = "psychology", .name = "Ask Assistant"},
    {.id = "assistant.switch", .file = "swap_horiz", .name = "Switch Assistant"},
    {.id = "assistant.action.style", .file = "brush", .name = "Style Suggestions"},
    {.id = "assistant.action.plot", .file = "auto_graph", .name = "Plot Analysis"},
    {.id = "assistant.action.research", .file = "science", .name = "Research Help"},
    {.id = "assistant.action.speedDraft", .file = "flash_on", .name = "Speed Draft"},
    {.id = "assistant.action.grammar", .file = "fact_check", .name = "Grammar Assistant"},
    {.id = "assistant.settings", .file = "settings", .name = "Assistant Settings"},

    // -------------------------------------------------------------------------
    // VIEW MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "view.dashboard", .file = "home", .name = "Dashboard"},
    {.id = "view.plotBoard", .file = "view_module", .name = "Plot Board"},
    {.id = "book.publishing", .file = "outbox", .name = "For Publishers"},
    {.id = "view.outline", .file = "table_chart", .name = "Outline"},
    // The point of view, the place and the time of the action on the cards of the plot board
    {.id = "plotBoard.pov", .file = "visibility", .name = "Point of View"},
    {.id = "plotBoard.place", .file = "place", .name = "Place"},
    {.id = "plotBoard.time", .file = "schedule", .name = "Time of the Action"},
    // The commands of the bar over the plan of the book
    {.id = "plotBoard.planText", .file = "add_box", .name = "Chapter in the Plan"},
    {.id = "plotBoard.planScene", .file = "view_agenda", .name = "Scene in the Plan"},
    {.id = "plotBoard.createFile", .file = "note_add", .name = "Create the Chapter File"},
    {.id = "plotBoard.writeScene", .file = "edit_note", .name = "Write the Scene"},
    {.id = "plotBoard.state", .file = "label", .name = "State"},
    {.id = "plotBoard.chronology", .file = "timeline", .name = "Chronology"},
    {.id = "plotBoard.periods", .file = "calendar_month", .name = "Periods of the Story"},
    {.id = "plotBoard.outside", .file = "event", .name = "Event outside the Text"},
    {.id = "view.navigator", .file = "import_contacts", .name = "Navigator"},
    {.id = "view.search", .file = "search", .name = "Search Panel"},
    {.id = "view.properties", .file = "tune", .name = "Properties"},
    // The icon of Format > Text Style: the styles are the panel's
    {.id = "view.paragraph", .file = "format_shapes", .name = "Paragraph and Styles"},
    {.id = "view.assistant", .file = "pets", .name = "Assistant"},
    {.id = "view.log", .file = "description", .name = "Log"},
    {.id = "view.annotations", .file = "comment", .name = "Annotations"},
    {.id = "view.footnotes", .file = "superscript", .name = "Footnotes"},
    {.id = "view.figures", .file = "photo_library", .name = "Images and Tables"},
    {.id = "view.spelling", .file = "spellcheck", .name = "Spelling and Grammar"},
    {.id = "view.repetitionsPanel", .file = "repeat", .name = "Repetitions"},
    {.id = "view.statistics", .file = "bar_chart", .name = "Statistics"},
    {.id = "view.notifications", .file = "notifications", .name = "Notifications"},
    {.id = "view.perspectives.writer", .file = "edit", .name = "Writer Perspective"},
    {.id = "view.perspectives.editor", .file = "rate_review", .name = "Editor Perspective"},
    {.id = "view.perspectives.researcher", .file = "science", .name = "Researcher Perspective"},
    {.id = "view.perspectives.planner", .file = "event_note", .name = "Planner Perspective"},
    {.id = "view.perspectives.manage", .file = "dashboard", .name = "Manage Perspectives"},
    {.id = "view.perspectives.save", .file = "save_as", .name = "Save Current Perspective"},
    {.id = "view.toolbars.standard", .file = "view_headline", .name = "Standard Toolbar"},
    {.id = "view.toolbars.format", .file = "text_format", .name = "Format Toolbar"},
    {.id = "view.toolbars.book", .file = "menu_book", .name = "Book Toolbar"},
    {.id = "view.toolbars.quickAccess", .file = "bolt", .name = "Quick Access"},
    {.id = "view.toolbars.customize", .file = "build", .name = "Customize Toolbars"},
    {.id = "view.showStatusBar", .file = "horizontal_split", .name = "Status Bar"},
    {.id = "view.showStatsBar", .file = "insert_chart", .name = "Stats Bar"},
    {.id = "view.showFormattingMarks", .file = "format_paragraph", .name = "Formatting Marks"},
    {.id = "view.repetitionMarks", .file = "repeat", .name = "Repetitions in Text"},
    {.id = "view.zoomIn", .file = "zoom_in", .name = "Zoom In"},
    {.id = "view.zoomOut", .file = "zoom_out", .name = "Zoom Out"},
    {.id = "view.resetZoom", .file = "fit_screen", .name = "Reset Zoom"},
    {.id = "view.zoomPageWidth", .file = "fit_page_width", .name = "Page Width"},
    {.id = "view.zoomWholePage", .file = "fit_page", .name = "Whole Page"},
    {.id = "view.mode.continuous", .file = "view_headline", .name = "Continuous"},
    {.id = "view.mode.page", .file = "text_snippet", .name = "Page Layout"},
    {.id = "view.mode.distraction-free", .file = "edit_note", .name = "Distraction-Free"},
    {.id = "view.focus", .file = "center_focus_strong", .name = "Focus"},
    {.id = "view.typewriter", .file = "keyboard_alt", .name = "Typewriter Scrolling"},
    {.id = "view.darkPaper", .file = "contrast_square", .name = "Dark Paper"},
    // The preview of a picture: turned by a right angle, or as a negative
    {.id = "view.rotateLeft", .file = "rotate_left", .name = "Rotate Left"},
    {.id = "view.rotateRight", .file = "rotate_right", .name = "Rotate Right"},
    {.id = "view.negative", .file = "contrast", .name = "Negative"},
    {.id = "view.textFrameBorder", .file = "text_frame", .name = "Text Frame Border"},
    {.id = "view.marginNumbers.none", .file = "margin_numbers_off", .name = "No Numbering"},
    {.id = "view.marginNumbers.lines", .file = "margin_line_numbers", .name = "Line Numbers"},
    {.id = "view.marginNumbers.paragraphs",
     .file = "margin_paragraph_numbers",
     .name = "Paragraph Numbers"},
    {.id = "view.marginNumbers.settings", .file = "tune", .name = "Numbering Settings"},
    {.id = "view.annotationCards",
     .file = "annotation_cards",
     .name = "Annotation Cards Under Paragraphs"},
    {.id = "view.collapseAllAnnotations",
     .file = "unfold_less",
     .name = "Collapse All Annotations"},
    {.id = "view.expandAllAnnotations", .file = "unfold_more", .name = "Expand All Annotations"},
    {.id = "view.resetLayout", .file = "dashboard", .name = "Reset Layout"},
    {.id = "view.fullScreen", .file = "fullscreen", .name = "Full Screen"},

    // -------------------------------------------------------------------------
    // WINDOW MENU ICONS (DocumentWindows)
    // -------------------------------------------------------------------------
    {.id = "window.new", .file = "open_in_new", .name = "New Window"},
    {.id = "window.moveTabToNewWindow", .file = "move_to_end", .name = "Move Tab to New Window"},
    {.id = "window.returnTab", .file = "move_to_start", .name = "Return Tab to Book Window"},
    {.id = "window.next", .file = "navigate_next", .name = "Next Window"},
    {.id = "window.previous", .file = "navigate_before", .name = "Previous Window"},
    {.id = "window.settings", .file = "settings", .name = "Window Settings"},

    // -------------------------------------------------------------------------
    // SUBMENU ICONS (MenuBuilder::submenuIconId)
    // -------------------------------------------------------------------------
    {.id = "menu.import", .file = "input", .name = "Import"},
    {.id = "menu.export", .file = "share", .name = "Export"},
    {.id = "menu.recentBooks", .file = "history", .name = "Recent Books"},
    {.id = "menu.formattingCharacter", .file = "format_paragraph", .name = "Formatting Character"},
    {.id = "menu.textStyle", .file = "format_shapes", .name = "Text Style"},
    {.id = "menu.textEffects", .file = "format_strikethrough", .name = "Text Effects"},
    {.id = "menu.changeCase", .file = "format_size", .name = "Change Case"},
    {.id = "menu.alignText", .file = "format_align_left", .name = "Align Text"},
    {.id = "menu.tableInsert", .file = "add_box", .name = "Insert"},
    {.id = "menu.tableDelete", .file = "delete", .name = "Delete"},
    {.id = "menu.tableSelect", .file = "select_all", .name = "Select"},
    {.id = "menu.tableConvert", .file = "swap_horiz", .name = "Convert"},
    {.id = "menu.imageWrap", .file = "wrap_text", .name = "Wrap Text"},
    {.id = "menu.imageRotate", .file = "rotate_right", .name = "Rotate"},
    {.id = "menu.imageFilter", .file = "palette", .name = "Filter"},
    {.id = "menu.statistics", .file = "bar_chart", .name = "Statistics"},
    {.id = "menu.plugins", .file = "extension", .name = "Plugins"},
    {.id = "menu.assistantActions", .file = "lightbulb", .name = "Assistant Actions"},
    {.id = "menu.viewMode", .file = "visibility", .name = "View Mode"},
    {.id = "menu.zoom", .file = "zoom_in", .name = "Zoom"},
    {.id = "menu.marginNumbers", .file = "margin_line_numbers", .name = "Margin Numbering"},
    {.id = "menu.panels", .file = "view_sidebar", .name = "Panels"},
    {.id = "menu.perspectives", .file = "view_quilt", .name = "Perspectives"},
    {.id = "menu.toolbars", .file = "build", .name = "Toolbars"},
    {.id = "menu.toDos", .file = "check_circle", .name = "To Dos"},

    // -------------------------------------------------------------------------
    // LOG PANEL TOOLBAR ICONS (OpenSpec #00024)
    // -------------------------------------------------------------------------
    {.id = "log.options", .file = "settings", .name = "Log Options"},
    {.id = "log.openFolder", .file = "folder_open", .name = "Open Log Folder"},
    {.id = "log.copy", .file = "content_copy", .name = "Copy Log"},
    {.id = "log.clear", .file = "delete", .name = "Clear Log"},

    // -------------------------------------------------------------------------
    // HELP MENU ICONS
    // -------------------------------------------------------------------------
    {.id = "help.help", .file = "help", .name = "Help"},
    // OpenSpec #00037: help toolbar icon
    {.id = "help.manual", .file = "help", .name = "Kalahari Help"},
    {.id = "help.about", .file = "info", .name = "About"},
    {.id = "help.tutorial", .file = "school", .name = "Tutorial"},
    {.id = "help.shortcuts", .file = "keyboard", .name = "Keyboard Shortcuts"},
    {.id = "help.tipsTricks", .file = "tips_and_updates", .name = "Tips & Tricks"},
    {.id = "help.whatsNew", .file = "new_releases", .name = "What's New"},
    {.id = "help.reportBug", .file = "bug_report", .name = "Report Bug"},
    {.id = "help.suggestFeature", .file = "feedback", .name = "Suggest Feature"},
    {.id = "help.communityForum", .file = "forum", .name = "Community Forum"},
    {.id = "help.checkUpdates", .file = "update", .name = "Check for Updates"},

    // -------------------------------------------------------------------------
    // COMMON/UTILITY ICONS (for UI elements, dialogs, etc.)
    // -------------------------------------------------------------------------
    {.id = "common.palette", .file = "palette", .name = "Color"},
    {.id = "common.check", .file = "check", .name = "Check"},
    {.id = "common.checkCircle", .file = "check_circle", .name = "Check Circle"},
    {.id = "common.cancel", .file = "cancel", .name = "Cancel"},
    {.id = "common.error", .file = "error", .name = "Error"},
    {.id = "common.warning", .file = "warning", .name = "Warning"},
    {.id = "common.notifications", .file = "notifications", .name = "Notifications"},
    {.id = "common.home", .file = "home", .name = "Home"},
    {.id = "common.menu", .file = "menu", .name = "Menu"},
    {.id = "common.moreVert", .file = "more_vert", .name = "More Options"},
    {.id = "common.moreHoriz", .file = "more_horiz", .name = "More Options Horizontal"},
    {.id = "common.expandMore", .file = "expand_more", .name = "Expand More"},
    {.id = "common.expandLess", .file = "expand_less", .name = "Expand Less"},
    {.id = "common.chevronRight", .file = "chevron_right", .name = "Chevron Right"},
    {.id = "common.chevronLeft", .file = "chevron_left", .name = "Chevron Left"},
    {.id = "common.arrowBack", .file = "arrow_back", .name = "Arrow Back"},
    {.id = "common.arrowForward", .file = "arrow_forward", .name = "Arrow Forward"},
    {.id = "common.arrowUpward", .file = "arrow_upward", .name = "Arrow Up"},
    {.id = "common.arrowDownward", .file = "arrow_downward", .name = "Arrow Down"},
    {.id = "common.delete", .file = "delete", .name = "Delete"},
    // The views of a window: Insert > Special Character...
    {.id = "common.gridView", .file = "grid_view", .name = "Grid"},
    {.id = "common.listView", .file = "view_list", .name = "List"},
    // A favorite (the characters of Insert > Special Character...)
    {.id = "common.favorite", .file = "star", .name = "Favorite"},
    // Small "+" and "-" buttons of a list: add a row, take it out
    {.id = "common.add", .file = "add", .name = "Add"},
    {.id = "common.remove", .file = "remove", .name = "Remove"},
    {.id = "common.link", .file = "link", .name = "Link"},
    {.id = "common.image", .file = "image", .name = "Picture"},
    // Where a material comes from: a web page, a picture on the web, neither a file nor an
    // address (a paper book, a talk, a quotation)
    {.id = "material.page", .file = "public", .name = "Web Page"},
    {.id = "material.webPicture", .file = "web_picture", .name = "Picture on the Web"},
    {.id = "material.noFile", .file = "quote_card", .name = "Material Without a File"},
    // Kinds of materials: a book or an article, a sound or a film
    {.id = "material.publication", .file = "menu_book", .name = "Publication"},
    {.id = "material.recording", .file = "play_circle", .name = "Recording"},
    // The materials of the cover: the kind, and what each material is
    {.id = "material.cover", .file = "book_cover", .name = "Cover"},
    // The texts for publishers: the kind, a sentence about the book, a synopsis, the set
    {.id = "material.publishing", .file = "outbox", .name = "Texts for Publishers"},
    {.id = "material.publishingPitch", .file = "subtitles", .name = "Sentence About the Book"},
    {.id = "material.publishingSynopsis", .file = "article", .name = "Synopsis"},
    {.id = "material.publishingSet", .file = "view_agenda", .name = "Set for Publishers"},
    {.id = "material.coverBlurb", .file = "subject", .name = "Cover Description"},
    {.id = "material.coverTagline", .file = "short_text", .name = "Tagline"},
    {.id = "material.coverOpinion", .file = "rate_review", .name = "Opinion or Recommendation"},
    {.id = "material.coverDesign", .file = "brush", .name = "Cover Design or Sketch"},
    {.id = "material.coverNote", .file = "edit_note", .name = "Cover Note"},
    {.id = "material.coverBio", .file = "person", .name = "Author Bio"},
    {.id = "material.coverAuthorPhoto", .file = "photo_library", .name = "Author Photo"},
    // The sheets of the plan of the cover: the cover and the jacket, the endpapers
    {.id = "cover.sheet", .file = "book_cover", .name = "Sheet of the Cover Plan"},
    {.id = "cover.endpapers", .file = "menu_book", .name = "Endpapers"},
    // Chosen for the cover, rejected
    {.id = "cover.choose", .file = "star", .name = "Choose for the Cover"},
    {.id = "cover.reject", .file = "cancel", .name = "Reject"},
    // A file opened in the program the system gives it
    {.id = "common.openExternal", .file = "open_in_new", .name = "Open in System Program"},
    // Aliases for dialog buttons (navigation.up, navigation.down, action.delete)
    {.id = "navigation.up", .file = "arrow_upward", .name = "Move Up"},
    {.id = "navigation.down", .file = "arrow_downward", .name = "Move Down"},
    {.id = "navigation.top", .file = "move_to_start", .name = "Move to Start"},
    {.id = "navigation.bottom", .file = "move_to_end", .name = "Move to End"},
    {.id = "action.delete", .file = "delete", .name = "Delete"},
    {.id = "common.firstPage", .file = "first_page", .name = "First Page"},
    {.id = "common.lastPage", .file = "last_page", .name = "Last Page"},
    // The preview of a PDF file: its bar, its side panel and the commands of a selection
    {.id = "material.pdf", .file = "picture_as_pdf", .name = "PDF File"},
    {.id = "pdf.sidePanel", .file = "view_sidebar", .name = "Side Panel"},
    {.id = "pdf.layoutContinuous", .file = "view_agenda", .name = "Pages One under Another"},
    {.id = "pdf.layoutSingle", .file = "description", .name = "One Page at a Time"},
    {.id = "pdf.layoutTwo", .file = "import_contacts", .name = "Two Pages Side by Side"},
    {.id = "pdf.bookmarks", .file = "bookmark", .name = "Bookmarks"},
    {.id = "pdf.contents", .file = "toc", .name = "Contents"},
    {.id = "pdf.thumbnails", .file = "grid_view", .name = "Thumbnails"},
    {.id = "pdf.results", .file = "search", .name = "Search Results"},
    {.id = "pdf.quote", .file = "format_quote", .name = "Create Quote"},
    {.id = "pdf.card", .file = "edit", .name = "Material Card"},
    {.id = "pdf.highlight", .file = "border_color", .name = "Highlight"},
    {.id = "common.sort", .file = "sort", .name = "Sort"},
    {.id = "common.filterList", .file = "filter_list", .name = "Filter"},
    {.id = "common.lock", .file = "lock", .name = "Lock"},
    {.id = "common.lockOpen", .file = "lock_open", .name = "Unlock"},
    {.id = "common.print", .file = "print", .name = "Print"},
    {.id = "common.share", .file = "share", .name = "Share"},
    {.id = "common.attachFile", .file = "attach_file", .name = "Attach File"},
    {.id = "common.file", .file = "description", .name = "File"},
    {.id = "common.filePresent", .file = "file_present", .name = "File Present"},
    {.id = "common.folder", .file = "folder", .name = "Folder"},
    {.id = "common.createNewFolder", .file = "create_new_folder", .name = "Create Folder"},
    {.id = "common.driveFileMove", .file = "drive_file_move", .name = "Move File"},
    {.id = "common.fileCopy", .file = "file_copy", .name = "Copy File"},
    {.id = "common.preview", .file = "visibility", .name = "Preview"},
    {.id = "common.download", .file = "download", .name = "Download"},
    // Dock title bar button icons (OpenSpec #00032)
    {.id = "dock.float", .file = "fullscreen_exit", .name = "Float"},
    {.id = "dock.close", .file = "close", .name = "Close"},
    // The settings of a panel
    {.id = "dock.settings", .file = "settings", .name = "Panel Settings"},
    // The button that puts the tabs in the middle of the window in more rows
    {.id = "tabs.rows", .file = "view_agenda", .name = "Tabs in More Rows"},
    // The button that lists all the tabs in the middle of the window, and Window > Tab List
    {.id = "tabs.list", .file = "expand_more", .name = "All Tabs"},
    {.id = "window.tabList", .file = "expand_more", .name = "Tab List"},

    // -------------------------------------------------------------------------
    // NEW ITEM DIALOG ICONS (OpenSpec #00033)
    // -------------------------------------------------------------------------
    {.id = "template.novel", .file = "auto_stories", .name = "Novel"},
    {.id = "template.shortStories", .file = "book", .name = "Short Stories"},
    {.id = "template.nonfiction", .file = "menu_book", .name = "Non-fiction"},
    {.id = "template.screenplay", .file = "theaters", .name = "Screenplay"},
    {.id = "template.poetry", .file = "edit_note", .name = "Poetry"},
    {.id = "template.empty", .file = "folder_open", .name = "User Project"},
    {.id = "template.chapter", .file = "article", .name = "Chapter"},
    {.id = "template.mindmap", .file = "account_tree", .name = "Mind Map"},
    {.id = "template.timeline", .file = "timeline", .name = "Timeline"},
    {.id = "template.note", .file = "sticky_note_2", .name = "Note"},
    {.id = "template.clipping", .file = "content_cut", .name = "Clipping"},
    {.id = "template.character", .file = "person", .name = "Character"},
    {.id = "template.location", .file = "place", .name = "Location"},
    // The window Card Fields: the fields of the cards of characters, locations and items
    {.id = "card.fields", .file = "toc", .name = "Card Fields"},

    // -------------------------------------------------------------------------
    // STRUCTURE ICONS (OpenSpec #00034)
    // Navigator panel section differentiation
    // -------------------------------------------------------------------------
    {.id = "structure.book", .file = "book", .name = "Book"},
    {.id = "structure.workshop", .file = "build", .name = "Workshop"},
    {.id = "structure.libraries", .file = "import_contacts", .name = "Libraries"},
    {.id = "structure.materials", .file = "attach_file", .name = "Materials"},
    {.id = "structure.frontmatter", .file = "first_page", .name = "Front Matter"},
    {.id = "structure.body", .file = "menu_book", .name = "Body"},
    {.id = "structure.backmatter", .file = "last_page", .name = "Back Matter"},
    {.id = "structure.part", .file = "folder_open", .name = "Part"},
    {.id = "structure.otherfiles", .file = "folder_open", .name = "Other Files"},
    {.id = "structure.unassigned", .file = "folder", .name = "Unassigned Files"},
    {.id = "project.book", .file = "auto_stories", .name = "Book Project"},

    // The views of a list of materials on its tab
    {.id = "materials.table", .file = "table_chart", .name = "Table"},
    {.id = "materials.tiles", .file = "view_module", .name = "Tiles"},
    {.id = "materials.columns", .file = "view_quilt", .name = "Columns"},
    // The list of the cover: its materials in groups by what they are, and the plan of the
    // cover; a kind of materials shown again in the Navigator
    {.id = "materials.groups", .file = "view_agenda", .name = "Group by Kind"},
    {.id = "materials.coverPlan", .file = "import_contacts", .name = "Cover Plan"},
    {.id = "materials.publishingSet", .file = "outbox", .name = "Set for the Publisher"},
    {.id = "materials.showKind", .file = "visibility", .name = "Show the Kind"},
});

}  // namespace

void registerAllIcons() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Registering icons with IconRegistry");
    auto& iconRegistry = core::IconRegistry::getInstance();
    for (const ProgramIcon& icon : ICONS) {
        iconRegistry.registerIcon(
            QString::fromUtf8(icon.id),
            QStringLiteral("resources/icons/twotone/%1.svg").arg(QString::fromUtf8(icon.file)),
            QString::fromUtf8(icon.name));
    }
    logger.debug("Registered {} icons with IconRegistry", ICONS.size());
}

} // namespace kalahari::gui
