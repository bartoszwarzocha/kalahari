// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file icon_registrar.cpp
/// @brief Application icon registration with IconRegistry
///
/// This module is extracted from MainWindow to reduce its size (OpenSpec #00038).
/// Contains all icon registrations for the application.

#include "kalahari/gui/icon_registrar.h"

#include "kalahari/core/icon_registry.h"
#include "kalahari/core/logger.h"

namespace kalahari::gui {

void registerAllIcons() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Registering icons with IconRegistry");

    auto& iconRegistry = core::IconRegistry::getInstance();

    // -------------------------------------------------------------------------
    // FILE MENU ICONS (Material Design twotone style)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("file.new", "resources/icons/twotone/note_add.svg", "New File");
    iconRegistry.registerIcon("file.new.project", "resources/icons/twotone/create_new_folder.svg", "New Book");
    iconRegistry.registerIcon("file.open", "resources/icons/twotone/folder_open.svg", "Open File");
    iconRegistry.registerIcon("file.close", "resources/icons/twotone/close.svg", "Close Book");
    iconRegistry.registerIcon("file.save", "resources/icons/twotone/save.svg", "Save");
    iconRegistry.registerIcon("file.saveAs", "resources/icons/twotone/save_as.svg", "Save As");
    iconRegistry.registerIcon("file.saveAll", "resources/icons/twotone/save_all.svg", "Save All");
    iconRegistry.registerIcon("file.saveVersion", "resources/icons/twotone/update.svg", "Save Version");
    iconRegistry.registerIcon("file.versionHistory", "resources/icons/twotone/history.svg", "Version History");
    // The versions in the list of Version History, by where they come from
    iconRegistry.registerIcon("version.manual", "resources/icons/twotone/draw.svg", "Version Saved by the Writer");
    iconRegistry.registerIcon("version.save", "resources/icons/twotone/schedule.svg", "Version Kept on Saving");
    iconRegistry.registerIcon("version.replaceAll", "resources/icons/twotone/find_replace.svg", "Version Kept before Replace All");
    iconRegistry.registerIcon("version.restore", "resources/icons/twotone/history.svg", "Version Kept before Restoring");
    iconRegistry.registerIcon("file.exit", "resources/icons/twotone/logout.svg", "Exit");
    iconRegistry.registerIcon("file.open.file", "resources/icons/twotone/description.svg", "Open File");
    iconRegistry.registerIcon("file.import.docx", "resources/icons/twotone/upload_file.svg", "Import DOCX");
    iconRegistry.registerIcon("file.import.markdown", "resources/icons/twotone/article.svg", "Import Markdown");
    iconRegistry.registerIcon("file.import.pdf", "resources/icons/twotone/picture_as_pdf.svg", "Import PDF");
    iconRegistry.registerIcon("file.import.text", "resources/icons/twotone/text_snippet.svg", "Import Text");
    iconRegistry.registerIcon("file.import.plugin", "resources/icons/twotone/extension.svg", "Import Other Formats");
    iconRegistry.registerIcon("file.import.scrivener", "resources/icons/twotone/integration_instructions.svg", "Import Scrivener");
    iconRegistry.registerIcon("file.import.archive", "resources/icons/twotone/folder_open.svg", "Import Project Archive");
    iconRegistry.registerIcon("file.export.docx", "resources/icons/twotone/download.svg", "Export DOCX");
    iconRegistry.registerIcon("file.export.pdf", "resources/icons/twotone/picture_as_pdf.svg", "Export PDF");
    iconRegistry.registerIcon("file.export.markdown", "resources/icons/twotone/code.svg", "Export Markdown");
    iconRegistry.registerIcon("file.export.epub", "resources/icons/twotone/auto_stories.svg", "Export EPUB");
    iconRegistry.registerIcon("file.export.latex", "resources/icons/twotone/functions.svg", "Export LaTeX");
    iconRegistry.registerIcon("file.export.icml", "resources/icons/twotone/view_quilt.svg", "Export InDesign ICML");
    iconRegistry.registerIcon("file.export.settings", "resources/icons/twotone/tune.svg", "Export Settings");
    iconRegistry.registerIcon("file.export.archive", "resources/icons/twotone/drive_file_move.svg", "Export Project Archive");
    iconRegistry.registerIcon("file.print", "resources/icons/twotone/print.svg", "Print");

    // -------------------------------------------------------------------------
    // EDIT MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("edit.undo", "resources/icons/twotone/undo.svg", "Undo");
    iconRegistry.registerIcon("edit.redo", "resources/icons/twotone/redo.svg", "Redo");
    iconRegistry.registerIcon("edit.cut", "resources/icons/twotone/content_cut.svg", "Cut");
    iconRegistry.registerIcon("edit.cutToClippings", "resources/icons/twotone/move_to_inbox.svg",
                              "Cut to Clippings");
    iconRegistry.registerIcon("edit.copy", "resources/icons/twotone/content_copy.svg", "Copy");
    iconRegistry.registerIcon("edit.paste", "resources/icons/twotone/content_paste.svg", "Paste");
    // As Word's paste options: a brush keeps the source's look, plain text leaves it
    iconRegistry.registerIcon("edit.pasteSourceFormatting", "resources/icons/twotone/brush.svg", "Paste with Source Formatting");
    iconRegistry.registerIcon("edit.pasteMergeFormatting", "resources/icons/twotone/style.svg", "Paste and Merge Formatting");
    iconRegistry.registerIcon("edit.pasteTextOnly", "resources/icons/twotone/text_snippet.svg", "Paste Text Only");
    iconRegistry.registerIcon("edit.pasteSpecial","resources/icons/twotone/content_paste_go.svg", "Paste Special");
    iconRegistry.registerIcon("edit.delete", "resources/icons/twotone/delete.svg", "Delete");
    // The pencil: the icon set has no icon of its own for renaming
    iconRegistry.registerIcon("edit.rename", "resources/icons/twotone/edit.svg", "Rename");
    iconRegistry.registerIcon("edit.selectAll", "resources/icons/twotone/select_all.svg", "Select All");
    iconRegistry.registerIcon("edit.selectWord", "resources/icons/twotone/highlight_alt.svg", "Select Word");
    iconRegistry.registerIcon("edit.selectParagraph", "resources/icons/twotone/segment.svg", "Select Paragraph");
    iconRegistry.registerIcon("edit.find", "resources/icons/twotone/search.svg", "Find");
    iconRegistry.registerIcon("edit.findNext", "resources/icons/twotone/navigate_next.svg", "Find Next");
    iconRegistry.registerIcon("edit.findPrevious", "resources/icons/twotone/navigate_before.svg", "Find Previous");
    iconRegistry.registerIcon("edit.findReplace", "resources/icons/twotone/find_replace.svg", "Find & Replace");
    iconRegistry.registerIcon("edit.findInBook", "resources/icons/twotone/search.svg", "Find in Book");
    iconRegistry.registerIcon("edit.goTo", "resources/icons/twotone/arrow_forward.svg", "Go To");
    iconRegistry.registerIcon("edit.nextTodo", "resources/icons/twotone/navigate_next.svg", "Next To Do");
    iconRegistry.registerIcon("edit.previousTodo", "resources/icons/twotone/navigate_before.svg", "Previous To Do");
    iconRegistry.registerIcon("edit.preferences", "resources/icons/twotone/settings.svg", "Preferences");
    iconRegistry.registerIcon("edit.settings", "resources/icons/twotone/settings.svg", "Settings");

