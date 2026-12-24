# Kalahari test suite (Catch2)

# Qt Test: the keys of the tests of the whole program come as the system gives them, through
# the shortcuts of Qt (QTest::keyClick)
find_package(Qt6 REQUIRED COMPONENTS Test)

# Test source files
set(TEST_SOURCES
    test_main.cpp
    test_support/reset_singletons.cpp  # Sub-Project C WS4.1: singleton reset hook
    test_support/window_parts.cpp      # The book and the commands of the window of the tests
    test_support/built_in_book_types.cpp # The book types that come with the program, in its sources
    test_support/plugin_signing.cpp    # The tests' own publisher key (only signed plugins load)
    test_support/export_samples.cpp    # The sample book of the export tests
    test_support/dialog_checks.cpp     # The keys and the size of the windows of the tests
    test_support/program_sources.cpp   # The code of the program as the tests read it
    test_support/scrivener_project.cpp # A project of Scrivener the tests of its import read
    test_support/plugin_importer.cpp   # An importer of a plugin the tests register
    test_support/program/program.cpp     # The program as the writer starts it (tests of the whole program)
    test_support/program/own_process.cpp # Each test of the whole program in a process of its own
    test_support/program/program_tour.cpp    # The writer at work: the windows done, the findings
    test_support/program/writer_task.cpp     # The tasks of the writer, each from its source
    test_support/program/writers_folder.cpp  # The writer's folder of the files of a book
    test_support/program/word_document.cpp   # A Word document as Word reads it
    test_support/program/ebook_file.cpp      # An e-book as a reader of e-books reads it
    test_support/program/sample_book.cpp # The sample book of the tests of the whole program
    test_support/program/sealed_system.cpp   # Nothing of the program reaches outside the test
    test_support/program/look.cpp            # The theme and the language of the program
    test_support/program/program_translation.cpp # The translation of the program, its file
    test_support/program/untranslated_texts.cpp # The texts the translation misses
    test_support/program/book_window.cpp     # The book window with the sample book, its places
    test_support/program/qt_messages.cpp     # The warnings of Qt while a test runs
    test_support/program/window_watch.cpp    # The windows the program shows, looked at and closed
    test_support/program/test_data.cpp       # The lists the tests keep in tests/data/program
    test_support/program/findings.cpp        # What the checks found, against the known defects
    test_support/program/window_elements.cpp # The elements of a window as the writer sees them
    test_support/program/window_views.cpp    # The views of a window: its tabs and its pages
    test_support/program/window_openers.cpp  # The buttons and the menus that open more
    test_support/program/window_checks.cpp   # Texts and elements cut, a small screen
    test_support/program/contrast_check.cpp  # The contrast of the texts
    test_support/program/access_checks.cpp   # Access keys, names for screen readers
    test_support/program/language_checks.cpp # Texts in English in the program in Polish
    test_support/program/keyboard.cpp        # The keys the writer presses
    test_support/program/options.cpp         # The options of a window and their values
    test_support/program/settings_window.cpp # The Settings window and the settings kept
    test_support/program/window_picture.cpp  # A window part by part, to tell what changed
    core/test_settings_manager.cpp
    core/test_cmd_line_parser.cpp
    core/test_svg_converter.cpp
    core/test_extension_points.cpp
    core/test_event_bus.cpp
    core/test_plugin_loading.cpp
    core/test_plugin_engine.cpp         # Python plugins behind the extension points
    core/test_chapter_document.cpp
    core/test_clipping.cpp                      # Clippings: titles, places found again, the .klh file
    core/test_chapter_versions.cpp    # Versions of the texts of the chapter files
    core/test_text_diff.cpp           # Differences between two texts, word by word
    core/test_access_keys.cpp         # The access keys of menu texts, a key of its own for each item
    core/test_roman_numerals.cpp      # Numbers written in Roman numerals, and read back
    core/test_text_statistics.cpp
    core/test_writing_activity.cpp    # The record of writing in 5-minute slots, and its recorder
    core/test_writing_statistics.cpp  # Writing days, the graph of a day, days in a row, hours, temperature
    core/test_writing_goals.cpp       # Book goals, deadlines, the journal and project.db record
    core/test_writing_plan.cpp        # The schedule of a book: its texts, writing and revisions
    core/test_writing_awards.cpp      # Badges and challenges: what they count, the journal
    core/test_text_file.cpp         # Plain text files in their own encoding and line ends
    core/test_standalone_file.cpp   # Chapters and text files opened outside a book project
    core/test_file_trash.cpp        # Files to the Trash of the system
    core/test_project_database.cpp  # OpenSpec #00041: SQLite Project Database
    core/test_book_type_registry.cpp  # Book type packages and their registry
    core/test_kind_words.cpp          # Names of kinds in sentences, and the markers of translations
    core/test_affix_expander.cpp      # The forms a Hunspell dictionary gives its words
    core/test_name_declension.cpp     # The forms of names in the grammatical cases
    core/test_book_dictionary.cpp     # The dictionary of a book: names, rules of spelling, words
    core/test_card_names.cpp          # The names of the cards in the book's dictionary
    core/test_card_name_index.cpp     # Which card a name at a place of a text is
    core/test_material_kinds.cpp      # The kind that the file or the address of a material gives it
    core/test_cover_material.cpp      # The materials of the cover: their data in the book and their lengths
    core/test_publishing_texts.cpp    # The texts for publishers: their data, templates, lengths and the set
    core/test_spread.cpp              # A spread: its settings in the book file, a new one, its changes
    core/test_element_tree.cpp        # The elements of a list together with the elements inside them
    core/test_series.cpp              # A series: several books of one project with one Workshop
    core/test_volume_materials.cpp    # A series: the cover and the publishing texts of each volume
    core/test_series_join.cpp         # A series: a volume taken out, a book joined as a volume
    core/test_card_data.cpp           # The cards of the Workshop: their fields, data in the book and colors
    core/test_card_relations.cpp      # The relations between cards, and the fields that name a card by one
    core/test_card_field_set.cpp      # The fields of the cards as a book has them, and those new books start with
    core/test_sources.cpp             # The sources: descriptions in the book, bibliography styles, BibTeX
    core/test_source_catalogs.cpp     # The catalogs of an ISBN and a DOI and their answers
    core/test_link_roles.cpp          # The roles of links, and the paragraph a link names
    core/test_book_project.cpp        # Book project and its .klh file
    core/test_old_book_conversion.cpp # Books of the first .klh format, converted to this version
    core/test_package_cards.cpp       # Cards of the packages a book uses; a book read-only without them
    core/test_unicode_paths.cpp       # Paths with characters outside the code page of the system
    core/test_project_manager.cpp
    core/test_project_manager_plan.cpp # The texts in the plan of the book; elements put back
    core/test_logger.cpp
    core/test_trusted_keys.cpp      # Sub-Project C WS4.3: TrustedKeys unit tests
    core/test_art_provider_theme.cpp  # BUG-1: theme-change ordering in the icon stack
    core/test_theme_manager_apply.cpp  # Theme switch with color overrides in one pass
    core/test_plugin_manager.cpp
    core/test_plugin_archive.cpp      # Plugin archives unpacked only into their own folder
    core/test_python_interpreter.cpp
    core/test_python_interop.cpp
    # OpenSpec #00042: Custom Text Editor
    editor/test_editor_types.cpp
    editor/test_kml_load.cpp        # KML reading through BookEditor::fromKml
    editor/test_kml_serializer.cpp  # Phase 11.2.5: KmlSerializer tests
    ${CMAKE_SOURCE_DIR}/src/editor/annotation.cpp  # Comments, TODOs and notes
    editor/test_viewport_manager.cpp       # OpenSpec #00043: ViewportManager
    editor/test_book_editor.cpp             # Phase 3.1: BookEditor widget
    editor/test_clipboard_handler.cpp       # Phase 4.13-4.16: Clipboard
    editor/test_clipboard_paste.cpp         # Text of other programs pasted, and given to them
    editor/test_view_modes.cpp              # EditorAppearance and BookEditor view modes
    editor/test_statistics_collector.cpp    # Phase 6/Task 7.17: StatisticsCollector tests
    editor/test_word_repetitions.cpp        # The repetitions of words
    editor/test_quick_insert.cpp            # Quick insert: the items, the list at the cursor
    editor/test_spell_check_service.cpp     # Phase 6.4-6.9: SpellCheckService tests
    editor/test_grammar_check_service.cpp   # Grammar: texts checked on a LanguageTool server
    editor/test_grammar.cpp                 # Grammar as you type in the editor
    editor/test_spelling.cpp                # Spelling as you type in the editor
    editor/test_book_dictionary_checking.cpp  # Chapters checked with the book's dictionary too
    editor/test_search_forms.cpp            # The search of all forms of a name or a word
    editor/test_text_issues.cpp             # The misspelled words and grammar issues as one list
    editor/test_book_editor_integration.cpp # Task 7.18: Integration tests
    editor/test_buffer_commands.cpp        # Cursor position helpers
    editor/test_search_engine.cpp          # OpenSpec #00044 Task 9.4: SearchEngine tests
    editor/test_kml_document_model.cpp     # KML reader tests
    editor/test_tab_guides.cpp             # Tab guides: KML, layout, commands, drawing
    editor/test_annotations.cpp            # Comments, TODOs and notes: model, file, editing
    editor/test_annotation_cards.cpp       # Annotation cards under the paragraphs
    editor/test_style_resolver.cpp         # Sub-Project C WS4.4: StyleResolver unit tests
    editor/test_editor_stage0_kml_roundtrip.cpp  # Editor Stage 0: KML load/save through BookEditor
    editor/test_editor_stage0_layout.cpp         # Editor Stage 0: layout/viewport geometry
    editor/test_editor_stage1.cpp                # Editor Stage 1: regressions for the quick fixes
    editor/test_editor_stage2.cpp                # Editor Stage 2: typography, paste/undo, on-demand layout
    editor/test_editor_stage3.cpp                # Editor Stage 3: drag and drop, find and replace, cursor
    editor/test_editor_stage4.cpp                # Editor Stage 4: page mode, zoom, typewriter scrolling
    editor/test_margin_options.cpp               # Editor: mirror margins, numbers of the lines and paragraphs on the margin
    editor/test_editor_stage5.cpp                # Editor Stage 5: highlight layer
    editor/test_paragraph_marks.cpp              # The paperclips beside the paragraphs
    editor/test_text_keys.cpp                    # The keys of the text on each system
    editor/test_format_without_selection.cpp     # Formats given without a selection
    editor/test_clear_formatting.cpp             # Format > Clear Formatting
    editor/test_character_formatting.cpp         # Superscript, capitals, Format > Font, colors, Change Case, Copy Formatting
    editor/test_line_breaks.cpp                  # Line breaks in a paragraph (Shift+Enter)
    editor/test_paragraph_styles.cpp             # Paragraph styles and the objects of the text
    editor/test_text_lists.cpp                   # Lists: numbers, formats of the levels, KML
    editor/test_list_editing.cpp                 # Lists: editing, indents, numbering, auto-correct
    editor/test_text_links.cpp                   # Links: KML, editing, the clipboard, auto-correct
    editor/test_text_images.cpp                  # Images: KML, the store of files, layout, drawing, commands
    editor/test_image_wrap.cpp                   # Images the text flows around: KML, lines beside, pages
    editor/test_text_captions.cpp                # Captions: numbers, cross-references, list of figures
    editor/test_text_fields.cpp                  # Fields: values, formats, KML, layout, editing
    editor/test_text_places.cpp                  # Edit > Go To...: the places of a text
    editor/test_text_points.cpp                  # Fragments linked to the points of a template
    editor/test_text_footnotes.cpp               # Footnotes and endnotes: model, numbers, KML
    editor/test_text_figures.cpp                 # The images and tables of a text with their captions
    editor/test_note_checking.cpp                # Notes: search, replace, spelling, grammar
    editor/test_image_look.cpp                   # Images: their look (turn, crop, filters, frame)
    editor/test_tables.cpp                       # Tables: the model, KML, the layout, the keys
    editor/test_table_commands.cpp              # The Table menu in the text
    editor/test_paragraph_layout.cpp             # A paragraph's own formatting and lists in the layout
    editor/test_styles_view.cpp                  # How the editor shows styles, objects and formatting marks
    editor/test_auto_correct.cpp                 # Autocorrect: the changes of the text as it is typed
    editor/test_insert_characters.cpp            # Characters inserted by a command or a window
    editor/test_read_only_text.cpp               # A read-only text: read, copied, searched, not changed
    editor/test_version_comparison.cpp           # A version of a text compared with the text now
    editor/test_book_export.cpp                  # Export of a book to DOCX and Markdown
    editor/test_book_import.cpp                  # Import of DOCX, Markdown and plain text into a book
    editor/test_pdf_export.cpp                   # Export of a book to PDF: its pages and the file
    editor/test_book_print.cpp                   # The print of a book: the pages on the sheets
    editor/test_spread_look.cpp                  # A spread on its two pages, its caption, its place in the pages
    editor/test_epub_export.cpp                  # Export of a book to EPUB 3
    editor/test_rtf_reader.cpp                   # Import of RTF: Word, WordPad, TextEdit, Scrivener
    editor/test_scrivener_reader.cpp             # Import of a project of Scrivener
    benchmarks/test_editor_stage0_benchmark.cpp  # Editor Stage 0: hidden benchmark, tag [benchmark]
    benchmarks/test_document_generator.cpp       # 150k-word KML generator for the benchmark
    gui/test_command_registry.cpp
    gui/test_command_registry_execution.cpp
    gui/test_command_icons.cpp                   # Every command in a menu has an icon
    gui/test_command_shortcuts.cpp               # Editor Stage 3: one command per shortcut
    gui/test_shortcut_rules.cpp                  # Which keys a command can have, on each system
    gui/test_shortcut_customization.cpp          # The user's keys: registry, settings, files
    gui/test_shortcuts_page.cpp                  # Settings > Keyboard Shortcuts
    gui/test_widget_keys.cpp                     # Qt's widgets have the keys of Windows
    gui/test_edit_coordinator.cpp                # Clipboard and undo on the element with the keys
    gui/test_paragraph_style_menu.cpp            # Format > Text Style: the styles of the text in front
    gui/test_style_draft.cpp                     # A style as the window of a style changes it
    gui/test_style_coordinator.cpp               # New, changed, deleted styles of the book; undo
    gui/test_style_dialogs.cpp                   # New Style, Modify Style and Manage Styles
    gui/test_toolbar_keys.cpp                    # A toolbar gives the keys back after a command
    gui/test_settings_dialog.cpp                 # Editor Stage 4: settings pages are not squeezed
    gui/test_settings_search.cpp                 # The search of the Settings dialog
    gui/test_color_settings.cpp                  # The colors of the issues and the annotations in Settings
    gui/test_navigator_expansion.cpp             # Navigator expansion state on reopen
    gui/test_recent_books_menu.cpp               # File > Recent Books follows the list
    gui/test_program_instance.cpp                # A later start hands its request to the program that runs
    gui/test_installation.cpp                    # The log of an installed program, --self-test
    gui/test_recent_book_cards.cpp               # Dashboard: the data of the recent books
    gui/test_save_all.cpp                        # Save All: the book and the files outside it
    gui/test_document_windows.cpp                # The tabs of the texts in windows of their own
    gui/test_book_windows.cpp                    # The book windows of the program, each with its book
    gui/test_main_window_menus.cpp               # The menus of the book window on a chapter in front
    gui/test_main_window_panels.cpp              # What the panels of the book window ask of it
    gui/test_new_book.cpp                        # New Book: the kinds of a user project, without opening
    gui/test_new_file.cpp                        # New File: an element of the book, or a file outside one
    gui/test_book_tabs.cpp                       # The tabs of a book: one file in one tab, Close Book, words
    gui/test_read_only_book.cpp                  # A book open read-only: its bar, chapters, Navigator, properties
    gui/test_kind_names.cpp                      # Names of kinds in menu commands
    gui/test_quick_insert_items.cpp              # Quick insert: cards, fragments, the settings page
    gui/test_navigator_panel.cpp                 # Navigator tree of a book project
    gui/test_navigator_coordinator.cpp           # Navigator commands on the open project
    gui/test_menu_access_keys.cpp                # The access keys of the menus, in both languages
    gui/test_plugin_coordinator.cpp              # The commands and panels of the plugins in a window
    gui/test_panel_toggle.cpp                    # Panel toggles follow open panels
    gui/test_setting_toggle.cpp                  # Toggles follow on/off settings
    gui/test_document_commands.cpp               # Document commands greyed out without one
    gui/test_kalahari_style.cpp                  # Grey menu items under the keys highlighted
    gui/test_program_folders.cpp                 # Folders of the program and the Folders page
    gui/test_file_associations.cpp               # The program of the files of Kalahari
    gui/test_spelling_coordinator.cpp            # Spelling as you type: dictionary, command, settings page
    gui/test_spelling_panel.cpp                  # Spelling and Grammar panel: cards, counts, keys, the text in front, F7
    gui/test_name_dialog.cpp                     # Book dictionary: the forms table, the windows of a name and a rule
    gui/test_book_dictionary_page.cpp            # Book dictionary: its page on a tab, its commands and windows
    gui/test_repetitions_panel.cpp               # Repetitions panel: cards, words, keys, marks, Next Repetition, settings page
    gui/test_book_page_numbers.cpp               # The first pages of the texts in the book: numbers, sides, status bar, Go To
    gui/test_grammar_coordinator.cpp             # Grammar as you type: where it is checked, command, settings page
    gui/test_grammar_components.cpp              # Java and LanguageTool: versions, downloads, folders
    gui/test_language_tool_server.cpp            # LanguageTool server: started with Java or outside, restarts
    gui/test_grammar_setup.cpp                   # Preparation of grammar checking and its window
    gui/test_language_names.cpp                  # Names of languages in the program's language
    gui/test_dialogs.cpp                         # The program's own dialogs
    gui/test_archive_dialogs.cpp                 # Export and Import Project Archive windows
    gui/test_book_archives.cpp                   # The archive of the open book, the book of an archive
    gui/test_standalone_files.cpp                # The files outside the book: errors, Recent Books, Add to Book
    gui/test_export_book_dialog.cpp              # File > Export > DOCX and Markdown: the window and the book
    gui/test_book_import_texts.cpp               # The texts of an imported file added to the book, Undo import
    gui/test_import_book_dialog.cpp              # File > Import > DOCX, Markdown and plain text: the window
    gui/test_book_import_plan.cpp                # The plan of an import: the texts, their kinds and styles
    gui/test_print_book_dialog.cpp               # File > Print: the window, its sheets and the print
    gui/test_message_dialog.cpp                  # Own messages, questions and typed texts
    gui/test_notifications.cpp                   # Notifications in the bar, a window, the system, their panel
    gui/test_notice_bar.cpp                      # The bar under the text: its colors, its button, its gear
    gui/test_own_windows.cpp                     # Only own windows, on their common base
    program/test_windows_look.cpp                # Every window in each theme and language: read whole, small screen, keys
    program/test_settings_work.cpp               # Every option of Settings: kept, shown again, its effect, set back
    program/test_text_kept.cpp                   # The text kept: Undo and Redo of each command, saving, export and import
    program/test_writing_keys.cpp                # The writer writes with the keyboard alone, as the plan says
    program/test_book_safety.cpp                 # The writer's book is safe: other versions, closing, deleting, saving
    program/test_file_exchange.cpp               # The writer's book goes to other programs as the writer wrote it
    program/test_ebook_export.cpp                # The writer's book goes to an e-book as the window sets it
    program/test_author_tools.cpp                # The writer works on the book with its tools, from the keyboard
    gui/test_widget_wheel.cpp                    # The mouse wheel changes only the field with the focus
    gui/test_distraction_free_layout.cpp         # The window's layout for Distraction-Free writing
    gui/test_tab_focus.cpp                       # The keys go to the page in front of the tabs
    gui/test_key_modifiers.cpp                   # The modifiers of a key, the keypad aside
    gui/test_text_flags.cpp                      # The flags of a text drawn in a rectangle
    gui/test_color_group.cpp                     # The colours of an item drawn by a delegate
    gui/test_line_width_box.cpp                  # The list of the widths of a border's line
    gui/test_chapter_cursor.cpp                  # A chapter opens where its cursor was
    gui/test_editor_panel.cpp                    # Editor panel between the settings and its editor
    gui/test_status_bar_statistics.cpp           # Counts of the document in front in the status bar
    gui/test_writing_stats_bar.cpp               # The statistics bar and its model
    gui/test_writing_stats_panel.cpp             # The Statistics panel
    gui/test_writing_goals_tab.cpp               # The tab Writing Goals and Deadlines
    gui/test_writing_awards_tab.cpp              # The tab Challenges and Badges, messages, status bar, summary
    gui/test_writing_schedule_tab.cpp            # The tab Writing Schedule: the chart, its keys, the plan of a text
    gui/test_stats_pages.cpp                     # Settings > Statistics and Goals
    gui/test_reading_time.cpp                    # The reading time of a text as the program shows it
    gui/test_scaled_font.cpp                     # A font of another size, in its own unit
    gui/test_properties_panel.cpp                # Properties panel: the counts of the editor in front
    gui/test_material_card.cpp                   # The card of a material, its preview and Link
    gui/test_card_page.cpp                       # The cards of characters, locations and items
    gui/test_avatar.cpp                          # Portraits put together from parts
    gui/test_portrait_dialog.cpp                 # The window Portrait: a portrait of parts
    gui/test_card_portraits.cpp                  # The portraits of parts on the cards
    gui/test_relation_dialog.cpp                 # The window Relation and the relations of a card
    gui/test_card_fields_dialog.cpp              # The window Card Fields and Fields... of the full card
    gui/test_card_settings.cpp                   # Settings > Cards: the full card layout, the portraits, the fields of new books
    gui/test_card_declension.cpp                 # The names of the cards, declined, in the dictionary
    gui/test_card_chapters.cpp                   # The chapters and the materials of a card, what is dropped on it
    gui/test_material_list.cpp                   # The lists of the kinds of materials on their tabs
    gui/test_plot_board.cpp                      # The plot board and the outline of the book
    gui/test_book_plan_chronology.cpp            # The chronology of the Book Plan on its tab
    gui/test_book_plan_texts.cpp                 # The Book Plan: chapters in the plan, the bar
    gui/test_card_list.cpp                       # The lists of the cards: fields, F2, tiles, Navigator
    gui/test_cursor_card.cpp          # The card at the cursor in the Properties panel
    gui/test_paragraph_cards.cpp      # A paragraph linked with a card: the window, the signs, the commands
    gui/test_cover_list.cpp                      # The list, the plan, the card and the settings of the cover
    gui/test_cover_parts.cpp                     # The flaps, the jacket and the endpapers of the cover
    gui/test_endpaper_spreads.cpp                # The spreads of the endpapers: painting, keys, colors
    gui/test_publishing_set.cpp                  # The set for a publisher, the second view of the list
    gui/test_publishing_template_editor.cpp      # A template changed beside a text for publishers
    gui/test_series_window.cpp                   # A series in the window: Navigator, New Volume, Properties
    gui/test_series_cover.cpp                    # A series: the cover of each volume
    gui/test_series_join.cpp                     # A series: a volume taken out, a book joined
    gui/test_publishing_add.cpp                  # Add Element of a text for publishers
    gui/test_publishing_card.cpp                 # The card For Publishers
    gui/test_publishing_card_commands.cpp        # For Publishers: commands, menu, keys, preview
    gui/test_spread_card.cpp                     # The card of a spread and its Properties
    gui/test_publishing_text_box.cpp             # A text for publishers in the Properties panel
    gui/test_publishing_settings.cpp             # The names of the texts for publishers and their settings
    gui/test_material_source.cpp                 # Where a material comes from, its downloads
    gui/test_source_cards.cpp                    # The cards of the sources and quotes, the list Sources
    gui/test_source_lookup.cpp                   # The description of a source from a catalog on the web
    gui/test_versions.cpp                        # Versions of the texts: save, history, restore, insert
    gui/test_paragraph_panel.cpp                 # Paragraph and Styles panel, palette of styles
    gui/test_views_toolbar.cpp                   # Views toolbar: view modes and switches
    gui/test_tool_button_columns.cpp             # Panel buttons that wrap into columns
    gui/test_fitting_scroll_area.cpp             # Content that scrolls only on a small screen
    gui/test_editor_settings.cpp                 # Editors follow the editor settings
    gui/test_annotations_panel.cpp               # Annotations panel and its coordinator
    gui/test_dock_layout.cpp                     # The panels on the right: Annotations on top
    gui/test_panel_tabs.cpp                      # The tabs of the panels: icons, names, rows, side
    gui/test_central_tabs.cpp                    # The tabs in the middle of the window in rows
    gui/test_fitting_widgets.cpp                 # Widgets that fit a small screen
    gui/test_dashboard_panel.cpp                 # The Dashboard on a small screen
    gui/test_wrapping_labels.cpp                 # Labels that wrap on a narrow panel
    gui/test_panel_widths.cpp                    # Side panels fit a narrow dock, muted texts read
    gui/test_auto_correct_settings.cpp           # Settings > Editor > Auto-correct and the editors
    gui/test_special_characters.cpp              # Special characters: groups, names, search
    gui/test_special_character_dialog.cpp        # Insert > Special Character...: the window, keys, replacements
    gui/test_list_dialogs.cpp                    # Format > Bullets and Numbering..., Set Numbering Value...
    gui/test_hyperlink_dialog.cpp                # Insert > Link...
    gui/test_insert_table_dialog.cpp             # Insert > Table...
    gui/test_table_dialogs.cpp                   # The windows of the Table menu
    gui/test_image_properties_dialog.cpp         # Image > Image Properties...
    gui/test_caption_dialogs.cpp                 # Insert Caption, Caption Numbering, Insert Cross-Reference
    gui/test_caption_coordinator.cpp             # Captions of the book, one filter for all images
    gui/test_footnote_coordinator.cpp            # Notes: their frame, Insert > Footnote and Endnote
    gui/test_field_coordinator.cpp               # Insert > Date && Time..., Insert > Field... and their windows
    gui/test_own_fields.cpp                      # The own fields of the book: kept, inserted, in Properties
    gui/test_own_field_windows.cpp               # The own fields in their windows: tab Own, series, delete
    gui/test_footnotes_panel.cpp                 # View > Panels > Footnotes: the notes of a text and of the book
    gui/test_figures_panel.cpp                   # View > Panels > Images and Tables: the figures of a text and of the book
    gui/test_list_sets.cpp                       # The sets of list formats, Format > List Sets
    gui/test_edit_dialogs.cpp                    # Edit > Paste Special... and Edit > Go To...
    gui/test_book_search.cpp                     # Find in Book, Replace All in Book, the Search panel
    gui/test_chapter_break.cpp                   # Book > Chapter Break: the new text, its title, Undo
    gui/test_clippings.cpp                       # Clippings: cut, Undo and Redo, insert, restore
    gui/test_format_dialogs.cpp                  # Format > Font..., Paragraph..., the color submenus
    gui/test_quick_character_palette.cpp         # Insert > Quick Character: the palette at the cursor
    gui/test_formatting_characters.cpp           # Insert > Formatting Character
)