    // -------------------------------------------------------------------------
    // BOOK MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("book.addElement", "resources/icons/twotone/add_box.svg", "Add Element");
    iconRegistry.registerIcon("book.newChapter", "resources/icons/twotone/article.svg", "New Chapter");
    iconRegistry.registerIcon("book.newVolume", "resources/icons/twotone/book.svg", "New Volume");
    iconRegistry.registerIcon("book.takeOutVolume", "resources/icons/twotone/create_new_folder.svg",
                              "Take Out as a Book");
    iconRegistry.registerIcon("book.joinVolume", "resources/icons/twotone/layers.svg",
                              "Join Book as Volume");
    iconRegistry.registerIcon("book.newSpread", "resources/icons/twotone/auto_stories.svg", "New Spread");
    iconRegistry.registerIcon("book.spread", "resources/icons/twotone/auto_stories.svg", "Spread");
    iconRegistry.registerIcon("spread.fold", "resources/icons/twotone/align_horizontal_center.svg",
                              "Spine Band");
    iconRegistry.registerIcon("spread.guides", "resources/icons/twotone/text_frame.svg",
                              "Picture Area");
    iconRegistry.registerIcon("book.newScene", "resources/icons/twotone/theaters.svg", "New Scene");
    iconRegistry.registerIcon("book.newCharacter", "resources/icons/twotone/person.svg", "New Character");
    iconRegistry.registerIcon("book.newLocation", "resources/icons/twotone/place.svg", "New Location");
    iconRegistry.registerIcon("book.newItem", "resources/icons/twotone/add_box.svg", "New Item");
    iconRegistry.registerIcon("book.newMindMap", "resources/icons/twotone/account_tree.svg", "New Mind Map");
    iconRegistry.registerIcon("book.newTimeline", "resources/icons/twotone/timeline.svg", "New Timeline");
    iconRegistry.registerIcon("book.linkParagraphCard", "resources/icons/twotone/link.svg", "Link Paragraph with Card");
    iconRegistry.registerIcon("book.openCardAtCursor", "resources/icons/twotone/folder_open.svg", "Open Card at Cursor");
    iconRegistry.registerIcon("book.chapterBreak", "resources/icons/twotone/horizontal_split.svg", "Chapter Break");
    iconRegistry.registerIcon("book.sceneBreak", "resources/icons/twotone/more_horiz.svg", "Scene Break");
    iconRegistry.registerIcon("book.dictionary", "resources/icons/twotone/abc.svg", "Book Dictionary");
    iconRegistry.registerIcon("book.properties", "resources/icons/twotone/tune.svg", "Book Properties");

    // -------------------------------------------------------------------------
    // INSERT MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("insert.image", "resources/icons/twotone/add_photo_alternate.svg", "Insert Image");
    iconRegistry.registerIcon("insert.table", "resources/icons/twotone/table_chart.svg", "Insert Table");
    iconRegistry.registerIcon("insert.caption", "resources/icons/twotone/subtitles.svg", "Insert Caption");
    iconRegistry.registerIcon("insert.crossReference", "resources/icons/twotone/shortcut.svg", "Insert Cross-Reference");
    iconRegistry.registerIcon("insert.figureList", "resources/icons/twotone/photo_library.svg", "Insert List of Figures");
    iconRegistry.registerIcon("insert.link", "resources/icons/twotone/link.svg", "Insert Link");
    iconRegistry.registerIcon("insert.footnote", "resources/icons/twotone/short_text.svg", "Insert Footnote");
    iconRegistry.registerIcon("insert.endnote", "resources/icons/twotone/notes.svg", "Insert Endnote");
    iconRegistry.registerIcon("insert.footnoteSettings", "resources/icons/twotone/format_list_numbered.svg", "Footnote Layout");
    iconRegistry.registerIcon("insert.annotation", "resources/icons/twotone/edit_note.svg", "Add Annotation");
    iconRegistry.registerIcon("insert.comment", "resources/icons/twotone/add_comment.svg", "Add Comment");
    iconRegistry.registerIcon("insert.todo", "resources/icons/twotone/check_circle.svg", "Add To Do");
    iconRegistry.registerIcon("insert.note", "resources/icons/twotone/sticky_note_2.svg", "Add Note");
    iconRegistry.registerIcon("insert.specialChar", "resources/icons/twotone/emoji_symbols.svg", "Insert Special Character");
    iconRegistry.registerIcon("insert.quickCharacter", "resources/icons/twotone/bolt.svg", "Quick Character");
    iconRegistry.registerIcon("insert.quickInsert", "resources/icons/twotone/text_snippet.svg", "Quick Insert");
    iconRegistry.registerIcon("insert.clipping", "resources/icons/twotone/outbox.svg",
                              "Clipping from the Workshop");
    iconRegistry.registerIcon("clipping.restore", "resources/icons/twotone/input.svg",
                              "Restore to Its Place");
    iconRegistry.registerIcon("clipping.showOrigin", "resources/icons/twotone/place.svg",
                              "Go to Its Place");
    iconRegistry.registerIcon("insert.dateTime", "resources/icons/twotone/schedule.svg", "Insert Date/Time");
    iconRegistry.registerIcon("insert.field", "resources/icons/twotone/data_object.svg", "Insert Field");
    iconRegistry.registerIcon("insert.date", "resources/icons/twotone/event.svg", "Today's Date as Text");
    iconRegistry.registerIcon("insert.time", "resources/icons/twotone/schedule.svg", "Current Time as Text");
    iconRegistry.registerIcon("insert.horizontalLine", "resources/icons/twotone/horizontal_rule.svg", "Insert Horizontal Line");
    iconRegistry.registerIcon("insert.sceneBreak", "resources/icons/twotone/more_horiz.svg", "Insert Scene Break");
    iconRegistry.registerIcon("insert.pageBreak", "resources/icons/twotone/horizontal_split.svg", "Insert Page Break");
    // Material has no icons of the hyphen and the dashes: theirs are the program's own, of
    // their lengths, the non-breaking hyphen with a tie under it
    iconRegistry.registerIcon("insert.noBreakSpace", "resources/icons/twotone/space_bar.svg", "Insert Non-breaking Space");
    iconRegistry.registerIcon("insert.nonBreakingHyphen", "resources/icons/twotone/non_breaking_hyphen.svg", "Insert Non-breaking Hyphen");
    iconRegistry.registerIcon("insert.optionalHyphen", "resources/icons/twotone/wrap_text.svg", "Insert Optional Hyphen");
    iconRegistry.registerIcon("insert.enDash", "resources/icons/twotone/en_dash.svg", "Insert En Dash");
    iconRegistry.registerIcon("insert.emDash", "resources/icons/twotone/em_dash.svg", "Insert Em Dash");