# Windows: Add compatibility shims for Catch2 missing CRT symbols (Task #00035 blocker)
if(WIN32)
    list(APPEND TEST_SOURCES catch2_windows_compat.cpp)
endif()

set(TEST_SOURCES ${TEST_SOURCES}
    # Source files under test (needed for linking)
    ${CMAKE_SOURCE_DIR}/src/core/logger.cpp
    ${CMAKE_SOURCE_DIR}/src/core/settings_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/core/settings_schema.cpp
    ${CMAKE_SOURCE_DIR}/src/core/cmd_line_parser.cpp
    ${CMAKE_SOURCE_DIR}/src/core/extension_points.cpp
    ${CMAKE_SOURCE_DIR}/src/core/window_editor_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/core/event_bus.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_manifest.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_archive.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_signature.cpp
    ${CMAKE_SOURCE_DIR}/src/core/trusted_keys.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_host.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_api.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_api_embedded.cpp
    ${CMAKE_SOURCE_DIR}/src/core/plugin_settings.cpp
    ${CMAKE_SOURCE_DIR}/src/core/python_plugin.cpp
    ${CMAKE_SOURCE_DIR}/src/core/python_interpreter.cpp
    ${CMAKE_SOURCE_DIR}/src/core/busy_pulse.cpp
    ${CMAKE_SOURCE_DIR}/src/core/chapter_document.cpp
    ${CMAKE_SOURCE_DIR}/src/core/chapter_scenes.cpp
    ${CMAKE_SOURCE_DIR}/src/core/chapter_versions.cpp
    ${CMAKE_SOURCE_DIR}/src/core/text_diff.cpp
    ${CMAKE_SOURCE_DIR}/src/core/access_keys.cpp
    ${CMAKE_SOURCE_DIR}/src/core/text_statistics.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_activity.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_statistics.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_goals.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_plan.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_awards.cpp
    ${CMAKE_SOURCE_DIR}/src/core/writing_journal.cpp
    ${CMAKE_SOURCE_DIR}/src/core/text_file.cpp
    ${CMAKE_SOURCE_DIR}/src/core/standalone_file.cpp
    ${CMAKE_SOURCE_DIR}/src/core/file_trash.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_type_package.cpp
    ${CMAKE_SOURCE_DIR}/src/core/roman_numerals.cpp
    ${CMAKE_SOURCE_DIR}/src/core/package_json.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_package.cpp
    ${CMAKE_SOURCE_DIR}/src/core/kind_package.cpp
    ${CMAKE_SOURCE_DIR}/src/core/style_package.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_field_set.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_names.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_name_index.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_relations.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_type_registry.cpp
    ${CMAKE_SOURCE_DIR}/src/core/kind_words.cpp
    ${CMAKE_SOURCE_DIR}/src/core/affix_expander.cpp
    ${CMAKE_SOURCE_DIR}/src/core/name_declension.cpp
    ${CMAKE_SOURCE_DIR}/src/core/name_declension_polish.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_dictionary.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_dictionary_rules.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_dictionary_file.cpp
    ${CMAKE_SOURCE_DIR}/src/core/material_kinds.cpp
    ${CMAKE_SOURCE_DIR}/src/core/cover_material.cpp
    ${CMAKE_SOURCE_DIR}/src/core/spread.cpp
    ${CMAKE_SOURCE_DIR}/src/core/publishing_texts.cpp
    ${CMAKE_SOURCE_DIR}/src/core/publishing_texts_templates.cpp
    ${CMAKE_SOURCE_DIR}/src/core/volume_materials.cpp
    ${CMAKE_SOURCE_DIR}/src/core/volume_copies.cpp
    ${CMAKE_SOURCE_DIR}/src/core/card_data.cpp
    ${CMAKE_SOURCE_DIR}/src/core/source_description.cpp
    ${CMAKE_SOURCE_DIR}/src/core/bibliography.cpp
    ${CMAKE_SOURCE_DIR}/src/core/bibliography_records.cpp
    ${CMAKE_SOURCE_DIR}/src/core/source_catalogs.cpp
    ${CMAKE_SOURCE_DIR}/src/core/link_roles.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_project.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_project_kinds.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_project_reading.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_project_reading_elements.cpp
    ${CMAKE_SOURCE_DIR}/src/core/book_project_writing.cpp
    ${CMAKE_SOURCE_DIR}/src/core/element_tree.cpp
    ${CMAKE_SOURCE_DIR}/src/core/clipping.cpp
    ${CMAKE_SOURCE_DIR}/src/core/old_book_conversion.cpp
    ${CMAKE_SOURCE_DIR}/src/core/package_card.cpp
    ${CMAKE_SOURCE_DIR}/src/core/unicode_paths.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utils/svg_converter.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_card_fields.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_publishing.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_series.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_plan.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_older_books.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_new_project.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_book_types.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_elements.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_places.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_files.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_book_settings.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_details.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_scenes.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_links.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_cards.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_dictionary.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_sources.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_clippings.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_texts.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_statistics.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_versions.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_archive.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_manager_archive_unpacking.cpp
    ${CMAKE_SOURCE_DIR}/src/core/recent_books_manager.cpp
    # OpenSpec #00041: SQLite Project Database
    ${CMAKE_SOURCE_DIR}/src/core/project_database.cpp
    ${CMAKE_SOURCE_DIR}/src/core/database_schema_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/core/project_lock.cpp
    ${CMAKE_SOURCE_DIR}/src/core/backup_manager.cpp
    # OpenSpec #00042: Custom Text Editor
    ${CMAKE_SOURCE_DIR}/src/editor/editor_types.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/kml_serializer.cpp  # OpenSpec #00043 Phase 11.2: KmlSerializer
    ${CMAKE_SOURCE_DIR}/src/editor/kml_list_elements.cpp  # The list elements open while KML is written
    ${CMAKE_SOURCE_DIR}/src/editor/tab_guides.cpp      # The tab guides of a text
    ${CMAKE_SOURCE_DIR}/src/editor/kml_format_registry.cpp  # OpenSpec #00043: Shared KML format registry
    ${CMAKE_SOURCE_DIR}/src/editor/annotation.cpp  # Comments, TODOs and notes
    ${CMAKE_SOURCE_DIR}/src/editor/text_link.cpp   # Links in the text
    ${CMAKE_SOURCE_DIR}/src/editor/text_highlight.cpp   # The wave under a word with an issue
    ${CMAKE_SOURCE_DIR}/src/editor/paragraph_styles.cpp  # Paragraph styles of a book, editing around the objects of its text
    ${CMAKE_SOURCE_DIR}/src/editor/text_objects.cpp      # The objects of a text: characters, KML elements, scene attributes
    ${CMAKE_SOURCE_DIR}/src/editor/paragraph_format.cpp  # A paragraph's own formatting: indents, spacing, breaks
    ${CMAKE_SOURCE_DIR}/src/editor/character_format.cpp  # The character formatting of Format > Font, Change Case
    ${CMAKE_SOURCE_DIR}/src/editor/text_lists.cpp        # Bulleted and numbered lists
    ${CMAKE_SOURCE_DIR}/src/editor/text_tables.cpp       # Tables of the text
    ${CMAKE_SOURCE_DIR}/src/editor/text_tables_kml.cpp   # Tables: their properties in KML
    ${CMAKE_SOURCE_DIR}/src/editor/text_images.cpp       # Images of the text
    ${CMAKE_SOURCE_DIR}/src/editor/text_images_kml.cpp   # The properties of images in KML
    ${CMAKE_SOURCE_DIR}/src/editor/text_images_drawing.cpp # Pictures of images as they show, their frames
    ${CMAKE_SOURCE_DIR}/src/editor/text_captions.cpp     # Numbered captions, cross-references, the list of figures
    ${CMAKE_SOURCE_DIR}/src/editor/text_caption_numbers.cpp  # Caption numbers, field texts
    ${CMAKE_SOURCE_DIR}/src/editor/text_fields.cpp       # Fields of the text
    ${CMAKE_SOURCE_DIR}/src/editor/text_points.cpp       # Fragments linked to the points of a template
    ${CMAKE_SOURCE_DIR}/src/editor/text_footnotes.cpp    # Footnotes and endnotes
    ${CMAKE_SOURCE_DIR}/src/editor/text_figures.cpp     # The images and tables of a text with their captions
    ${CMAKE_SOURCE_DIR}/src/editor/image_store.cpp       # The image files of a book
    ${CMAKE_SOURCE_DIR}/src/editor/table_editing.cpp     # Changes of tables (the Table menu)
    ${CMAKE_SOURCE_DIR}/src/editor/table_cell_split.cpp  # A cell split into rows and columns
    ${CMAKE_SOURCE_DIR}/src/editor/table_reordering.cpp  # Moving and sorting rows
    ${CMAKE_SOURCE_DIR}/src/editor/table_text_conversion.cpp  # Text to a table and back
    ${CMAKE_SOURCE_DIR}/src/editor/text_sorting.cpp      # Sorting rows and paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/formatting_marks.cpp  # The formatting marks of a paragraph
    ${CMAKE_SOURCE_DIR}/src/editor/style_resolver.cpp    # Sub-Project C WS4.4: StyleResolver (Q_OBJECT)
    ${CMAKE_SOURCE_DIR}/src/editor/viewport_manager.cpp      # OpenSpec #00043: ViewportManager
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor.cpp            # Phase 3.1: BookEditor widget
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_counts.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/annotation_cards.cpp  # The cards of the annotations under their paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_annotations.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_cards.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_checking.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_issue_search.cpp  # BookEditor: going to the next issue of spelling and grammar
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_tooltips.cpp  # BookEditor: the tooltips of the text
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_spelling.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_grammar.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_cursor.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_page_keys.cpp  # BookEditor: Page Up and Page Down
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_caret.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_text_keys.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_editing.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_autocorrect.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_undo.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_clipboard.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/pasted_content.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_formatting.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_paragraph_format.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_format_painter.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_lists.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_links.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_notes.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_images.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_image_selection.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_captions.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_fields.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_points.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_places.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_tab_guides.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_image_look.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_input.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_drag.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_context_menu.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_search.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_tables.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_table_commands.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_sorting.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_view.cpp
    ${CMAKE_SOURCE_DIR}/src/editor/find_replace_bar.cpp       # Find/Replace bar of the editor
    ${CMAKE_SOURCE_DIR}/src/editor/version_comparison.cpp     # A version compared with the text now
    ${CMAKE_SOURCE_DIR}/src/editor/book_editor_accessible.cpp  # Task 7.16: Accessibility
    ${CMAKE_SOURCE_DIR}/src/editor/buffer_commands.cpp       # Cursor position helpers
    ${CMAKE_SOURCE_DIR}/src/editor/text_keys.cpp             # The keys of the text on each system
    ${CMAKE_SOURCE_DIR}/src/editor/auto_correct.cpp          # Autocorrect: the changes of the text as it is typed
    ${CMAKE_SOURCE_DIR}/src/editor/auto_correct_marks.cpp    # Autocorrect: quotation marks and the characters around words
    ${CMAKE_SOURCE_DIR}/src/editor/auto_correct_words.cpp    # Autocorrect: the changes of a word when what ends it is typed
    ${CMAKE_SOURCE_DIR}/src/editor/auto_link.cpp             # Autocorrect: Internet addresses typed in the text become links
    ${CMAKE_SOURCE_DIR}/src/editor/search_engine.cpp        # OpenSpec #00044 Task 9.4: SearchEngine
    ${CMAKE_SOURCE_DIR}/src/editor/search_forms.cpp         # The forms of the search of all forms
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_model.cpp  # KML reader
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_model_access.cpp  # KML reader: the paragraphs and tables it read
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_model_annotations.cpp  # KML reader: the annotations of a chapter
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_model_paragraphs.cpp  # KML reader: a paragraph as it is read
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_model_tables.cpp  # KML reader: the tables of a chapter
    ${CMAKE_SOURCE_DIR}/src/editor/kml_document_filling.cpp  # A document filled from KML as the editor reads it
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout.cpp  # OpenSpec #00043 Phase 11.11: Custom layout
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_geometry.cpp  # The layout: where the blocks and lines are, the QAbstractTextDocumentLayout queries
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_tables.cpp  # The layout of tables: columns, rows, cells, headers on each page
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_settings.cpp  # The layout: its settings
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_on_demand.cpp  # The layout: the layout on demand
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_page_flow.cpp  # The layout: the positions of the blocks, the blocks and lines placed on the pages
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_styles.cpp  # The layout: paragraph metrics from styles, numbers on the margin, list markers
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_fields.cpp  # The layout: captions, cross-references, the list of figures, fields
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_objects.cpp  # The layout: objects of the text and images
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_notes.cpp  # The layout of the notes
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_note_drawing.cpp  # The layout of the notes: drawn under paragraphs and at the bottom of pages
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_note_numbers.cpp  # The layout of the notes: their numbers
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_note_rooms.cpp  # The layout of the notes: the room under paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/kalahari_text_document_layout_floats.cpp  # The images the text flows around
    ${CMAKE_SOURCE_DIR}/src/editor/text_source_adapter.cpp      # OpenSpec #00043 Phase 12.1: Text source adapters
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline.cpp   # OpenSpec #00043 Phase 12.1: Unified render pipeline
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_settings.cpp # Render pipeline: its settings and what they compute
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_geometry.cpp # Render pipeline: where the document is in the widget, its pages
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_pages.cpp # Render pipeline: the desk, the sheets, a page as printed
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_text.cpp # Render pipeline: the paragraphs, their colors as shown, Focus
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_tables.cpp # Render pipeline: the grids of the tables, their header copies
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_highlights.cpp # Render pipeline: ranges of the text and their highlights
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_cursor.cpp # Render pipeline: the cursor, the drop caret, the selection
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_marks.cpp # Render pipeline: the marks of the annotations and of the paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/editor_render_pipeline_margin_numbers.cpp # Render pipeline: the numbers on the margin
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel.cpp  # Navigator expansion state tests
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_activation.cpp  # A node chosen, activated or given keys
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_adding.cpp  # Add... on a node
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_elements.cpp  # The nodes of the elements of the book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_expansion.cpp  # The open nodes kept between sessions
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_files.cpp  # Files outside the book and unassigned
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_filter.cpp  # The filter of the tree
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_highlight.cpp  # The node of the open text
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_icons.cpp  # The icons of the nodes
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_menu.cpp  # The context menu of a node
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_places.cpp  # Where elements are dropped and moved
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_series.cpp  # The volumes of a series
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_panel_workshop.cpp  # The Workshop and its groups
    ${CMAKE_SOURCE_DIR}/src/gui/panels/navigator_tree.cpp  # The tree of the Navigator
    ${CMAKE_SOURCE_DIR}/src/gui/recent_books_menu.cpp       # File > Recent Books submenu
    ${CMAKE_SOURCE_DIR}/src/gui/program_instance.cpp        # A later start hands its request over
    ${CMAKE_SOURCE_DIR}/src/gui/installation.cpp            # The log of an installed program, --self-test
    ${CMAKE_SOURCE_DIR}/src/gui/menu_builder.cpp            # The menus of the commands: the File menu, the titles and order for the shortcuts list
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator.cpp   # Navigator commands on the open project
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_series.cpp  # The volumes of a series
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_editors.cpp  # The elements open on tabs to edit them
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_adding.cpp  # The elements added and shown where they went
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_deleting.cpp  # An element deleted from the book
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_unassigned.cpp  # The files of "Unassigned Files"
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_moving.cpp  # The elements moved
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_renaming.cpp  # The names of elements, nodes and sections
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_grouping.cpp  # The sections shown, the Workshop grouped
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_materials.cpp  # The materials open
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_downloads.cpp  # The downloads for the materials
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_quotes.cpp  # The quotes of the sources
    ${CMAKE_SOURCE_DIR}/src/gui/navigator_coordinator_incoming.cpp  # The materials dropped or pasted
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel.cpp # Properties panel of the Navigator commands
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_book.cpp  # The page of the book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_chapter.cpp  # The page of an element of the book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_spread.cpp  # A spread on the page of an element
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_versions.cpp  # The group of the versions of a text
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_divisions.cpp  # The pages of a section and of a part
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_editor.cpp  # The page of the text in the editor
    ${CMAKE_SOURCE_DIR}/src/gui/panels/properties_panel_endpaper.cpp  # The page of an endpaper
    ${CMAKE_SOURCE_DIR}/src/gui/panels/plot_fields_box.cpp  # Its group of the plot of a text
    ${CMAKE_SOURCE_DIR}/src/gui/panels/book_fields_box.cpp  # Its group of the own fields of the book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/footnotes_panel.cpp  # The Footnotes panel
    ${CMAKE_SOURCE_DIR}/src/gui/footnotes_panel_coordinator.cpp  # The Footnotes panel and the texts
    ${CMAKE_SOURCE_DIR}/src/gui/panels/figures_panel.cpp  # The panel Images and Tables
    ${CMAKE_SOURCE_DIR}/src/gui/figures_panel_coordinator.cpp  # The panel Images and Tables and the texts
    ${CMAKE_SOURCE_DIR}/src/gui/panels/paragraph_panel.cpp  # Paragraph and Styles panel
    # GUI dependencies for FindReplaceBar and the GUI tests
    ${CMAKE_SOURCE_DIR}/src/core/art_provider.cpp          # ArtProvider for icons
    ${CMAKE_SOURCE_DIR}/src/gui/command_registry.cpp       # Sub-Project C WS4.1: CommandRegistry for resetSingletons()
    ${CMAKE_SOURCE_DIR}/src/gui/command.cpp                 # Sub-Project C WS4.1: Command/KeyboardShortcut for CommandRegistry
    ${CMAKE_SOURCE_DIR}/src/gui/command_registrar.cpp       # Editor Stage 3: the application's commands, for shortcut checks
    ${CMAKE_SOURCE_DIR}/src/gui/settings_dialog.cpp         # Editor Stage 4: settings dialog layout checks
    ${CMAKE_SOURCE_DIR}/src/gui/settings/settings_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/settings_search.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/general_pages.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/spelling_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/grammar_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/appearance_pages.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/editor_pages.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/images_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/tables_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/auto_correct_page.cpp  # Settings > Editor > Auto-correct
    ${CMAKE_SOURCE_DIR}/src/gui/settings/quick_insert_page.cpp  # Settings > Editor > Quick Insert
    ${CMAKE_SOURCE_DIR}/src/gui/settings/repetitions_page.cpp  # Settings > Editor > Repetitions
    ${CMAKE_SOURCE_DIR}/src/gui/settings/versions_page.cpp  # Settings > Editor > Versions
    ${CMAKE_SOURCE_DIR}/src/gui/settings/clippings_page.cpp  # Settings > Editor > Clippings
    ${CMAKE_SOURCE_DIR}/src/gui/settings/lists_page.cpp  # Settings > Editor > Lists
    ${CMAKE_SOURCE_DIR}/src/gui/settings/annotations_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/notifications_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/navigator_page.cpp  # Settings > Navigator
    ${CMAKE_SOURCE_DIR}/src/gui/settings/cards_page.cpp  # Settings > Cards
    ${CMAKE_SOURCE_DIR}/src/gui/settings/materials_page.cpp  # Settings > Materials
    ${CMAKE_SOURCE_DIR}/src/gui/settings/plot_board_page.cpp  # Settings > Plot Board
    ${CMAKE_SOURCE_DIR}/src/gui/settings/network_page.cpp  # Settings > Network > Materials
    ${CMAKE_SOURCE_DIR}/src/gui/settings/folders_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/import_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings/file_associations_page.cpp  # Files > File Associations
    ${CMAKE_SOURCE_DIR}/src/gui/settings/shortcuts_page.cpp  # Settings > Keyboard Shortcuts
    ${CMAKE_SOURCE_DIR}/src/gui/settings/shortcuts_page_list.cpp  # Keyboard Shortcuts: the list
    ${CMAKE_SOURCE_DIR}/src/gui/settings/shortcuts_page_search.cpp  # Keyboard Shortcuts: the search
    ${CMAKE_SOURCE_DIR}/src/gui/settings/shortcuts_page_detail.cpp  # Keyboard Shortcuts: the selected command, messages
    ${CMAKE_SOURCE_DIR}/src/gui/settings/shortcuts_page_files.cpp  # Keyboard Shortcuts: Import and Export
    ${CMAKE_SOURCE_DIR}/src/gui/settings/stats_pages.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/shortcut_rules.cpp          # Which keys a command can have
    ${CMAKE_SOURCE_DIR}/src/gui/shortcut_settings.cpp       # The user's keys in the settings and files
    ${CMAKE_SOURCE_DIR}/src/gui/widget_keys.cpp             # Qt's widgets have the keys of Windows
    ${CMAKE_SOURCE_DIR}/src/gui/diagnostic_menus.cpp        # The items of the Diagnostics and Dev Tools menus
    ${CMAKE_SOURCE_DIR}/src/gui/utils/access_keys.cpp       # The access keys of the menus of the window
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/color_config_widget.cpp  # ColorConfigWidget for SettingsDialog
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/length_spin_box.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/line_width_box.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/color_menu.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/list_set_tile.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/shortcut_recorder.cpp  # A field that records key presses
    ${CMAKE_SOURCE_DIR}/src/gui/utils/language_names.cpp    # Names of languages in the program's language
    ${CMAKE_SOURCE_DIR}/src/gui/utils/layout_utils.cpp      # clearLayout for SettingsDialog
    ${CMAKE_SOURCE_DIR}/src/gui/utils/panel_toggle.cpp      # Show/hide toggles of the dock panels
    ${CMAKE_SOURCE_DIR}/src/gui/utils/setting_toggle.cpp    # Toggles that show an on/off setting
    ${CMAKE_SOURCE_DIR}/src/gui/utils/program_folders.cpp   # Folders of the program and of the file windows
    ${CMAKE_SOURCE_DIR}/src/gui/utils/document_commands.cpp  # The commands of the document in front
    ${CMAKE_SOURCE_DIR}/src/gui/utils/distraction_free_layout.cpp  # The window's layout for Distraction-Free writing
    ${CMAKE_SOURCE_DIR}/src/gui/utils/tab_focus.cpp         # The keys go to the page in front of the tabs
    ${CMAKE_SOURCE_DIR}/src/gui/utils/key_modifiers.cpp     # The modifiers of a key, the keypad aside
    ${CMAKE_SOURCE_DIR}/src/gui/utils/text_flags.cpp        # The flags of a text drawn in a rectangle
    ${CMAKE_SOURCE_DIR}/src/gui/utils/color_group.cpp       # The colours of an item drawn by a delegate
    ${CMAKE_SOURCE_DIR}/src/gui/utils/chapter_cursor.cpp    # A chapter opens where its cursor was
    ${CMAKE_SOURCE_DIR}/src/gui/panels/editor_panel.cpp     # Editor panel: settings to and from its editor
    ${CMAKE_SOURCE_DIR}/src/gui/panels/editor_panel_auto_correct.cpp  # Its autocorrect from the settings
    ${CMAKE_SOURCE_DIR}/src/gui/utils/caps_lock.cpp         # Caps Lock turned off after autocorrect
    ${CMAKE_SOURCE_DIR}/src/gui/special_characters.cpp      # Special characters: groups, names, search
    ${CMAKE_SOURCE_DIR}/src/gui/special_character_choices.cpp  # The favorite characters and those inserted last
    ${CMAKE_SOURCE_DIR}/src/gui/character_commands.cpp      # The commands of the characters given keys
    ${CMAKE_SOURCE_DIR}/src/gui/auto_correct_replacements.cpp  # The replacement table of auto-correct
    ${CMAKE_SOURCE_DIR}/src/gui/special_character_coordinator.cpp  # Insert > Special Character...
    ${CMAKE_SOURCE_DIR}/src/gui/spelling_coordinator.cpp    # Spelling as you type: the editors' dictionary
    ${CMAKE_SOURCE_DIR}/src/gui/grammar_coordinator.cpp     # Grammar as you type: the editors' LanguageTool server
    ${CMAKE_SOURCE_DIR}/src/gui/spelling_panel_coordinator.cpp  # The Spelling and Grammar panel and the text in front
    ${CMAKE_SOURCE_DIR}/src/gui/repetitions_coordinator.cpp  # The Repetitions panel and the texts
    ${CMAKE_SOURCE_DIR}/src/gui/repetitions_coordinator_counting.cpp  # Counting the repetitions
    ${CMAKE_SOURCE_DIR}/src/gui/grammar_components.cpp      # Grammar: Java and LanguageTool on this computer
    ${CMAKE_SOURCE_DIR}/src/gui/language_tool_server.cpp    # Grammar: the LanguageTool server the program starts
    ${CMAKE_SOURCE_DIR}/src/gui/grammar_setup.cpp           # Grammar: Java and LanguageTool downloaded and prepared
    ${CMAKE_SOURCE_DIR}/src/gui/panels/annotation_entry.cpp  # Annotations panel: filters and orders
    ${CMAKE_SOURCE_DIR}/src/gui/panels/annotation_card.cpp   # Annotations panel: cards
    ${CMAKE_SOURCE_DIR}/src/gui/panels/annotation_colors.cpp # Annotations: readable colors of cards
    ${CMAKE_SOURCE_DIR}/src/gui/panels/annotation_frame.cpp  # Annotations: the frame text is written in
    ${CMAKE_SOURCE_DIR}/src/gui/panels/note_frame.cpp        # Notes: the frame their text is written in
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_frame.cpp     # The frames over the editor
    ${CMAKE_SOURCE_DIR}/src/gui/panels/annotations_panel.cpp # Annotations panel
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spelling_issue_list.cpp  # Spelling and Grammar panel: the cards
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spelling_issue_card.cpp  # the card of an issue, its colors
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spelling_issue_buttons.cpp  # a card's suggestions, actions
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spelling_issue_context.cpp  # the words around an issue
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spelling_panel.cpp  # Spelling and Grammar panel
    ${CMAKE_SOURCE_DIR}/src/gui/panels/repetitions_panel.cpp  # Repetitions panel
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel.cpp  # Statistics panel
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel_today.cpp  # Statistics panel: the view Today
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel_days.cpp  # Statistics panel: the views Week and 30 Days
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel_book.cpp  # Statistics panel: the view Book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel_hours.cpp  # Statistics panel: the view When You Write
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_panel_awards.cpp  # Statistics panel: the view Achievements
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_graph.cpp  # Statistics panel: the graphs
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_numbers.cpp  # Statistics panel: the numbers under a graph
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_stats_badge.cpp  # Statistics panel: the badge won last
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_goals_tab.cpp  # The tab Writing Goals and Deadlines
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_awards_tab.cpp  # The tab Challenges and Badges
    ${CMAKE_SOURCE_DIR}/src/gui/panels/writing_schedule_tab.cpp  # The tab Writing Schedule
    ${CMAKE_SOURCE_DIR}/src/gui/annotations_coordinator.cpp  # Annotation commands and the panel
    ${CMAKE_SOURCE_DIR}/src/gui/annotations_coordinator_frame.cpp  # The frame of an annotation's text
    ${CMAKE_SOURCE_DIR}/src/gui/paragraph_marks_coordinator.cpp  # Paperclips of linked paragraphs
    ${CMAKE_SOURCE_DIR}/src/gui/paragraph_marks_clippings.cpp  # Scissors of the clippings
    ${CMAKE_SOURCE_DIR}/src/gui/writing_stats_coordinator.cpp  # The statistics bar and goals
    ${CMAKE_SOURCE_DIR}/src/gui/writing_awards_tracker.cpp  # The badges and challenges won
    ${CMAKE_SOURCE_DIR}/src/gui/writing_stats_model.cpp  # The statistics of writing shown
    ${CMAKE_SOURCE_DIR}/src/gui/material_list_coordinator.cpp  # The lists of the materials on tabs
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator.cpp  # The plot board on its tab
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator_texts.cpp  # New texts, texts in the plan
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator_arrange.cpp  # Cards moved, added, cut
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator_plan.cpp  # The scenes moved, the plans
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator_scenes.cpp  # The scenes changed
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_coordinator_chronology.cpp  # The chronology of the plan
    ${CMAKE_SOURCE_DIR}/src/gui/plan_chronology.cpp  # The module of the chronology of the Book Plan
    ${CMAKE_SOURCE_DIR}/src/gui/edit_coordinator.cpp        # Edit commands on the focused element
    ${CMAKE_SOURCE_DIR}/src/gui/edit_coordinator_reasons.cpp  # Why the Edit commands are greyed out
    ${CMAKE_SOURCE_DIR}/src/gui/paragraph_style_menu.cpp    # Format > Text Style: the text's styles
    ${CMAKE_SOURCE_DIR}/src/gui/book_styles.cpp             # The paragraph styles of the open book
    ${CMAKE_SOURCE_DIR}/src/gui/style_draft.cpp             # A style as the window of a style changes it
    ${CMAKE_SOURCE_DIR}/src/gui/caption_settings.cpp        # The settings of new images and captions
    ${CMAKE_SOURCE_DIR}/src/gui/book_texts.cpp              # The texts of the book in reading order
    ${CMAKE_SOURCE_DIR}/src/gui/book_page_numbers.cpp       # The first pages of the texts in the book
    ${CMAKE_SOURCE_DIR}/src/gui/caption_coordinator.cpp     # The numbered captions of the book
    ${CMAKE_SOURCE_DIR}/src/gui/book_export_coordinator.cpp # The export of the book to DOCX and Markdown
    ${CMAKE_SOURCE_DIR}/src/gui/book_export_coordinator_book.cpp # The book for the file or the printer
    ${CMAKE_SOURCE_DIR}/src/gui/printer_driver.cpp # The settings of the driver of a printer (Windows)
    ${CMAKE_SOURCE_DIR}/src/gui/plugin_coordinator.cpp      # The commands and panels of the plugins
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_texts.cpp       # The texts of an imported file added to the book
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan.cpp        # The plan of an import: the texts, kinds, styles
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan_plugins.cpp  # Import plan: the formats of the plugins and their texts
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan_project.cpp  # Import plan: a project of Scrivener: notes, research
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan_kinds.cpp  # Import plan: the kinds of the texts
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan_texts.cpp  # Import plan: the rows and the texts they become
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_plan_styles.cpp  # Import plan: the styles of the files and new book styles
    ${CMAKE_SOURCE_DIR}/src/gui/book_import_coordinator.cpp # The import of DOCX, Markdown and plain text
    ${CMAKE_SOURCE_DIR}/src/gui/footnote_coordinator.cpp    # Insert > Footnote, Endnote and the frame of a note
    ${CMAKE_SOURCE_DIR}/src/gui/image_filter_coordinator.cpp  # One filter for every image of the book
    ${CMAKE_SOURCE_DIR}/src/gui/book_search_coordinator.cpp  # Find in Book and Replace All in Book
    ${CMAKE_SOURCE_DIR}/src/gui/book_search_coordinator_replace.cpp  # Replace All in Book and its Undo
    ${CMAKE_SOURCE_DIR}/src/gui/chapter_break_coordinator.cpp  # Book > Chapter Break
    ${CMAKE_SOURCE_DIR}/src/gui/clippings_coordinator.cpp  # Cut to Clippings, Insert > Clipping
    ${CMAKE_SOURCE_DIR}/src/gui/clippings_coordinator_steps.cpp  # The undo of the texts, the tabs
    ${CMAKE_SOURCE_DIR}/src/gui/cards_in_text_coordinator.cpp  # The cards in the texts
    ${CMAKE_SOURCE_DIR}/src/gui/field_coordinator.cpp       # The fields of the open texts, Insert > Field...
    ${CMAKE_SOURCE_DIR}/src/gui/own_fields.cpp              # The own fields of a book and its series
    ${CMAKE_SOURCE_DIR}/src/gui/list_sets.cpp               # The sets of list formats
    ${CMAKE_SOURCE_DIR}/src/gui/list_sets_menu.cpp          # Format > Pick List Set, the arrows
    ${CMAKE_SOURCE_DIR}/src/gui/go_to_coordinator.cpp       # Edit > Go To...
    ${CMAKE_SOURCE_DIR}/src/gui/style_coordinator.cpp       # New, changed and deleted styles of the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/style_dialog.cpp    # New Style and Modify Style
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/style_dialog_common_parts.cpp  # The window of a style: the parts both variants have
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/style_dialog_preview.cpp  # The window of a style: StylePreview
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/style_dialog_tabs.cpp  # The window of a style on tabs
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/manage_styles_dialog.cpp  # Manage Styles
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/style_tag_delegate.cpp  # Names of styles with their tags
    ${CMAKE_SOURCE_DIR}/src/gui/auto_correct_coordinator.cpp  # Auto-correct turned on and off as a whole
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_keys.cpp            # A toolbar gives the keys back after a command
    ${CMAKE_SOURCE_DIR}/src/gui/dock_coordinator.cpp        # The panels of the main window and their layout
    ${CMAKE_SOURCE_DIR}/src/gui/panel_tabs.cpp              # The program's own tabs of the docked panels
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/panel_tab_bar.cpp   # The tabs of a group of panels
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/panel_tab_bar_input.cpp   # Their mouse and keys
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/panel_tab_bar_layout.cpp  # Their sizes and rows
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/central_tabs.cpp    # The tabs in the middle of the window
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator.cpp    # Save All and the document commands
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_new.cpp  # New files and books
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_books.cpp  # Opening and closing books
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_open_errors.cpp  # Why a book does not open
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_saving.cpp  # Save, Save As, Save All
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_standalone_files.cpp  # The files outside the book
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_standalone_saving.cpp  # Saving them
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_info_bar.cpp  # The info bar and its notices
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_add_to_book.cpp  # Add to Book
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_archives.cpp  # Project archives
    ${CMAKE_SOURCE_DIR}/src/gui/document_coordinator_lifecycle.cpp  # A book opened and closed
    ${CMAKE_SOURCE_DIR}/src/gui/document_windows.cpp        # The texts in the tabs and in windows of their own
    ${CMAKE_SOURCE_DIR}/src/gui/document_windows_menu.cpp   # The Window menu
    ${CMAKE_SOURCE_DIR}/src/gui/detached_window.cpp         # A window of its own of tabs of the book window
    ${CMAKE_SOURCE_DIR}/src/gui/main_window.cpp             # The book windows of the program, with their parts below
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_windows.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_layout.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_status_bar.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_documents.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_navigator.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_workshop.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_edit.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_tables.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_images.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_book.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_format.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_view.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_text_tools.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_checking.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/main_window_book_tools.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/settings_coordinator.cpp    # The Settings dialog of a book window
    ${CMAKE_SOURCE_DIR}/src/gui/diagnostic_controller.cpp   # The Diagnostics menu of a book window
    ${CMAKE_SOURCE_DIR}/src/editor/editor_benchmark.cpp     # The editor's benchmark of the Diagnostics menu
    ${CMAKE_SOURCE_DIR}/src/gui/panels/dashboard_panel.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/loading_overlay.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/panels/dashboard_layouts.cpp  # The Dashboard on a narrow panel
    ${CMAKE_SOURCE_DIR}/src/gui/panels/log_panel.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/panels/search_panel.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/panels/assistant_panel.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/panels/notifications_panel.cpp   # The notifications of the session
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/info_bar.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/notifications.cpp            # The notifications of a book window
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/cover_plan.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/cover_plan_endpapers.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/cover_plan_sheets.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/publishing_set_view.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/standalone_info_bar.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/path_label.cpp  # The paths of the recent books
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/wrapping_label.cpp  # Texts that wrap only where they must
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/collapsible_section.cpp  # Fields under a header that opens and closes them
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/wrapping_button.cpp  # Buttons that wrap only where they must
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/flow_layout.cpp  # Rows of buttons that wrap on a narrow panel
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/card_bar.cpp  # The commands of the bar over a tab
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/length_meter.cpp  # The length of a text against its target
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/segmented_layout.cpp  # Joined buttons on a narrow panel
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/height_for_width_scroll_area.cpp  # Filters that scroll in a low panel
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/tool_button_columns.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/fitting_scroll_area.cpp
    ${CMAKE_SOURCE_DIR}/src/core/log_panel_sink.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/status_bar_statistics.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/status_bar_page.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/stats_painter.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/badge_painter.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/status_bar_writing.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/writing_stats_bar.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/writing_stats_bar_graph.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/schedule_view.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/schedule_view_input.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/schedule_view_paint.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/utils/reading_time.cpp
    ${CMAKE_SOURCE_DIR}/src/gui/utils/scaled_font.cpp  # A font of another size, in its own unit
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager.cpp         # Toolbars of the main window
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_defaults.cpp  # The built-in toolbars
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_layout.cpp  # Their places, the default layout
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_menus.cpp  # View > Toolbars, the context menu
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_customization.cpp  # The writer's toolbars
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_configurations.cpp  # Saved and loaded
    ${CMAKE_SOURCE_DIR}/src/gui/toolbar_manager_font_widgets.cpp  # The font fields
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/toolbar_manager_dialog.cpp  # Toolbar Manager dialog for ToolbarManager
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/kalahari_dialog.cpp          # Base of the program's own dialogs
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/about_dialog.cpp             # About on the common base
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/icon_downloader_dialog.cpp   # Icon Downloader on the common base
    ${CMAKE_SOURCE_DIR}/src/core/utils/icon_downloader.cpp           # Downloads of the Icon Downloader
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/message_dialog.cpp           # Own messages, questions and typed texts
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/notification_dialog.cpp      # The program's own window of notifications
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/open_book_dialog.cpp         # Opening a Book: in a new window or in this one
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/grammar_setup_dialog.cpp     # The window of the grammar preparation
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/progress_dialog.cpp          # Own window for the progress of a long task
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/color_dialog.cpp             # Own window for choosing a color
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/color_palettes.cpp           # The palettes of the color window
    ${CMAKE_SOURCE_DIR}/src/gui/section_words.cpp                    # Parts of the book in sentences
    ${CMAKE_SOURCE_DIR}/src/gui/kind_names.cpp                       # Kinds of elements in sentences
    ${CMAKE_SOURCE_DIR}/src/gui/avatar.cpp                           # The parts of a portrait
    ${CMAKE_SOURCE_DIR}/src/gui/avatar_art.cpp                       # Their drawings
    ${CMAKE_SOURCE_DIR}/src/gui/avatar_palettes.cpp                  # Their colors
    ${CMAKE_SOURCE_DIR}/src/gui/avatar_words.cpp                     # The look in words
    ${CMAKE_SOURCE_DIR}/src/gui/name_labels.cpp                      # Cases and kinds of names
    ${CMAKE_SOURCE_DIR}/src/gui/cover_names.cpp                      # The materials of the cover in words
    ${CMAKE_SOURCE_DIR}/src/gui/publishing_names.cpp                 # The texts for publishers in words
    ${CMAKE_SOURCE_DIR}/src/gui/publishing_set.cpp                   # The set for a publisher in words
    ${CMAKE_SOURCE_DIR}/src/gui/volume_names.cpp                     # Volumes of the cover
    ${CMAKE_SOURCE_DIR}/src/gui/source_names.cpp                     # The sources in words
    ${CMAKE_SOURCE_DIR}/src/gui/pdf_files.cpp                        # PDF files as shown
    ${CMAKE_SOURCE_DIR}/src/gui/quick_insert_items.cpp               # What quick insert offers
    ${CMAKE_SOURCE_DIR}/src/gui/read_only_book.cpp                   # A book open read-only
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/element_place_picker.cpp     # The place of an element in the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/add_to_book_dialog.cpp       # A file as a new element of the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog.cpp          # A new element of the open book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_book.cpp     # New File: the kinds it offers
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_cover.cpp    # New File: cover, publishers
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_kind.cpp     # New File: the chosen tile
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_place.cpp    # New File: the place
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_source.cpp   # New File: a material's source
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_dialog_tiles.cpp    # New File: the tiles
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_entry.cpp           # New File: a kind described
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_file_kind_list.cpp       # New File: the list of the kinds
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_volume_dialog.cpp        # A new volume of a series
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/take_out_volume_dialog.cpp   # A volume taken out
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/join_book_dialog.cpp   # A book joined as a volume
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/publishing_choice.cpp  # The part and the template of a new text for publishers
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/publishing_template_editor.cpp  # A template changed beside a text for publishers
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/move_element_dialog.cpp      # A new place in the book for an element
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/delete_dialogs.cpp           # What goes from the book, and its files
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/dialog_parts.cpp             # Parts of the own dialogs
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/archive_dialogs.cpp          # What both archive windows share
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/archive_dialogs_export.cpp  # Export Project Archive
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/archive_dialogs_import.cpp  # Import Project Archive
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/book_output_dialog.cpp       # The tabs of the export and the print
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/print_book_dialog.cpp        # File > Print
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/print_book_dialog_sections.cpp  # Its sections
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/print_book_dialog_printer.cpp  # The printer chosen
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/print_sheet_preview.cpp      # Its preview of a sheet
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/export_book_dialog.cpp       # Export of the book to DOCX, PDF, Markdown, EPUB
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog.cpp       # Import of DOCX, Markdown and plain text
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_files.cpp  # ImportBookDialog - the tab File: the files, their encoding, how they are read
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_contents.cpp  # ImportBookDialog - what the tab File says is in the files and in a project of Scrivener
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_place.cpp  # ImportBookDialog - the tab Place: the book the texts go to, a new book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_division.cpp  # ImportBookDialog - the tab Division: where the texts start, the list of the texts
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_styles.cpp  # ImportBookDialog - the tabs Styles and Cleanup: how the text is written in the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_extras.cpp  # ImportBookDialog - the tab Annotations and Images: comments, notes, images, research
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_choices.cpp  # ImportBookDialog - the choices of the window and the settings import.*
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/import_book_dialog_run.cpp  # ImportBookDialog - the import, its result and Undo Import
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/file_preview_dialog.cpp      # The text of a file no element has
    ${CMAKE_SOURCE_DIR}/src/gui/utils/file_location.cpp              # A file shown in the file manager
    ${CMAKE_SOURCE_DIR}/src/gui/utils/file_associations.cpp          # The program of the files of Kalahari
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/flow_layout.cpp              # Items in more rows when narrow
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/rename_element_dialog.cpp    # New name of an element in the Navigator
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/special_character_dialog.cpp  # Insert > Special Character...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/list_dialogs.cpp  # Bullets and Numbering, Set Numbering Value
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/font_dialog.cpp  # Format > Font...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/paragraph_dialog.cpp  # Format > Paragraph...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/hyperlink_dialog.cpp  # Insert > Link...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/insert_table_dialog.cpp  # Insert > Table...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/caption_dialogs.cpp  # The windows of captions
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/footnote_settings_dialog.cpp  # Footnote Settings
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/field_dialogs.cpp  # The windows of the fields
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/edit_dialogs.cpp   # Paste Special... and Go To...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/table_dialogs.cpp  # The windows of the Table menu
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/table_dialogs_convert.cpp  # Text to Table... and Table to Text...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/image_properties_dialog.cpp  # Image > Image Properties...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/image_properties_dialog_previews.cpp  # Image Properties: the pictures of the image and of the wrapping
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/image_properties_dialog_size.cpp  # Image Properties: the page Size and Rotation
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/character_grid.cpp           # Characters in cells, in the font of the text
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/quick_character_palette.cpp  # Insert > Quick Character
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/character_dialogs.cpp        # The keys of a character, a replacement
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/link_dialog.cpp              # What a material is about
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/relation_dialog.cpp          # A relation of a card
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/portrait_dialog.cpp          # A portrait of parts
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/portrait_palettes_dialog.cpp # The palettes of portraits
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/paragraph_card_dialog.cpp    # A paragraph linked with a card
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/card_fields_dialog.cpp       # The fields of the cards of each kind
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/card_fields_dialog_changes.cpp  # Card Fields: the changes of the fields
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/card_field_dialogs.cpp       # A field of the writer, the values of its list
    ${CMAKE_SOURCE_DIR}/src/gui/material_file.cpp                    # The file of a material and its picture
    ${CMAKE_SOURCE_DIR}/src/gui/material_source.cpp                  # Where a material comes from
    ${CMAKE_SOURCE_DIR}/src/gui/material_downloader.cpp              # The title of a page, the copy of a picture
    ${CMAKE_SOURCE_DIR}/src/gui/source_lookup.cpp                    # A description from a catalog on the web
    ${CMAKE_SOURCE_DIR}/src/gui/link_names.cpp                       # The links of a material in lists
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_page.cpp             # The card of a material in Properties
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_page_cover.cpp       # The data of a material of the cover on its card
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_page_cover_text.cpp  # The text of a material of the cover on its card
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_page_links.cpp       # The links of a material on its card
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_page_source.cpp      # Where a material comes from, on its card
    ${CMAKE_SOURCE_DIR}/src/gui/panels/linked_materials_box.cpp      # LinkedMaterialsBox - the materials of an element
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/own_fields_box.cpp           # The writer's own fields of an element
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/relations_box.cpp            # The relations of a card
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/card_chapters_box.cpp        # The chapters a card is in
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/card_cell_delegate.cpp       # The cells of a list of cards that F2 edits
    ${CMAKE_SOURCE_DIR}/src/gui/panels/card_page.cpp                 # The card of a character, a location, an item
    ${CMAKE_SOURCE_DIR}/src/gui/panels/card_page_portraits.cpp       # The portraits of a card
    ${CMAKE_SOURCE_DIR}/src/gui/panels/card_page_portrait_drawing.cpp  # How it is drawn
    ${CMAKE_SOURCE_DIR}/src/gui/panels/cursor_card_box.cpp           # The card at the cursor in Properties
    ${CMAKE_SOURCE_DIR}/src/gui/panels/paragraph_cards_box.cpp  # ParagraphCardsBox - the cards of the paragraph at the cursor
    ${CMAKE_SOURCE_DIR}/src/gui/panels/card_panel.cpp                # The full card on a tab
    ${CMAKE_SOURCE_DIR}/src/gui/panels/publishing_card_panel.cpp  # The card For Publishers
    ${CMAKE_SOURCE_DIR}/src/gui/panels/publishing_card_versions.cpp  # Its versions
    ${CMAKE_SOURCE_DIR}/src/gui/panels/series_page.cpp  # The name and the volumes of a series in Properties
    ${CMAKE_SOURCE_DIR}/src/gui/panels/publishing_text_box.cpp  # A text for publishers in Properties
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/palette_edit.cpp             # A palette of colors to change
    ${CMAKE_SOURCE_DIR}/src/gui/panels/card_parts.cpp                # The small parts of the cards
    ${CMAKE_SOURCE_DIR}/src/gui/panels/source_boxes.cpp              # The groups of the card of a source
    ${CMAKE_SOURCE_DIR}/src/gui/panels/source_description_box.cpp    # The description of a source
    ${CMAKE_SOURCE_DIR}/src/gui/panels/preview_panel.cpp             # A preview of a file
    ${CMAKE_SOURCE_DIR}/src/gui/panels/image_preview_panel.cpp       # The preview of a material's picture
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spread_card.cpp               # The card of a spread
    ${CMAKE_SOURCE_DIR}/src/gui/panels/spread_card_views.cpp         # Its pages drawn
    ${CMAKE_SOURCE_DIR}/src/gui/material_list.cpp                    # The lists of the materials
    ${CMAKE_SOURCE_DIR}/src/gui/material_list_clippings.cpp          # The columns of the clippings
    ${CMAKE_SOURCE_DIR}/src/gui/material_list_rows.cpp               # What a material shows in them
    ${CMAKE_SOURCE_DIR}/src/gui/clipping_texts.cpp                   # What the program says of a clipping
    ${CMAKE_SOURCE_DIR}/src/gui/card_list.cpp                        # The lists of the cards
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_filter.cpp  # MaterialListFilter - the rows a list of materials lets through, sorted
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_model.cpp  # MaterialListModel - the rows of a list of materials
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel.cpp       # The list of a kind of materials
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_clippings.cpp  # The commands of the clippings
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_columns.cpp  # The columns of the table
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_commands.cpp  # The commands over the list
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_cover.cpp  # The list of the cover
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_filters.cpp  # The search and the filters
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_keys.cpp  # The keys of the list
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_layout.cpp  # The widgets of the list
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_menus.cpp  # The menu of a row
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_panel_volumes.cpp  # The volumes of a series
    ${CMAKE_SOURCE_DIR}/src/gui/panels/material_list_views.cpp  # The table, its header and the tiles of a list of materials
    ${CMAKE_SOURCE_DIR}/src/gui/panels/clipping_origin_box.cpp       # Where a clipping comes from
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board.cpp                       # What the plot board shows
    ${CMAKE_SOURCE_DIR}/src/gui/plot_board_titles.cpp                # The numbers in the titles
    ${CMAKE_SOURCE_DIR}/src/gui/plot_outline_model.cpp               # The outline of the book
    ${CMAKE_SOURCE_DIR}/src/gui/panels/plot_board_panel.cpp          # The tab of the plot board
    ${CMAKE_SOURCE_DIR}/src/gui/panels/plot_board_panel_header.cpp   # Its switches and look
    ${CMAKE_SOURCE_DIR}/src/gui/panels/plot_board_panel_commands.cpp # The bar of its commands
    ${CMAKE_SOURCE_DIR}/src/gui/panels/plot_board_panel_chronology.cpp # Its chronology
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/plot_board_view.cpp          # The cards of the texts
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/plot_board_view_input.cpp    # Its keys and the mouse
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/plot_board_view_layout.cpp   # Where the cards are
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/plot_board_view_paint.cpp    # The cards painted
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/plot_card_editor.cpp         # A card edited (F2)
    ${CMAKE_SOURCE_DIR}/src/gui/version_texts.cpp                    # What the program says of a version
    ${CMAKE_SOURCE_DIR}/src/gui/versions_coordinator.cpp             # Save Version and Version History
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/version_name_dialog.cpp      # The description of a version
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/element_choice_dialog.cpp    # Choose an element of the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/quick_insert_item_dialog.cpp  # A fragment or a character of quick insert
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/name_dialog.cpp              # A name of the book dictionary
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/rule_dialog.cpp              # A spelling rule of the book dictionary
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/name_forms_table.cpp         # The forms of a name
    ${CMAKE_SOURCE_DIR}/src/gui/panels/book_dictionary_panel.cpp     # The book dictionary on a tab
    ${CMAKE_SOURCE_DIR}/src/gui/book_dictionary_coordinator.cpp      # The book dictionary and its windows
    ${CMAKE_SOURCE_DIR}/src/gui/card_names_coordinator.cpp          # The names of the cards in the dictionary
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/card_name_box.cpp            # The declension of the name of a card
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/deadline_dialog.cpp          # A deadline of the book
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/text_plan_dialog.cpp         # The schedule of a text
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/spread_plan_dialog.cpp       # The writing of many texts planned
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_quote_dialog.cpp         # A quote from a selection of a PDF
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/source_lookup_dialog.cpp     # From the Web by ISBN or DOI...
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/challenge_dialog.cpp         # Add Challenge
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/session_summary_dialog.cpp   # The summary of the session
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/version_history_dialog.cpp   # The versions of a text
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/clipping_dialogs.cpp   # The windows of the clippings
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/new_item_dialog.cpp          # New Book dialog: the folder of the book
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/sections_field.cpp           # Fields of the sections of a book
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/kind_palette.cpp             # Kinds of elements of all book types
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/user_project_dialog.cpp      # The kinds of a user project
    ${CMAKE_SOURCE_DIR}/src/gui/widgets/folder_field.cpp             # Field of a folder of the program
    ${CMAKE_SOURCE_DIR}/src/gui/dialogs/item_templates.cpp           # Templates of the New Book dialog
    ${CMAKE_SOURCE_DIR}/src/gui/icon_registrar.cpp          # Icons of the application's commands
    ${CMAKE_SOURCE_DIR}/src/gui/kalahari_style.cpp          # The program's style: grey menu items take the mouse
    ${CMAKE_SOURCE_DIR}/src/core/icon_registry.cpp         # IconRegistry for ArtProvider
    ${CMAKE_SOURCE_DIR}/src/core/theme.cpp                 # Theme for ArtProvider
    ${CMAKE_SOURCE_DIR}/src/core/theme_manager.cpp         # ThemeManager for ArtProvider
    ${CMAKE_SOURCE_DIR}/src/core/resource_paths.cpp        # ResourcePaths for ThemeManager/IconRegistry
    ${CMAKE_SOURCE_DIR}/src/gui/widget_wheel.cpp            # The mouse wheel changes only the field with the focus
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_handler.cpp     # Phase 4.13-4.16: Clipboard
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_html_notes.cpp  # Clipboard: marks of HTML of other programs, notes of Word and LibreOffice
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_kml_html.cpp  # Clipboard: the HTML of KML for other programs
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_kml_text.cpp  # Clipboard: the plain text of KML, the marks of list items, fields and notes
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_paste.cpp  # Clipboard: the content for a paste (KML, HTML, text) and where it comes from
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_pasted_kml.cpp  # Clipboard: KML of pasted HTML (paragraphs, lines, page breaks, tables)
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_pasted_lists.cpp  # Clipboard: the lists of pasted HTML and Word list items
    ${CMAKE_SOURCE_DIR}/src/editor/clipboard_pasted_text.cpp  # Clipboard: the text and formats of a pasted paragraph
    ${CMAKE_SOURCE_DIR}/src/editor/editor_appearance.cpp    # Phase 5: Editor appearance
    ${CMAKE_SOURCE_DIR}/src/editor/book_export.cpp          # Export of a book: the texts read as the editor reads them
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer.cpp          # Export of a book to a Word document (DOCX)
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_formats.cpp  # DOCX export: the values of WordprocessingML, the properties of runs and paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_styles.cpp  # DOCX export: the book's styles with Word's ids and names, Word's own styles
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_lists.cpp  # DOCX export: the lists, the look of their levels, their numbers
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_paragraphs.cpp  # DOCX export: the paragraphs, their properties, runs, links and fields, the objects of the text
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_tables.cpp  # DOCX export: the tables, their rows and cells
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_images.cpp  # DOCX export: the images as media of the package, in their lines or anchored
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_notes.cpp  # DOCX export: the footnotes and endnotes
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_comments.cpp  # DOCX export: the annotations as comments
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_sections.cpp  # DOCX export: the sections, their pages, running heads and footer
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_contents.cpp  # DOCX export: the table of contents, the list of figures, their bookmarks
    ${CMAKE_SOURCE_DIR}/src/editor/docx_writer_package.cpp  # DOCX export: the relationships, settings, content types, properties and files of the package
    ${CMAKE_SOURCE_DIR}/src/editor/markdown_writer.cpp      # Export of a book to Markdown (GitHub Flavored)
    ${CMAKE_SOURCE_DIR}/src/editor/markdown_images.cpp      # Export to Markdown: the images, referenced or copied
    ${CMAKE_SOURCE_DIR}/src/editor/markdown_text.cpp        # Export to Markdown: the text escaped, links and anchors
    ${CMAKE_SOURCE_DIR}/src/editor/book_import.cpp          # Import of a file into a book: texts, parts, kinds, styles
    ${CMAKE_SOURCE_DIR}/src/editor/book_import_kml.cpp      # Import of a file into a book: the KML of a text
    ${CMAKE_SOURCE_DIR}/src/editor/book_import_cleanups.cpp  # Import of a file into a book: cleanups of its paragraphs
    ${CMAKE_SOURCE_DIR}/src/editor/book_import_kml_formats.cpp  # Import of a file into a book: its formats in KML
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader.cpp          # Import of a Word document (DOCX)
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_package.cpp  # DOCX import: the package, the elements of its parts, relationships, properties
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_formats.cpp  # DOCX import: the formatting of paragraphs and runs
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_styles.cpp  # DOCX import: the paragraph and character styles
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_lists.cpp  # DOCX import: the lists, their levels, numbers and bullets
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_notes.cpp  # DOCX import: the parts of the notes, the comments with their replies
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_paragraphs.cpp  # DOCX import: the properties of paragraphs, their blocks and page breaks
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_fields.cpp  # DOCX import: the fields, what each becomes, the fields open
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_runs.cpp  # DOCX import: the runs of paragraphs, their links, changes and comments
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_images.cpp  # DOCX import: the images of drawings and VML pictures, shapes, text boxes
    ${CMAKE_SOURCE_DIR}/src/editor/docx_reader_tables.cpp  # DOCX import: the tables, their rows, cells and merges
    ${CMAKE_SOURCE_DIR}/src/editor/markdown_reader.cpp      # Import of Markdown
    ${CMAKE_SOURCE_DIR}/src/editor/markdown_marks.cpp       # Import of Markdown: what Qt does not read, marked before it
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader.cpp           # Import of RTF (Scrivener, Word, TextEdit)
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_controls.cpp  # RTF import: the control words and symbols
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_formatting.cpp  # RTF import: the words of the characters, paragraphs, fonts and colors
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_text.cpp  # RTF import: the text in the code pages of its fonts
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_paragraphs.cpp  # RTF import: the paragraphs, lists, page breaks and sections
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_tables.cpp  # RTF import: the tables, their rows and cells
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_notes.cpp  # RTF import: the notes, annotations and fields
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_pictures.cpp  # RTF import: the pictures and the attachments of TextEdit
    ${CMAKE_SOURCE_DIR}/src/editor/rtf_reader_styles.cpp  # RTF import: the stylesheet and the formatting of the styles
    ${CMAKE_SOURCE_DIR}/src/editor/scrivener_reader.cpp     # Import of a project of Scrivener
    ${CMAKE_SOURCE_DIR}/src/editor/text_reader.cpp          # Import of plain text: encodings, paragraphs, titles
    ${CMAKE_SOURCE_DIR}/src/editor/book_pages.cpp           # The pages of a book as the page view shows them (PDF, printer)
    ${CMAKE_SOURCE_DIR}/src/editor/book_pages_items.cpp     # The pages of a book: the documents of the items, their headings
    ${CMAKE_SOURCE_DIR}/src/editor/book_pages_places.cpp    # The pages of a book: where the headings, images, links are
    ${CMAKE_SOURCE_DIR}/src/editor/spread_look.cpp          # How a spread lies on its two pages and how they are drawn
    ${CMAKE_SOURCE_DIR}/src/editor/book_print.cpp           # The print of a book: the pages on the sheets
    ${CMAKE_SOURCE_DIR}/src/editor/pdf_writer.cpp           # Export of a book to a PDF document
    ${CMAKE_SOURCE_DIR}/src/editor/epub_writer.cpp          # Export of a book to an EPUB 3 e-book
    ${CMAKE_SOURCE_DIR}/src/editor/epub_writer_look.cpp  # EPUB: the styles of the book as CSS, the font of the text in its files
    ${CMAKE_SOURCE_DIR}/src/editor/epub_writer_package.cpp  # EPUB: the tables of contents, the cover, the package and the archive's files
    ${CMAKE_SOURCE_DIR}/src/editor/epub_writer_text.cpp  # EPUB: the paragraphs of the texts as XHTML, and their notes
    ${CMAKE_SOURCE_DIR}/src/editor/statistics_collector.cpp   # Phase 6/Task 7.17: Statistics
    ${CMAKE_SOURCE_DIR}/src/editor/word_repetitions.cpp        # The repetitions of words
    ${CMAKE_SOURCE_DIR}/src/editor/quick_insert.cpp            # Quick insert: the items
    ${CMAKE_SOURCE_DIR}/src/editor/quick_insert_controller.cpp # Quick insert: the list at the cursor
    ${CMAKE_SOURCE_DIR}/src/editor/spell_check_service.cpp     # Phase 6.4-6.9: Spell check service
    ${CMAKE_SOURCE_DIR}/src/editor/spell_check_dictionaries.cpp  # Spell check: the dictionary files and the one in use
    ${CMAKE_SOURCE_DIR}/src/editor/spell_check_suggestions.cpp  # Spell check: the suggestions for a wrong word
    ${CMAKE_SOURCE_DIR}/src/editor/spell_check_user_dictionary.cpp  # Spell check: the user dictionary and ignored words
    ${CMAKE_SOURCE_DIR}/src/editor/grammar_check_service.cpp  # Phase 6.14-6.17: Grammar check service
    ${CMAKE_SOURCE_DIR}/src/editor/tag_detector.cpp           # Task 7.10: TODO and other tags
    # MOC headers for Q_OBJECT classes
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/book_editor.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/statistics_collector.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/quick_insert_controller.h  # QuickInsertList, QuickInsertController with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/spell_check_service.h  # SpellCheckService with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/grammar_check_service.h  # GrammarCheckService with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/tag_detector.h  # TagDetector with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/viewport_manager.h  # ViewportManager with Q_OBJECT (OpenSpec #00043)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/search_engine.h   # SearchEngine with Q_OBJECT (OpenSpec #00044 Task 9.4)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/style_resolver.h  # Sub-Project C WS4.4: StyleResolver with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/kalahari_text_document_layout.h  # KalahariTextDocumentLayout with Q_OBJECT (OpenSpec #00043 Phase 11.11)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/editor_render_pipeline.h  # EditorRenderPipeline with Q_OBJECT (OpenSpec #00043 Phase 12.1)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/find_replace_bar.h  # FindReplaceBar with Q_OBJECT (OpenSpec #00044 Task 9.6)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings_dialog.h  # SettingsDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_search.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_pages.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/grammar_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/shortcuts_page.h  # ShortcutsPage with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/stats_pages.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/color_config_widget.h  # ColorConfigWidget with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/length_spin_box.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/line_width_box.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/color_menu.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/list_sets_menu.h  # ListSetsMenu with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/shortcut_recorder.h  # ShortcutRecorder with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widget_keys.h  # WidgetKeys with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/navigator_panel.h  # NavigatorPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/recent_books_menu.h  # RecentBooksMenu with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/program_instance.h  # ProgramInstance with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/navigator_coordinator.h  # NavigatorCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/properties_panel.h  # PropertiesPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/plot_fields_box.h  # PlotFieldsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/book_fields_box.h  # BookFieldsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/footnotes_panel.h  # FootnotesPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/footnotes_panel_coordinator.h  # FootnotesPanelCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/figures_panel.h  # FiguresPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/figures_panel_coordinator.h  # FiguresPanelCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/paragraph_panel.h  # ParagraphPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/editor_panel.h  # EditorPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/spelling_coordinator.h  # SpellingCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/grammar_coordinator.h  # GrammarCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/spelling_panel_coordinator.h  # SpellingPanelCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/repetitions_coordinator.h  # RepetitionsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/language_tool_server.h  # LanguageToolServer with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/grammar_setup.h  # GrammarSetup with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotation_card.h  # AnnotationCard with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotation_frame.h  # AnnotationFrame with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/note_frame.h  # NoteFrame with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_frame.h  # WritingFrame with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotations_panel.h  # AnnotationsPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_issue_list.h  # SpellingIssueList with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_issue_card.h  # SpellingIssueCard with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_panel.h  # SpellingPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/repetitions_panel.h  # RepetitionsPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_stats_panel.h  # WritingStatsPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_goals_tab.h  # WritingGoalsTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_awards_tab.h  # WritingAwardsTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_schedule_tab.h  # WritingScheduleTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/annotations_coordinator.h  # AnnotationsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/paragraph_marks_coordinator.h  # ParagraphMarksCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_stats_coordinator.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_awards_tracker.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_stats_model.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/material_list_coordinator.h  # MaterialListCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plot_board_coordinator.h  # PlotBoardCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plan_chronology.h  # PlanChronology with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plot_outline_model.h  # PlotOutlineModel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/edit_coordinator.h  # EditCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/auto_correct_coordinator.h  # AutoCorrectCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/special_character_coordinator.h  # SpecialCharacterCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/toolbar_keys.h  # ToolbarKeys with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dock_coordinator.h  # DockCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panel_tabs.h  # PanelTabs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/panel_tab_bar.h  # PanelTabBar with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/central_tabs.h  # CentralTabs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/document_coordinator.h  # DocumentCoordinator, Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/document_windows.h  # DocumentWindows, Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/detached_window.h  # DetachedWindow, Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/main_window.h  # MainWindow with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings_coordinator.h  # SettingsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/diagnostic_controller.h  # DiagnosticController with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/editor_benchmark.h  # EditorBenchmark with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/dashboard_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/loading_overlay.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/log_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/search_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/assistant_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/notifications_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/info_bar.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/notifications.h  # NotificationCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/cover_plan.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/publishing_set_view.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/standalone_info_bar.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/tool_button_columns.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/fitting_scroll_area.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/collapsible_section.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/log_panel_sink.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_statistics.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_writing.h  # StatusBarWriting with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/writing_stats_bar.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/schedule_view.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/toolbar_manager_dialog.h  # ToolbarManagerDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/kalahari_dialog.h  # KalahariDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/about_dialog.h  # AboutDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/icon_downloader_dialog.h  # IconDownloaderDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/utils/icon_downloader.h  # IconDownloader with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/message_dialog.h  # MessageDialog, TextInputDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/notification_dialog.h  # NotificationDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/open_book_dialog.h  # OpenBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/grammar_setup_dialog.h  # GrammarSetupDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/progress_dialog.h  # ProgressDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/color_dialog.h  # ColorDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/element_place_picker.h  # ElementPlacePicker with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/add_to_book_dialog.h  # AddToBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/new_file_dialog.h  # NewFileDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/new_volume_dialog.h  # NewVolumeDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/take_out_volume_dialog.h  # Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/join_book_dialog.h  # Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/publishing_choice.h  # PublishingChoice with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/publishing_template_editor.h  # PublishingTemplateEditor with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/publishing_card_panel.h  # PublishingCardPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/series_page.h  # SeriesPage with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/publishing_text_box.h  # PublishingTextBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/length_meter.h  # LengthMeter with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/move_element_dialog.h  # MoveElementDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/delete_dialogs.h  # Delete dialogs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/archive_dialogs.h  # Archive dialogs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/book_output_dialog.h  # BookOutputDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/print_book_dialog.h  # PrintBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/export_book_dialog.h  # ExportBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/import_book_dialog.h  # ImportBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/file_preview_dialog.h  # FilePreviewDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/flow_layout.h  # FlowLayout with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/rename_element_dialog.h  # RenameElementDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/special_character_dialog.h  # SpecialCharacterDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/list_dialogs.h  # the list windows with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/font_dialog.h  # Format > Font... with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/paragraph_dialog.h  # Format > Paragraph... with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/hyperlink_dialog.h  # Insert > Link... with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/insert_table_dialog.h  # Insert > Table... with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/caption_dialogs.h  # The windows of captions, with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/footnote_settings_dialog.h  # Footnote Settings, with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/field_dialogs.h  # The windows of the fields, with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/edit_dialogs.h  # Paste Special... and Go To..., with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/table_dialogs.h  # The windows of the Table menu, with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/image_properties_dialog.h  # Image Properties, with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/quick_character_palette.h  # QuickCharacterPalette with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/character_dialogs.h  # CharacterShortcutDialog, ReplacementDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/link_dialog.h  # LinkDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/relation_dialog.h  # RelationDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/portrait_dialog.h  # PortraitDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/portrait_palettes_dialog.h  # With Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/paragraph_card_dialog.h  # ParagraphCardDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/card_fields_dialog.h  # CardFieldsDialog, CardFieldDialog, CardChoicesDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/material_page.h  # MaterialPage, MaterialCardPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/linked_materials_box.h  # LinkedMaterialsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/own_fields_box.h  # OwnFieldsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/relations_box.h  # RelationsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/card_chapters_box.h  # CardChaptersBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/card_page.h  # CardPage with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/cursor_card_box.h  # CursorCardBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/paragraph_cards_box.h  # ParagraphCardsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/card_panel.h  # CardPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/palette_edit.h  # PaletteEdit with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/source_boxes.h   # The groups of the card of a source with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/preview_panel.h  # PreviewPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/image_preview_panel.h  # ImagePreviewPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spread_card.h  # SpreadCard with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/material_list_panel.h  # MaterialListPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/clipping_origin_box.h  # ClippingOriginBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/plot_board_panel.h  # PlotBoardPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/plot_board_view.h  # PlotBoardView with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/plot_card_editor.h  # PlotCardEditor with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/material_downloader.h  # MaterialDownloader with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/source_lookup.h  # SourceLookup with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/version_name_dialog.h  # VersionNameDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/element_choice_dialog.h  # ElementChoiceDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/quick_insert_item_dialog.h  # QuickInsertItemDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/name_dialog.h  # NameDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/rule_dialog.h  # RuleDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/name_forms_table.h  # NameFormsTable with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/book_dictionary_panel.h  # BookDictionaryPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_dictionary_coordinator.h  # BookDictionaryCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/card_names_coordinator.h  # CardNamesCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/card_name_box.h  # CardNameBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/deadline_dialog.h  # DeadlineDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/text_plan_dialog.h  # TextPlanDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/spread_plan_dialog.h  # SpreadPlanDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/new_quote_dialog.h  # NewQuoteDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/source_lookup_dialog.h  # SourceLookupDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/challenge_dialog.h  # ChallengeDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/session_summary_dialog.h  # SessionSummaryDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/version_history_dialog.h  # VersionHistoryDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/clipping_dialogs.h  # The windows of the clippings with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/versions_coordinator.h  # VersionsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/style_coordinator.h  # StyleCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/caption_coordinator.h  # CaptionCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_export_coordinator.h  # BookExportCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_page_numbers.h  # BookPageNumbers with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plugin_coordinator.h  # PluginCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_import_coordinator.h  # BookImportCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/footnote_coordinator.h  # FootnoteCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/image_filter_coordinator.h  # ImageFilterCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_search_coordinator.h  # BookSearchCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/chapter_break_coordinator.h  # ChapterBreakCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/clippings_coordinator.h  # ClippingsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/cards_in_text_coordinator.h  # CardsInTextCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/field_coordinator.h  # FieldCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/go_to_coordinator.h  # GoToCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/style_dialog.h  # StyleDialog, StylePreview with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/manage_styles_dialog.h  # ManageStylesDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/new_item_dialog.h  # NewItemDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/sections_field.h  # SectionsComboBox, SectionNamesEdit with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/kind_palette.h  # KindPalette with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/user_project_dialog.h  # UserProjectDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/folder_field.h  # FolderField with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/utils/distraction_free_layout.h  # DistractionFreeLayout with Q_OBJECT
    # GUI dependency headers for MOC
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/art_provider.h    # ArtProvider with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/command_registry.h # Sub-Project C WS4.1: CommandRegistry with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/kalahari_style.h   # KalahariStyle with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/icon_registry.h   # IconRegistry with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/theme_manager.h   # ThemeManager with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/project_manager.h # ProjectManager with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/recent_books_manager.h
    # GUI source files removed (wxWidgets → Qt6 migration in progress)
    # More test files will be added as we implement features
)

# The preview of PDF files and its tests: only with PDFium (cmake/Pdfium.cmake)
if(KALAHARI_PDF_AVAILABLE)
    list(APPEND TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/gui/pdf_document.cpp             # A PDF file read by PDFium
        ${CMAKE_SOURCE_DIR}/src/gui/pdf_models.cpp               # Its search and contents
        ${CMAKE_SOURCE_DIR}/src/gui/panels/pdf_preview_panel.cpp  # A PDF on a tab
        ${CMAKE_SOURCE_DIR}/src/gui/panels/pdf_preview_parts.cpp  # Its bars and side panel
        ${CMAKE_SOURCE_DIR}/src/gui/panels/pdf_preview_highlights.cpp  # Its highlights
        ${CMAKE_SOURCE_DIR}/src/gui/panels/pdf_pages_view.cpp     # The pages of a PDF
        ${CMAKE_SOURCE_DIR}/src/gui/panels/pdf_pages_layout.cpp   # Their rows and zoom
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/pdf_preview_panel.h  # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/pdf_pages_view.h     # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/pdf_document.h              # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/pdf_models.h                # with Q_OBJECT
        gui/test_pdf_document.cpp  # A PDF file read by PDFium: pages, text, data, contents
        test_support/program/pdf_file.cpp  # A PDF file as a reader of PDF shows it
        program/test_pdf_export.cpp  # The writer's book goes to a PDF file as the window sets it
        gui/test_pdf_preview.cpp  # The preview of a PDF: pages, side panel, search, selection
    )