    // -------------------------------------------------------------------------
    // FORMAT MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("format.font", "resources/icons/twotone/text_format.svg", "Font");
    iconRegistry.registerIcon("format.style.heading1", "resources/icons/twotone/looks_one.svg", "Heading 1");
    iconRegistry.registerIcon("format.style.heading2", "resources/icons/twotone/looks_two.svg", "Heading 2");
    iconRegistry.registerIcon("format.style.heading3", "resources/icons/twotone/looks_3.svg", "Heading 3");
    iconRegistry.registerIcon("format.style.body", "resources/icons/twotone/subject.svg", "Normal");
    iconRegistry.registerIcon("format.style.quote", "resources/icons/twotone/format_quote.svg", "Block Quote");
    iconRegistry.registerIcon("format.style.dialogue", "resources/icons/twotone/forum.svg", "Dialogue");
    iconRegistry.registerIcon("format.style.code", "resources/icons/twotone/code.svg", "Code Block");
    iconRegistry.registerIcon("format.style.new", "resources/icons/twotone/add_box.svg", "New Style");
    iconRegistry.registerIcon("format.style.modify", "resources/icons/twotone/edit.svg", "Modify Style");
    iconRegistry.registerIcon("format.style.delete", "resources/icons/twotone/delete.svg", "Delete Style");
    iconRegistry.registerIcon("format.style.manage", "resources/icons/twotone/style.svg", "Manage Styles");
    iconRegistry.registerIcon("format.bold", "resources/icons/twotone/format_bold.svg", "Bold");
    iconRegistry.registerIcon("format.italic", "resources/icons/twotone/format_italic.svg", "Italic");
    iconRegistry.registerIcon("format.underline", "resources/icons/twotone/format_underlined.svg", "Underline");
    iconRegistry.registerIcon("format.strikethrough", "resources/icons/twotone/strikethrough_s.svg", "Strikethrough");
    iconRegistry.registerIcon("format.superscript", "resources/icons/twotone/superscript.svg", "Superscript");
    iconRegistry.registerIcon("format.subscript", "resources/icons/twotone/subscript.svg", "Subscript");
    iconRegistry.registerIcon("format.smallCaps", "resources/icons/twotone/text_fields.svg", "Small Caps");
    iconRegistry.registerIcon("format.allCaps", "resources/icons/twotone/abc.svg", "All Caps");
    iconRegistry.registerIcon("format.case.sentence", "resources/icons/twotone/short_text.svg", "Sentence case");
    iconRegistry.registerIcon("format.case.lower", "resources/icons/twotone/text_decrease.svg", "lowercase");
    iconRegistry.registerIcon("format.case.upper", "resources/icons/twotone/text_increase.svg", "UPPERCASE");
    iconRegistry.registerIcon("format.case.capitalize", "resources/icons/twotone/title.svg", "Capitalize Each Word");
    iconRegistry.registerIcon("format.case.toggle", "resources/icons/twotone/swap_vert.svg", "tOGGLE cASE");
    iconRegistry.registerIcon("format.alignLeft", "resources/icons/twotone/format_align_left.svg", "Align Left");
    iconRegistry.registerIcon("format.alignCenter", "resources/icons/twotone/format_align_center.svg", "Align Center");
    iconRegistry.registerIcon("format.alignRight", "resources/icons/twotone/format_align_right.svg", "Align Right");
    iconRegistry.registerIcon("format.justify", "resources/icons/twotone/format_align_justify.svg", "Justify");
    iconRegistry.registerIcon("format.tabGuide.toggle", "resources/icons/twotone/align_horizontal_center.svg", "Set or Remove Tab Guide");
    iconRegistry.registerIcon("format.tabGuide.moveLeft", "resources/icons/twotone/arrow_back.svg", "Move Tab Guide Left");
    iconRegistry.registerIcon("format.tabGuide.moveRight", "resources/icons/twotone/arrow_forward.svg", "Move Tab Guide Right");
    iconRegistry.registerIcon("format.tabGuide.removeAll", "resources/icons/twotone/close.svg", "Remove All Tab Guides");
    iconRegistry.registerIcon("format.increaseIndent", "resources/icons/twotone/format_indent_increase.svg", "Increase Indent");
    iconRegistry.registerIcon("format.decreaseIndent", "resources/icons/twotone/format_indent_decrease.svg", "Decrease Indent");
    iconRegistry.registerIcon("format.bullets", "resources/icons/twotone/format_list_bulleted.svg", "Bullets");
    iconRegistry.registerIcon("format.numbering", "resources/icons/twotone/format_list_numbered.svg", "Numbering");
    iconRegistry.registerIcon("format.bulletsNumbering", "resources/icons/twotone/format_list_numbered.svg", "Bullets and Numbering");
    iconRegistry.registerIcon("format.page", "resources/icons/twotone/fit_page.svg", "Page Size and Margins");
    iconRegistry.registerIcon("format.listSets", "resources/icons/twotone/view_list.svg", "Pick List Set");
    iconRegistry.registerIcon("format.fontColor", "resources/icons/twotone/format_color_text.svg", "Font Color");
    iconRegistry.registerIcon("format.highlightColor", "resources/icons/twotone/border_color.svg", "Highlight Color");
    iconRegistry.registerIcon("format.copyFormatting", "resources/icons/twotone/format_paint.svg", "Copy Formatting");
    iconRegistry.registerIcon("format.pasteFormatting", "resources/icons/twotone/brush.svg", "Paste Formatting");
    // The items of the color submenus (gui/widgets/color_menu.h)
    iconRegistry.registerIcon("format.noColor", "resources/icons/twotone/format_color_reset.svg", "No Color");
    iconRegistry.registerIcon("format.moreColors", "resources/icons/twotone/palette.svg", "More Colors");
    iconRegistry.registerIcon("format.clearFormatting", "resources/icons/twotone/format_clear.svg", "Clear Formatting");
    iconRegistry.registerIcon("format.paragraph", "resources/icons/twotone/notes.svg", "Paragraph");

    // -------------------------------------------------------------------------
    // TABLE MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("table.insert", "resources/icons/twotone/table_chart.svg", "Insert Table");
    iconRegistry.registerIcon("table.insertRowsAbove", "resources/icons/twotone/arrow_upward.svg", "Insert Rows Above");
    iconRegistry.registerIcon("table.insertRowsBelow", "resources/icons/twotone/arrow_downward.svg", "Insert Rows Below");
    iconRegistry.registerIcon("table.insertColumnsLeft", "resources/icons/twotone/arrow_back.svg", "Insert Columns to the Left");
    iconRegistry.registerIcon("table.insertColumnsRight", "resources/icons/twotone/arrow_forward.svg", "Insert Columns to the Right");
    iconRegistry.registerIcon("table.deleteRows", "resources/icons/twotone/delete.svg", "Delete Rows");
    iconRegistry.registerIcon("table.deleteColumns", "resources/icons/twotone/delete.svg", "Delete Columns");
    iconRegistry.registerIcon("table.deleteTable", "resources/icons/twotone/delete.svg", "Delete Table");
    iconRegistry.registerIcon("table.selectCell", "resources/icons/twotone/highlight_alt.svg", "Select Cell");
    iconRegistry.registerIcon("table.selectRow", "resources/icons/twotone/view_list.svg", "Select Row");
    iconRegistry.registerIcon("table.selectColumn", "resources/icons/twotone/view_module.svg", "Select Column");
    iconRegistry.registerIcon("table.selectTable", "resources/icons/twotone/select_all.svg", "Select Table");
    iconRegistry.registerIcon("table.mergeCells", "resources/icons/twotone/zoom_out_map.svg", "Merge Cells");
    iconRegistry.registerIcon("table.splitCells", "resources/icons/twotone/horizontal_split.svg", "Split Cells");
    iconRegistry.registerIcon("table.distributeRows", "resources/icons/twotone/swap_vert.svg", "Distribute Rows Evenly");
    iconRegistry.registerIcon("table.distributeColumns", "resources/icons/twotone/swap_horiz.svg", "Distribute Columns Evenly");
    iconRegistry.registerIcon("table.headerRows", "resources/icons/twotone/view_headline.svg", "Repeat Header Rows");
    iconRegistry.registerIcon("table.sort", "resources/icons/twotone/sort.svg", "Sort");
    iconRegistry.registerIcon("table.textToTable", "resources/icons/twotone/grid_on.svg", "Text to Table");
    iconRegistry.registerIcon("table.tableToText", "resources/icons/twotone/subject.svg", "Table to Text");
    iconRegistry.registerIcon("table.caption", "resources/icons/twotone/subtitles.svg", "Insert Caption");
    iconRegistry.registerIcon("table.properties", "resources/icons/twotone/tune.svg", "Table Properties");