endif()

# The modules of the Workshop's tools, with their own tests
include(${CMAKE_SOURCE_DIR}/src/mindmap/module.cmake)
include(${CMAKE_SOURCE_DIR}/src/timeline/module.cmake)
list(APPEND TEST_SOURCES
    ${KALAHARI_MINDMAP_SOURCES} ${KALAHARI_MINDMAP_GUI_SOURCES}
    ${KALAHARI_TIMELINE_SOURCES} ${KALAHARI_TIMELINE_GUI_SOURCES}
    mindmap/test_mind_map.cpp     # Mind maps: the tree and its changes, file, outlines, layouts
    mindmap/test_mind_map_editor.cpp  # Mind maps: Undo, the drawing, the keys, the module
    mindmap/test_mind_map_relations.cpp  # Mind maps of relations: cards, generations, offer
    mindmap/test_mind_map_card_dialogs.cpp  # Mind maps: a new relation map, its offer, a card node
    mindmap/test_mind_map_view_menus.cpp  # Mind maps: the menus, the line under, the keys, the mouse
    mindmap/test_mind_map_book.cpp  # Mind maps of a book: cards, texts, scenes, threads, relations
    timeline/test_plan_chronology.cpp  # The chronology of the Book Plan: columns, flashbacks
    timeline/test_plan_chronology_view.cpp  # The chronology on its own: cards, keys, commands, windows
    timeline/test_story_time.cpp  # The time of the story: dates and days read and written
    timeline/test_timeline.cpp    # Timelines: events, order, file, and the axis with its gaps
    timeline/test_timeline_editor.cpp  # Timelines: Undo, the axis, the list, the book, the module
)