    // -------------------------------------------------------------------------
    // IMAGE MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("image.properties", "resources/icons/twotone/image.svg", "Image Properties");
    iconRegistry.registerIcon("image.addCaption", "resources/icons/twotone/subtitles.svg", "Insert Caption");
    iconRegistry.registerIcon("image.altText", "resources/icons/twotone/notes.svg", "Alternative Text");
    iconRegistry.registerIcon("image.wrapInline", "resources/icons/twotone/view_agenda.svg", "In the Text");
    iconRegistry.registerIcon("image.wrapSquareLeft", "resources/icons/twotone/format_align_right.svg", "Image on the Left");
    iconRegistry.registerIcon("image.wrapSquareRight", "resources/icons/twotone/format_align_left.svg", "Image on the Right");
    iconRegistry.registerIcon("image.wrapTopBottom", "resources/icons/twotone/horizontal_split.svg", "Text Above and Below");
    iconRegistry.registerIcon("image.rotateRight", "resources/icons/twotone/rotate_right.svg", "Rotate Right 90°");
    iconRegistry.registerIcon("image.rotateLeft", "resources/icons/twotone/rotate_left.svg", "Rotate Left 90°");
    iconRegistry.registerIcon("image.flipHorizontal", "resources/icons/twotone/swap_horiz.svg", "Flip Horizontally");
    iconRegistry.registerIcon("image.flipVertical", "resources/icons/twotone/swap_vert.svg", "Flip Vertically");
    iconRegistry.registerIcon("image.rotateOptions", "resources/icons/twotone/tune.svg", "More Rotation Options");
    iconRegistry.registerIcon("image.filterNone", "resources/icons/twotone/image.svg", "Original");
    iconRegistry.registerIcon("image.filterGrayscale", "resources/icons/twotone/contrast.svg", "Grayscale");
    iconRegistry.registerIcon("image.filterSepia", "resources/icons/twotone/brush.svg", "Sepia");
    iconRegistry.registerIcon("image.filterBlackWhite", "resources/icons/twotone/contrast_square.svg", "Black and White");
    iconRegistry.registerIcon("image.filterWash", "resources/icons/twotone/format_color_reset.svg", "Washout");
    iconRegistry.registerIcon("image.colorOptions", "resources/icons/twotone/tune.svg", "Colors and Brightness");
    iconRegistry.registerIcon("image.filterAll", "resources/icons/twotone/photo_filter.svg", "Same Filter for All Images");
    iconRegistry.registerIcon("image.crop", "resources/icons/twotone/crop.svg", "Crop");
    iconRegistry.registerIcon("image.originalSize", "resources/icons/twotone/fit_screen.svg", "Original Size");
    iconRegistry.registerIcon("image.change", "resources/icons/twotone/swap_horizontal_circle.svg", "Change Image");
    iconRegistry.registerIcon("image.saveAs", "resources/icons/twotone/save_as.svg", "Save as Image");

    // -------------------------------------------------------------------------
    // TOOLS MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("tools.stats.full", "resources/icons/twotone/analytics.svg", "Full Statistics");
    iconRegistry.registerIcon("tools.stats.wordCount", "resources/icons/twotone/label.svg", "Word Count");
    iconRegistry.registerIcon("tools.spellcheck", "resources/icons/twotone/spellcheck.svg", "Spellcheck");
    iconRegistry.registerIcon("tools.nextMisspelling", "resources/icons/twotone/fact_check.svg", "Next Misspelling");
    iconRegistry.registerIcon("tools.grammar", "resources/icons/twotone/grading.svg", "Grammar Check");
    iconRegistry.registerIcon("tools.autocorrect", "resources/icons/twotone/auto_fix_normal.svg", "Auto-correct");
    iconRegistry.registerIcon("tools.repetitions", "resources/icons/twotone/repeat.svg", "Word Repetitions");
    iconRegistry.registerIcon("tools.nextRepetition", "resources/icons/twotone/repeat.svg", "Next Repetition");
    iconRegistry.registerIcon("tools.backupNow", "resources/icons/twotone/backup.svg", "Backup Now");
    iconRegistry.registerIcon("tools.autoSaveSettings", "resources/icons/twotone/sync.svg", "Auto-Save Settings");
    iconRegistry.registerIcon("tools.plugins.manager", "resources/icons/twotone/extension.svg", "Plugin Manager");
    iconRegistry.registerIcon("tools.plugins.updates", "resources/icons/twotone/system_update.svg", "Plugin Updates");
    iconRegistry.registerIcon("tools.plugins.reload", "resources/icons/twotone/refresh.svg", "Reload Plugins");
    iconRegistry.registerIcon("tools.challenges", "resources/icons/twotone/emoji_events.svg", "Writing Challenges");
    iconRegistry.registerIcon("tools.addChallenge", "resources/icons/twotone/add_challenge.svg", "Add Challenge");
    iconRegistry.registerIcon("tools.writingGoals", "resources/icons/twotone/track_changes.svg", "Writing Goals");
    iconRegistry.registerIcon("tools.writingSchedule", "resources/icons/twotone/calendar_month.svg", "Writing Schedule");
    iconRegistry.registerIcon("tools.statsSettings", "resources/icons/twotone/tune.svg", "Statistics Settings");
    // The button on the graph of the statistics bar that puts now in the middle
    iconRegistry.registerIcon("stats.nowInMiddle", "resources/icons/twotone/align_horizontal_center.svg", "Now in the Middle");
    iconRegistry.registerIcon("tools.readability", "resources/icons/twotone/auto_stories.svg", "Readability Analysis");
    iconRegistry.registerIcon("tools.publishing.linkPoint", "resources/icons/twotone/link.svg",
                              "Link to a Point");
    iconRegistry.registerIcon("publishing.changeTemplate", "resources/icons/twotone/edit.svg",
                              "Change Template");
    iconRegistry.registerIcon("tools.toolbarManager", "resources/icons/twotone/build.svg", "Toolbar Manager");

    // -------------------------------------------------------------------------
    // ASSISTANT MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("assistant", "resources/icons/twotone/pets.svg", "AI Assistant");
    iconRegistry.registerIcon("assistant.ask", "resources/icons/twotone/psychology.svg", "Ask Assistant");
    iconRegistry.registerIcon("assistant.switch", "resources/icons/twotone/swap_horiz.svg", "Switch Assistant");
    iconRegistry.registerIcon("assistant.action.style", "resources/icons/twotone/brush.svg", "Style Suggestions");
    iconRegistry.registerIcon("assistant.action.plot", "resources/icons/twotone/auto_graph.svg", "Plot Analysis");
    iconRegistry.registerIcon("assistant.action.research", "resources/icons/twotone/science.svg", "Research Help");
    iconRegistry.registerIcon("assistant.action.speedDraft", "resources/icons/twotone/flash_on.svg", "Speed Draft");
    iconRegistry.registerIcon("assistant.action.grammar", "resources/icons/twotone/fact_check.svg", "Grammar Assistant");
    iconRegistry.registerIcon("assistant.settings", "resources/icons/twotone/settings.svg", "Assistant Settings");

    // -------------------------------------------------------------------------
    // VIEW MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("view.dashboard", "resources/icons/twotone/home.svg", "Dashboard");
    iconRegistry.registerIcon("view.plotBoard", "resources/icons/twotone/view_module.svg", "Plot Board");
    iconRegistry.registerIcon("book.publishing", "resources/icons/twotone/outbox.svg", "For Publishers");
    iconRegistry.registerIcon("view.outline", "resources/icons/twotone/table_chart.svg", "Outline");
    // The point of view, the place and the time of the action on the cards of the plot board
    iconRegistry.registerIcon("plotBoard.pov", "resources/icons/twotone/visibility.svg", "Point of View");
    iconRegistry.registerIcon("plotBoard.place", "resources/icons/twotone/place.svg", "Place");
    iconRegistry.registerIcon("plotBoard.time", "resources/icons/twotone/schedule.svg", "Time of the Action");
    // The commands of the bar over the plan of the book
    iconRegistry.registerIcon("plotBoard.planText", "resources/icons/twotone/add_box.svg", "Chapter in the Plan");
    iconRegistry.registerIcon("plotBoard.planScene", "resources/icons/twotone/view_agenda.svg", "Scene in the Plan");
    iconRegistry.registerIcon("plotBoard.createFile", "resources/icons/twotone/note_add.svg", "Create the Chapter File");
    iconRegistry.registerIcon("plotBoard.writeScene", "resources/icons/twotone/edit_note.svg", "Write the Scene");
    iconRegistry.registerIcon("plotBoard.state", "resources/icons/twotone/label.svg", "State");
    iconRegistry.registerIcon("plotBoard.chronology", "resources/icons/twotone/timeline.svg", "Chronology");
    iconRegistry.registerIcon("plotBoard.periods", "resources/icons/twotone/calendar_month.svg", "Periods of the Story");
    iconRegistry.registerIcon("plotBoard.outside", "resources/icons/twotone/event.svg", "Event outside the Text");
    iconRegistry.registerIcon("view.navigator", "resources/icons/twotone/import_contacts.svg", "Navigator");
    iconRegistry.registerIcon("view.search", "resources/icons/twotone/search.svg", "Search Panel");
    iconRegistry.registerIcon("view.properties", "resources/icons/twotone/tune.svg", "Properties");
    // The icon of Format > Text Style: the styles are the panel's
    iconRegistry.registerIcon("view.paragraph", "resources/icons/twotone/format_shapes.svg", "Paragraph and Styles");
    iconRegistry.registerIcon("view.assistant", "resources/icons/twotone/pets.svg", "Assistant");
    iconRegistry.registerIcon("view.log", "resources/icons/twotone/description.svg", "Log");
    iconRegistry.registerIcon("view.annotations", "resources/icons/twotone/comment.svg", "Annotations");
    iconRegistry.registerIcon("view.footnotes", "resources/icons/twotone/superscript.svg", "Footnotes");
    iconRegistry.registerIcon("view.figures", "resources/icons/twotone/photo_library.svg", "Images and Tables");
    iconRegistry.registerIcon("view.spelling", "resources/icons/twotone/spellcheck.svg",
                              "Spelling and Grammar");
    iconRegistry.registerIcon("view.repetitionsPanel", "resources/icons/twotone/repeat.svg", "Repetitions");
    iconRegistry.registerIcon("view.statistics", "resources/icons/twotone/bar_chart.svg", "Statistics");
    iconRegistry.registerIcon("view.notifications", "resources/icons/twotone/notifications.svg",
                              "Notifications");
    iconRegistry.registerIcon("view.perspectives.writer", "resources/icons/twotone/edit.svg", "Writer Perspective");
    iconRegistry.registerIcon("view.perspectives.editor", "resources/icons/twotone/rate_review.svg", "Editor Perspective");
    iconRegistry.registerIcon("view.perspectives.researcher", "resources/icons/twotone/science.svg", "Researcher Perspective");
    iconRegistry.registerIcon("view.perspectives.planner", "resources/icons/twotone/event_note.svg", "Planner Perspective");
    iconRegistry.registerIcon("view.perspectives.manage", "resources/icons/twotone/dashboard.svg", "Manage Perspectives");
    iconRegistry.registerIcon("view.perspectives.save", "resources/icons/twotone/save_as.svg", "Save Current Perspective");
    iconRegistry.registerIcon("view.toolbars.standard", "resources/icons/twotone/view_headline.svg", "Standard Toolbar");
    iconRegistry.registerIcon("view.toolbars.format", "resources/icons/twotone/text_format.svg", "Format Toolbar");
    iconRegistry.registerIcon("view.toolbars.book", "resources/icons/twotone/menu_book.svg", "Book Toolbar");
    iconRegistry.registerIcon("view.toolbars.quickAccess", "resources/icons/twotone/bolt.svg", "Quick Access");
    iconRegistry.registerIcon("view.toolbars.customize", "resources/icons/twotone/build.svg", "Customize Toolbars");
    iconRegistry.registerIcon("view.showStatusBar", "resources/icons/twotone/horizontal_split.svg", "Status Bar");
    iconRegistry.registerIcon("view.showStatsBar", "resources/icons/twotone/insert_chart.svg", "Stats Bar");
    iconRegistry.registerIcon("view.showFormattingMarks", "resources/icons/twotone/format_paragraph.svg", "Formatting Marks");
    iconRegistry.registerIcon("view.repetitionMarks", "resources/icons/twotone/repeat.svg", "Repetitions in Text");
    iconRegistry.registerIcon("view.zoomIn", "resources/icons/twotone/zoom_in.svg", "Zoom In");
    iconRegistry.registerIcon("view.zoomOut", "resources/icons/twotone/zoom_out.svg", "Zoom Out");
    iconRegistry.registerIcon("view.resetZoom", "resources/icons/twotone/fit_screen.svg", "Reset Zoom");
    iconRegistry.registerIcon("view.zoomPageWidth", "resources/icons/twotone/fit_page_width.svg", "Page Width");
    iconRegistry.registerIcon("view.zoomWholePage", "resources/icons/twotone/fit_page.svg", "Whole Page");
    iconRegistry.registerIcon("view.mode.continuous", "resources/icons/twotone/view_headline.svg", "Continuous");
    iconRegistry.registerIcon("view.mode.page", "resources/icons/twotone/text_snippet.svg", "Page Layout");
    iconRegistry.registerIcon("view.mode.distraction-free", "resources/icons/twotone/edit_note.svg", "Distraction-Free");
    iconRegistry.registerIcon("view.focus", "resources/icons/twotone/center_focus_strong.svg", "Focus");
    iconRegistry.registerIcon("view.typewriter", "resources/icons/twotone/keyboard_alt.svg", "Typewriter Scrolling");
    iconRegistry.registerIcon("view.darkPaper", "resources/icons/twotone/contrast_square.svg", "Dark Paper");
    // The preview of a picture: turned by a right angle, or as a negative
    iconRegistry.registerIcon("view.rotateLeft", "resources/icons/twotone/rotate_left.svg", "Rotate Left");
    iconRegistry.registerIcon("view.rotateRight", "resources/icons/twotone/rotate_right.svg", "Rotate Right");
    iconRegistry.registerIcon("view.negative", "resources/icons/twotone/contrast.svg", "Negative");
    iconRegistry.registerIcon("view.textFrameBorder", "resources/icons/twotone/text_frame.svg", "Text Frame Border");
    iconRegistry.registerIcon("view.marginNumbers.none", "resources/icons/twotone/margin_numbers_off.svg", "No Numbering");
    iconRegistry.registerIcon("view.marginNumbers.lines", "resources/icons/twotone/margin_line_numbers.svg", "Line Numbers");
    iconRegistry.registerIcon("view.marginNumbers.paragraphs", "resources/icons/twotone/margin_paragraph_numbers.svg", "Paragraph Numbers");
    iconRegistry.registerIcon("view.marginNumbers.settings", "resources/icons/twotone/tune.svg", "Numbering Settings");
    iconRegistry.registerIcon("view.annotationCards", "resources/icons/twotone/annotation_cards.svg", "Annotation Cards Under Paragraphs");
    iconRegistry.registerIcon("view.collapseAllAnnotations", "resources/icons/twotone/unfold_less.svg", "Collapse All Annotations");
    iconRegistry.registerIcon("view.expandAllAnnotations", "resources/icons/twotone/unfold_more.svg", "Expand All Annotations");
    iconRegistry.registerIcon("view.resetLayout", "resources/icons/twotone/dashboard.svg", "Reset Layout");
    iconRegistry.registerIcon("view.fullScreen", "resources/icons/twotone/fullscreen.svg", "Full Screen");