# Create test executable
add_executable(kalahari-tests ${TEST_SOURCES})

# The program of the files of Kalahari, as in the program (src/CMakeLists.txt)
if(WIN32)
    target_link_libraries(kalahari-tests PRIVATE shlwapi)
elseif(APPLE)
    set(_kalahari_mac_associations "${CMAKE_SOURCE_DIR}/src/gui/utils/file_associations_mac.mm")
    target_sources(kalahari-tests PRIVATE "${_kalahari_mac_associations}")
    set_source_files_properties("${_kalahari_mac_associations}" PROPERTIES
                                SKIP_PRECOMPILE_HEADERS ON)
    target_link_libraries(kalahari-tests PRIVATE
        "-framework AppKit" "-framework UniformTypeIdentifiers")
endif()

# Target properties
set_target_properties(kalahari-tests PROPERTIES
    OUTPUT_NAME "kalahari-tests"
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Include directories
target_include_directories(kalahari-tests PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include  # kalahari_tests/: the tests' shared headers
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Source tree, for tests that read files of the repository (the example project)
target_compile_definitions(kalahari-tests PRIVATE
    KALAHARI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

# The Polish translation, under :/i18n as in the program, for the tests of the menus in Polish
qt_add_lrelease(kalahari-tests
    TS_FILES ${CMAKE_SOURCE_DIR}/translations/kalahari_pl.ts
    QM_FILES_OUTPUT_VARIABLE KALAHARI_TEST_QM_FILES
)
qt_add_resources(kalahari-tests "kalahari_test_translations"
    PREFIX "/i18n"
    BASE ${CMAKE_CURRENT_BINARY_DIR}
    FILES ${KALAHARI_TEST_QM_FILES}
)

# The text of the licence for the License tab of About, as in the program (src/CMakeLists.txt)
qt_add_resources(kalahari-tests "kalahari_test_licenses"
    PREFIX "/licenses"
    BASE ${CMAKE_SOURCE_DIR}
    FILES ${CMAKE_SOURCE_DIR}/LICENSE
)

# The logo of the authors for the About tab, as in the program (src/CMakeLists.txt)
qt_add_resources(kalahari-tests "kalahari_test_company_logo"
    PREFIX "/images"
    BASE ${CMAKE_SOURCE_DIR}/resources/images
    FILES
        ${CMAKE_SOURCE_DIR}/resources/images/bwdsp_logo_black.png
        ${CMAKE_SOURCE_DIR}/resources/images/bwdsp_logo_white.png
)

# Link libraries
target_link_libraries(kalahari-tests PRIVATE
    Catch2::Catch2  # Changed from Catch2WithMain - we have custom main()
    kalahari_build_info  # What the program is built from (kalahari/build_info.h)
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::Network
    Qt6::Xml
    Qt6::Sql        # OpenSpec #00041: SQLite Project Database
    Qt6::Svg        # For IconRegistry (QSvgRenderer) used by ArtProvider
    Qt6::SvgWidgets # For the preview of the Icon Downloader
    Qt6::PrintSupport  # The print of the book
    Qt6::Test       # The keys of the tests of the whole program
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    libzip::zip
    Python3::Python
    pybind11::embed
    ${CMAKE_DL_LIBS}  # dladdr (Python home detection on Linux)
    OpenSSL::SSL      # OpenSpec #00038: Ed25519 signature verification
    OpenSSL::Crypto   # OpenSpec #00038: SHA256 hashing
    ${HUNSPELL_LIBRARIES}  # OpenSpec #00042: Spell check service with Hunspell
    # bwx_gui removed - wxWidgets library no longer used (Qt6 migration)
)

# macOS: the test program carries the static Python of vcpkg itself, and the modules of C of
# that Python (lib-dynload) look its C API up in the process (flat namespace). Without
# -export_dynamic the linker does not keep those symbols of the program for them ("symbol not
# found in flat namespace"); CPython links its own program on macOS with it. The program
# itself has Python in libkalahari_core.dylib, whose symbols a library exports.
# Not in Debug: its Python is a debug build (vcpkg --with-pydebug), which also loads the
# modules of a release Python and crashed on them (SIGSEGV); without the symbols they fail to
# load with an ImportError, as the debug Python on Windows does (test_installation.cpp)
if(APPLE)
    target_link_options(kalahari-tests PRIVATE "$<$<NOT:$<CONFIG:Debug>>:LINKER:-export_dynamic>")
endif()

# OpenSpec #00042: Hunspell include/library paths for spell check service
target_include_directories(kalahari-tests PRIVATE ${HUNSPELL_INCLUDE_DIRS})
target_link_directories(kalahari-tests PRIVATE ${HUNSPELL_LIBRARY_DIRS})

# Windows: the settings of the driver of the printer go to the print engine of Qt (its
# private API) and come from the driver itself (src/gui/printer_driver.cpp)
if(WIN32)
    target_link_libraries(kalahari-tests PRIVATE Qt6::PrintSupportPrivate winspool)
endif()

# The preview of PDF files (PDFium)
if(KALAHARI_PDF_AVAILABLE)
    target_link_libraries(kalahari-tests PRIVATE PDFium::pdfium)
    target_compile_definitions(kalahari-tests PRIVATE KALAHARI_HAS_PDF)
    if(WIN32)
        # One release build of pdfium.dll serves every configuration (src/CMakeLists.txt)
        add_custom_command(TARGET kalahari-tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:PDFium::pdfium>" "$<TARGET_FILE_DIR:kalahari-tests>/"
            COMMENT "Copying pdfium.dll to the tests' directory"
        )
    endif()
endif()

# Windows: Workaround for Catch2d.lib link errors with VS 2022/2026
# Root cause: vcpkg Catch2 built with incompatible CRT, missing __std_find_* symbols
# Solution: Provide fallback implementations in catch2_windows_compat.cpp
# (already added to TEST_SOURCES above)
if(WIN32)
    message(STATUS "Using Catch2 Windows compatibility shims for missing CRT symbols")
endif()

# Copy plugins directory to build directory for plugin loading tests
# This ensures test_plugin_loading.cpp can find hello_plugin.kplugin
add_custom_command(TARGET kalahari-tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/plugins
        ${CMAKE_BINARY_DIR}/plugins
    COMMENT "Copying plugins/ to build directory for tests"
)

# OpenSpec #00041: Copy Qt SQL drivers for database tests, and the platforms of Qt: the tests
# run on its offscreen platform (test_main.cpp), also when only the tests are built
if(WIN32)
    add_custom_command(TARGET kalahari-tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/sqldrivers"
            "$<TARGET_FILE_DIR:kalahari-tests>/sqldrivers"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/platforms"
            "$<TARGET_FILE_DIR:kalahari-tests>/platforms"
        COMMENT "Copying Qt SQL drivers and platforms for tests"
    )
endif()

# A stand-in for Java running the LanguageTool server, which the grammar tests start in its
# place (next to kalahari-tests, built with it)
add_executable(kalahari-fake-java test_support/fake_java.cpp)
set_target_properties(kalahari-fake-java PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
target_link_libraries(kalahari-fake-java PRIVATE Qt6::Core Qt6::Network)
add_dependencies(kalahari-tests kalahari-fake-java)

# Register every Catch2 test case as a separate CTest test.
# PRE_TEST discovery runs the binary at ctest time, not at build time, so the
# build does not depend on runtime DLLs (Qt, Python) being on PATH.
include(Catch)
catch_discover_tests(kalahari-tests
    TEST_SPEC "~[clipboard]"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    DISCOVERY_MODE PRE_TEST
)

# Test cases tagged [clipboard] use the system clipboard. On Windows and macOS there is one
# for the whole computer, so two of them in parallel (ctest --parallel) would change each
# other's clipboard: they run one at a time.
catch_discover_tests(kalahari-tests
    TEST_SPEC "[clipboard]"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    DISCOVERY_MODE PRE_TEST
    PROPERTIES RESOURCE_LOCK clipboard
)

# Process exit with a plugin still loaded, PluginManager created before the
# Python interpreter: its Python objects must not be released after
# py::finalize_interpreter(). The seed fixes an order that crashed before.
add_test(NAME plugin_manager.exit_after_python_finalize
    COMMAND kalahari-tests
        "Python interop: PluginManager accessible from C++,Plugin Manager - Loading"
        --order rand --rng-seed 1
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

# Python binding tests: plain scripts that exit with a non-zero code on failure.
# They import the kalahari_api module copied to bin/ by src/bindings.
# Registered only with system packages (Linux CI): vcpkg's Python is a static
# library, so the extension module carries its own interpreter (and Qt) copy and
# aborts when loaded into a separate python process.
if(USE_SYSTEM_PACKAGES)
    foreach(_script test_python_bindings test_event_bus)
        add_test(NAME python.${_script}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${_script}.py
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        )
        set_tests_properties(python.${_script} PROPERTIES
            ENVIRONMENT "PYTHONPATH=${CMAKE_BINARY_DIR}/bin"
        )
    endforeach()
endif()

# The version of the program and the cut of the CHANGELOG (scripts/release.py), on every
# system: the script's own tests, and the five files of the version naming the same one
add_test(NAME scripts.release
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_release.py
)
add_test(NAME scripts.release_check
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/release.py check
)
# The packages of the program (scripts/package.py): its lists, folders and checks, and the
# files of the packages agreeing with each other; the CI makes the packages themselves
add_test(NAME scripts.package
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_package.py
)
# The quality gate (scripts/quality_gate.py, docs/QUALITY_GATE.md): its rules, ratchet and
# reports; the parts that measure code are skipped where lizard is not installed
add_test(NAME scripts.quality_gate
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_quality_gate.py
)

message(STATUS "Configured test target: kalahari-tests")