    // -------------------------------------------------------------------------
    // WINDOW MENU ICONS (DocumentWindows)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("window.new", "resources/icons/twotone/open_in_new.svg", "New Window");
    iconRegistry.registerIcon("window.moveTabToNewWindow", "resources/icons/twotone/move_to_end.svg", "Move Tab to New Window");
    iconRegistry.registerIcon("window.returnTab", "resources/icons/twotone/move_to_start.svg", "Return Tab to Book Window");
    iconRegistry.registerIcon("window.next", "resources/icons/twotone/navigate_next.svg", "Next Window");
    iconRegistry.registerIcon("window.previous", "resources/icons/twotone/navigate_before.svg", "Previous Window");
    iconRegistry.registerIcon("window.settings", "resources/icons/twotone/settings.svg", "Window Settings");

    // -------------------------------------------------------------------------
    // SUBMENU ICONS (MenuBuilder::submenuIconId)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("menu.import", "resources/icons/twotone/input.svg", "Import");
    iconRegistry.registerIcon("menu.export", "resources/icons/twotone/share.svg", "Export");
    iconRegistry.registerIcon("menu.recentBooks", "resources/icons/twotone/history.svg", "Recent Books");
    iconRegistry.registerIcon("menu.formattingCharacter", "resources/icons/twotone/format_paragraph.svg", "Formatting Character");
    iconRegistry.registerIcon("menu.textStyle", "resources/icons/twotone/format_shapes.svg", "Text Style");
    iconRegistry.registerIcon("menu.textEffects", "resources/icons/twotone/format_strikethrough.svg", "Text Effects");
    iconRegistry.registerIcon("menu.changeCase", "resources/icons/twotone/format_size.svg", "Change Case");
    iconRegistry.registerIcon("menu.alignText", "resources/icons/twotone/format_align_left.svg", "Align Text");
    iconRegistry.registerIcon("menu.tableInsert", "resources/icons/twotone/add_box.svg", "Insert");
    iconRegistry.registerIcon("menu.tableDelete", "resources/icons/twotone/delete.svg", "Delete");
    iconRegistry.registerIcon("menu.tableSelect", "resources/icons/twotone/select_all.svg", "Select");
    iconRegistry.registerIcon("menu.tableConvert", "resources/icons/twotone/swap_horiz.svg", "Convert");
    iconRegistry.registerIcon("menu.imageWrap", "resources/icons/twotone/wrap_text.svg", "Wrap Text");
    iconRegistry.registerIcon("menu.imageRotate", "resources/icons/twotone/rotate_right.svg", "Rotate");
    iconRegistry.registerIcon("menu.imageFilter", "resources/icons/twotone/palette.svg", "Filter");
    iconRegistry.registerIcon("menu.statistics", "resources/icons/twotone/bar_chart.svg", "Statistics");
    iconRegistry.registerIcon("menu.plugins", "resources/icons/twotone/extension.svg", "Plugins");
    iconRegistry.registerIcon("menu.assistantActions", "resources/icons/twotone/lightbulb.svg", "Assistant Actions");
    iconRegistry.registerIcon("menu.viewMode", "resources/icons/twotone/visibility.svg", "View Mode");
    iconRegistry.registerIcon("menu.zoom", "resources/icons/twotone/zoom_in.svg", "Zoom");
    iconRegistry.registerIcon("menu.marginNumbers", "resources/icons/twotone/margin_line_numbers.svg", "Margin Numbering");
    iconRegistry.registerIcon("menu.panels", "resources/icons/twotone/view_sidebar.svg", "Panels");
    iconRegistry.registerIcon("menu.perspectives", "resources/icons/twotone/view_quilt.svg", "Perspectives");
    iconRegistry.registerIcon("menu.toolbars", "resources/icons/twotone/build.svg", "Toolbars");
    iconRegistry.registerIcon("menu.toDos", "resources/icons/twotone/check_circle.svg", "To Dos");

    // -------------------------------------------------------------------------
    // LOG PANEL TOOLBAR ICONS (OpenSpec #00024)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("log.options", "resources/icons/twotone/settings.svg", "Log Options");
    iconRegistry.registerIcon("log.openFolder", "resources/icons/twotone/folder_open.svg", "Open Log Folder");
    iconRegistry.registerIcon("log.copy", "resources/icons/twotone/content_copy.svg", "Copy Log");
    iconRegistry.registerIcon("log.clear", "resources/icons/twotone/delete.svg", "Clear Log");

    // -------------------------------------------------------------------------
    // HELP MENU ICONS
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("help.help", "resources/icons/twotone/help.svg", "Help");
    iconRegistry.registerIcon("help.manual", "resources/icons/twotone/help.svg", "Kalahari Help");  // OpenSpec #00037: help toolbar icon
    iconRegistry.registerIcon("help.about", "resources/icons/twotone/info.svg", "About");
    iconRegistry.registerIcon("help.tutorial", "resources/icons/twotone/school.svg", "Tutorial");
    iconRegistry.registerIcon("help.shortcuts", "resources/icons/twotone/keyboard.svg", "Keyboard Shortcuts");
    iconRegistry.registerIcon("help.tipsTricks", "resources/icons/twotone/tips_and_updates.svg", "Tips & Tricks");
    iconRegistry.registerIcon("help.whatsNew", "resources/icons/twotone/new_releases.svg", "What's New");
    iconRegistry.registerIcon("help.reportBug", "resources/icons/twotone/bug_report.svg", "Report Bug");
    iconRegistry.registerIcon("help.suggestFeature", "resources/icons/twotone/feedback.svg", "Suggest Feature");
    iconRegistry.registerIcon("help.communityForum", "resources/icons/twotone/forum.svg", "Community Forum");
    iconRegistry.registerIcon("help.checkUpdates", "resources/icons/twotone/update.svg", "Check for Updates");

    // -------------------------------------------------------------------------
    // COMMON/UTILITY ICONS (for UI elements, dialogs, etc.)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("common.palette", "resources/icons/twotone/palette.svg", "Color");
    iconRegistry.registerIcon("common.check", "resources/icons/twotone/check.svg", "Check");
    iconRegistry.registerIcon("common.checkCircle", "resources/icons/twotone/check_circle.svg", "Check Circle");
    iconRegistry.registerIcon("common.cancel", "resources/icons/twotone/cancel.svg", "Cancel");
    iconRegistry.registerIcon("common.error", "resources/icons/twotone/error.svg", "Error");
    iconRegistry.registerIcon("common.warning", "resources/icons/twotone/warning.svg", "Warning");
    iconRegistry.registerIcon("common.notifications", "resources/icons/twotone/notifications.svg", "Notifications");
    iconRegistry.registerIcon("common.home", "resources/icons/twotone/home.svg", "Home");
    iconRegistry.registerIcon("common.menu", "resources/icons/twotone/menu.svg", "Menu");
    iconRegistry.registerIcon("common.moreVert", "resources/icons/twotone/more_vert.svg", "More Options");
    iconRegistry.registerIcon("common.moreHoriz", "resources/icons/twotone/more_horiz.svg", "More Options Horizontal");
    iconRegistry.registerIcon("common.expandMore", "resources/icons/twotone/expand_more.svg", "Expand More");
    iconRegistry.registerIcon("common.expandLess", "resources/icons/twotone/expand_less.svg", "Expand Less");
    iconRegistry.registerIcon("common.chevronRight", "resources/icons/twotone/chevron_right.svg", "Chevron Right");
    iconRegistry.registerIcon("common.chevronLeft", "resources/icons/twotone/chevron_left.svg", "Chevron Left");
    iconRegistry.registerIcon("common.arrowBack", "resources/icons/twotone/arrow_back.svg", "Arrow Back");
    iconRegistry.registerIcon("common.arrowForward", "resources/icons/twotone/arrow_forward.svg", "Arrow Forward");
    iconRegistry.registerIcon("common.arrowUpward", "resources/icons/twotone/arrow_upward.svg", "Arrow Up");
    iconRegistry.registerIcon("common.arrowDownward", "resources/icons/twotone/arrow_downward.svg", "Arrow Down");
    iconRegistry.registerIcon("common.delete", "resources/icons/twotone/delete.svg", "Delete");
    // The views of a window: Insert > Special Character...
    iconRegistry.registerIcon("common.gridView", "resources/icons/twotone/grid_view.svg", "Grid");
    iconRegistry.registerIcon("common.listView", "resources/icons/twotone/view_list.svg", "List");
    // A favorite (the characters of Insert > Special Character...)
    iconRegistry.registerIcon("common.favorite", "resources/icons/twotone/star.svg", "Favorite");
    // Small "+" and "-" buttons of a list: add a row, take it out
    iconRegistry.registerIcon("common.add", "resources/icons/twotone/add.svg", "Add");
    iconRegistry.registerIcon("common.remove", "resources/icons/twotone/remove.svg", "Remove");
    iconRegistry.registerIcon("common.link", "resources/icons/twotone/link.svg", "Link");
    iconRegistry.registerIcon("common.image", "resources/icons/twotone/image.svg", "Picture");
    // Where a material comes from: a web page, a picture on the web, neither a file nor an
    // address (a paper book, a talk, a quotation)
    iconRegistry.registerIcon("material.page", "resources/icons/twotone/public.svg", "Web Page");
    iconRegistry.registerIcon("material.webPicture", "resources/icons/twotone/web_picture.svg",
                              "Picture on the Web");
    iconRegistry.registerIcon("material.noFile", "resources/icons/twotone/quote_card.svg",
                              "Material Without a File");
    // Kinds of materials: a book or an article, a sound or a film
    iconRegistry.registerIcon("material.publication", "resources/icons/twotone/menu_book.svg",
                              "Publication");
    iconRegistry.registerIcon("material.recording", "resources/icons/twotone/play_circle.svg",
                              "Recording");
    // The materials of the cover: the kind, and what each material is
    iconRegistry.registerIcon("material.cover", "resources/icons/twotone/book_cover.svg",
                              "Cover");
    // The texts for publishers: the kind, a sentence about the book, a synopsis, the set
    iconRegistry.registerIcon("material.publishing", "resources/icons/twotone/outbox.svg",
                              "Texts for Publishers");
    iconRegistry.registerIcon("material.publishingPitch", "resources/icons/twotone/subtitles.svg",
                              "Sentence About the Book");
    iconRegistry.registerIcon("material.publishingSynopsis",
                              "resources/icons/twotone/article.svg", "Synopsis");
    iconRegistry.registerIcon("material.publishingSet", "resources/icons/twotone/view_agenda.svg",
                              "Set for Publishers");
    iconRegistry.registerIcon("material.coverBlurb", "resources/icons/twotone/subject.svg",
                              "Cover Description");
    iconRegistry.registerIcon("material.coverTagline", "resources/icons/twotone/short_text.svg",
                              "Tagline");
    iconRegistry.registerIcon("material.coverOpinion", "resources/icons/twotone/rate_review.svg",
                              "Opinion or Recommendation");
    iconRegistry.registerIcon("material.coverDesign", "resources/icons/twotone/brush.svg",
                              "Cover Design or Sketch");
    iconRegistry.registerIcon("material.coverNote", "resources/icons/twotone/edit_note.svg",
                              "Cover Note");
    iconRegistry.registerIcon("material.coverBio", "resources/icons/twotone/person.svg",
                              "Author Bio");
    iconRegistry.registerIcon("material.coverAuthorPhoto",
                              "resources/icons/twotone/photo_library.svg", "Author Photo");
    // The sheets of the plan of the cover: the cover and the jacket, the endpapers
    iconRegistry.registerIcon("cover.sheet", "resources/icons/twotone/book_cover.svg",
                              "Sheet of the Cover Plan");
    iconRegistry.registerIcon("cover.endpapers", "resources/icons/twotone/menu_book.svg",
                              "Endpapers");
    // Chosen for the cover, rejected
    iconRegistry.registerIcon("cover.choose", "resources/icons/twotone/star.svg",
                              "Choose for the Cover");
    iconRegistry.registerIcon("cover.reject", "resources/icons/twotone/cancel.svg", "Reject");
    // A file opened in the program the system gives it
    iconRegistry.registerIcon("common.openExternal", "resources/icons/twotone/open_in_new.svg",
                              "Open in System Program");
    // Aliases for dialog buttons (navigation.up, navigation.down, action.delete)
    iconRegistry.registerIcon("navigation.up", "resources/icons/twotone/arrow_upward.svg", "Move Up");
    iconRegistry.registerIcon("navigation.down", "resources/icons/twotone/arrow_downward.svg", "Move Down");
    iconRegistry.registerIcon("navigation.top", "resources/icons/twotone/move_to_start.svg", "Move to Start");
    iconRegistry.registerIcon("navigation.bottom", "resources/icons/twotone/move_to_end.svg", "Move to End");
    iconRegistry.registerIcon("action.delete", "resources/icons/twotone/delete.svg", "Delete");
    iconRegistry.registerIcon("common.firstPage", "resources/icons/twotone/first_page.svg", "First Page");
    iconRegistry.registerIcon("common.lastPage", "resources/icons/twotone/last_page.svg", "Last Page");
    // The preview of a PDF file: its bar, its side panel and the commands of a selection
    iconRegistry.registerIcon("material.pdf", "resources/icons/twotone/picture_as_pdf.svg", "PDF File");
    iconRegistry.registerIcon("pdf.sidePanel", "resources/icons/twotone/view_sidebar.svg", "Side Panel");
    iconRegistry.registerIcon("pdf.layoutContinuous", "resources/icons/twotone/view_agenda.svg", "Pages One under Another");
    iconRegistry.registerIcon("pdf.layoutSingle", "resources/icons/twotone/description.svg", "One Page at a Time");
    iconRegistry.registerIcon("pdf.layoutTwo", "resources/icons/twotone/import_contacts.svg", "Two Pages Side by Side");
    iconRegistry.registerIcon("pdf.bookmarks", "resources/icons/twotone/bookmark.svg", "Bookmarks");
    iconRegistry.registerIcon("pdf.contents", "resources/icons/twotone/toc.svg", "Contents");
    iconRegistry.registerIcon("pdf.thumbnails", "resources/icons/twotone/grid_view.svg", "Thumbnails");
    iconRegistry.registerIcon("pdf.results", "resources/icons/twotone/search.svg", "Search Results");
    iconRegistry.registerIcon("pdf.quote", "resources/icons/twotone/format_quote.svg", "Create Quote");
    iconRegistry.registerIcon("pdf.card", "resources/icons/twotone/edit.svg", "Material Card");
    iconRegistry.registerIcon("pdf.highlight", "resources/icons/twotone/border_color.svg", "Highlight");
    iconRegistry.registerIcon("common.sort", "resources/icons/twotone/sort.svg", "Sort");
    iconRegistry.registerIcon("common.filterList", "resources/icons/twotone/filter_list.svg", "Filter");
    iconRegistry.registerIcon("common.lock", "resources/icons/twotone/lock.svg", "Lock");
    iconRegistry.registerIcon("common.lockOpen", "resources/icons/twotone/lock_open.svg", "Unlock");
    iconRegistry.registerIcon("common.print", "resources/icons/twotone/print.svg", "Print");
    iconRegistry.registerIcon("common.share", "resources/icons/twotone/share.svg", "Share");
    iconRegistry.registerIcon("common.attachFile", "resources/icons/twotone/attach_file.svg", "Attach File");
    iconRegistry.registerIcon("common.file", "resources/icons/twotone/description.svg", "File");
    iconRegistry.registerIcon("common.filePresent", "resources/icons/twotone/file_present.svg", "File Present");
    iconRegistry.registerIcon("common.folder", "resources/icons/twotone/folder.svg", "Folder");
    iconRegistry.registerIcon("common.createNewFolder", "resources/icons/twotone/create_new_folder.svg", "Create Folder");
    iconRegistry.registerIcon("common.driveFileMove", "resources/icons/twotone/drive_file_move.svg", "Move File");
    iconRegistry.registerIcon("common.fileCopy", "resources/icons/twotone/file_copy.svg", "Copy File");
    iconRegistry.registerIcon("common.preview", "resources/icons/twotone/visibility.svg",
                              "Preview");
    iconRegistry.registerIcon("common.download", "resources/icons/twotone/download.svg",
                              "Download");
    // Dock title bar button icons (OpenSpec #00032)
    iconRegistry.registerIcon("dock.float", "resources/icons/twotone/fullscreen_exit.svg", "Float");
    iconRegistry.registerIcon("dock.close", "resources/icons/twotone/close.svg", "Close");
    // The settings of a panel
    iconRegistry.registerIcon("dock.settings", "resources/icons/twotone/settings.svg",
                              "Panel Settings");
    // The button that puts the tabs in the middle of the window in more rows
    iconRegistry.registerIcon("tabs.rows", "resources/icons/twotone/view_agenda.svg",
                              "Tabs in More Rows");
    // The button that lists all the tabs in the middle of the window, and Window > Tab List
    iconRegistry.registerIcon("tabs.list", "resources/icons/twotone/expand_more.svg",
                              "All Tabs");
    iconRegistry.registerIcon("window.tabList", "resources/icons/twotone/expand_more.svg",
                              "Tab List");

    // -------------------------------------------------------------------------
    // NEW ITEM DIALOG ICONS (OpenSpec #00033)
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("template.novel", "resources/icons/twotone/auto_stories.svg", "Novel");
    iconRegistry.registerIcon("template.shortStories", "resources/icons/twotone/book.svg", "Short Stories");
    iconRegistry.registerIcon("template.nonfiction", "resources/icons/twotone/menu_book.svg", "Non-fiction");
    iconRegistry.registerIcon("template.screenplay", "resources/icons/twotone/theaters.svg", "Screenplay");
    iconRegistry.registerIcon("template.poetry", "resources/icons/twotone/edit_note.svg", "Poetry");
    iconRegistry.registerIcon("template.empty", "resources/icons/twotone/folder_open.svg", "User Project");
    iconRegistry.registerIcon("template.chapter", "resources/icons/twotone/article.svg", "Chapter");
    iconRegistry.registerIcon("template.mindmap", "resources/icons/twotone/account_tree.svg", "Mind Map");
    iconRegistry.registerIcon("template.timeline", "resources/icons/twotone/timeline.svg", "Timeline");
    iconRegistry.registerIcon("template.note", "resources/icons/twotone/sticky_note_2.svg", "Note");
    iconRegistry.registerIcon("template.clipping", "resources/icons/twotone/content_cut.svg",
                              "Clipping");
    iconRegistry.registerIcon("template.character", "resources/icons/twotone/person.svg", "Character");
    iconRegistry.registerIcon("template.location", "resources/icons/twotone/place.svg", "Location");
    // The window Card Fields: the fields of the cards of characters, locations and items
    iconRegistry.registerIcon("card.fields", "resources/icons/twotone/toc.svg", "Card Fields");

    // -------------------------------------------------------------------------
    // STRUCTURE ICONS (OpenSpec #00034)
    // Navigator panel section differentiation
    // -------------------------------------------------------------------------
    iconRegistry.registerIcon("structure.book", "resources/icons/twotone/book.svg", "Book");
    iconRegistry.registerIcon("structure.workshop", "resources/icons/twotone/build.svg", "Workshop");
    iconRegistry.registerIcon("structure.libraries", "resources/icons/twotone/import_contacts.svg",
                              "Libraries");
    iconRegistry.registerIcon("structure.materials", "resources/icons/twotone/attach_file.svg",
                              "Materials");
    iconRegistry.registerIcon("structure.frontmatter", "resources/icons/twotone/first_page.svg", "Front Matter");
    iconRegistry.registerIcon("structure.body", "resources/icons/twotone/menu_book.svg", "Body");
    iconRegistry.registerIcon("structure.backmatter", "resources/icons/twotone/last_page.svg", "Back Matter");
    iconRegistry.registerIcon("structure.part", "resources/icons/twotone/folder_open.svg", "Part");
    iconRegistry.registerIcon("structure.otherfiles", "resources/icons/twotone/folder_open.svg", "Other Files");
    iconRegistry.registerIcon("structure.unassigned", "resources/icons/twotone/folder.svg",
                              "Unassigned Files");
    iconRegistry.registerIcon("project.book", "resources/icons/twotone/auto_stories.svg", "Book Project");

    // The views of a list of materials on its tab
    iconRegistry.registerIcon("materials.table", "resources/icons/twotone/table_chart.svg", "Table");
    iconRegistry.registerIcon("materials.tiles", "resources/icons/twotone/view_module.svg", "Tiles");
    iconRegistry.registerIcon("materials.columns", "resources/icons/twotone/view_quilt.svg",
                              "Columns");
    // The list of the cover: its materials in groups by what they are, and the plan of the
    // cover; a kind of materials shown again in the Navigator
    iconRegistry.registerIcon("materials.groups", "resources/icons/twotone/view_agenda.svg",
                              "Group by Kind");
    iconRegistry.registerIcon("materials.coverPlan", "resources/icons/twotone/import_contacts.svg",
                              "Cover Plan");
    iconRegistry.registerIcon("materials.publishingSet", "resources/icons/twotone/outbox.svg",
                              "Set for the Publisher");
    iconRegistry.registerIcon("materials.showKind", "resources/icons/twotone/visibility.svg",
                              "Show the Kind");

    logger.debug("Registered {} icons with IconRegistry", 189);
}

} // namespace kalahari::gui
