# Kalahari Core Library (shared with Python bindings)

# Core library source files
set(KALAHARI_CORE_SOURCES
    core/logger.cpp
    core/settings_manager.cpp
    core/settings_schema.cpp         # Default values of all settings
    # OpenSpec #00042: Custom Text Editor
    editor/editor_types.cpp
    editor/kml_serializer.cpp  # Phase 11.2: QTextDocument to KML serializer
    editor/kml_list_elements.cpp  # The list elements open while KML is written (the serializer, pasted HTML)
    editor/tab_guides.cpp      # The tab guides of a text: lines down its pages a Tab aligns to
    editor/kml_format_registry.cpp  # OpenSpec #00043: Shared KML format registry
    editor/annotation.cpp  # Comments, TODOs and notes anchored to the text
    editor/text_link.cpp   # Links in the text: the address on its characters
    editor/text_highlight.cpp   # The wave under a word with an issue
    editor/paragraph_styles.cpp  # Paragraph styles of a book, editing around the objects of its text
    editor/text_objects.cpp      # The objects of a text: characters, KML elements, scene attributes
    editor/paragraph_format.cpp  # A paragraph's own formatting: indents, spacing, breaks
    editor/character_format.cpp  # The character formatting of Format > Font, Change Case
    editor/text_lists.cpp        # Bulleted and numbered lists
    editor/text_tables.cpp       # Tables: a table of the document, its cells of paragraphs
    editor/text_tables_kml.cpp   # Tables: their properties in KML
    editor/text_images.cpp       # Images: a picture that is a character of its line
    editor/text_images_kml.cpp   # Images: their properties in KML
    editor/text_images_drawing.cpp # Images: their pictures as they show and their frames drawn
    editor/text_captions.cpp     # Numbered captions, cross-references and the list of figures
    editor/text_caption_numbers.cpp  # Caption numbers, field texts
    editor/text_fields.cpp       # Fields: the book's title, the page, the words, the date
    editor/text_points.cpp       # Fragments of a text for publishers linked to its points
    editor/text_footnotes.cpp    # Footnotes and endnotes: the number in the text, the note inside it
    editor/text_figures.cpp      # The images and tables of a text with their captions
    editor/image_store.cpp       # Images: the files of a book, their sizes and pictures
    editor/table_editing.cpp     # Tables: rows, columns, cells, widths, the header
    editor/table_cell_split.cpp  # Tables: a cell split into rows and columns
    editor/table_reordering.cpp  # Tables: moving and sorting rows, moving paragraphs
    editor/table_text_conversion.cpp  # Tables: text to a table and back
    editor/text_sorting.cpp      # Sorting rows and paragraphs: text, numbers, dates
    editor/kml_document_model.cpp  # KML reader (the clipboard reads the lists of KML)
    editor/kml_document_model_access.cpp       # KML reader: the paragraphs and tables it read
    editor/kml_document_model_annotations.cpp  # KML reader: the annotations of a chapter
    editor/kml_document_model_paragraphs.cpp   # KML reader: a paragraph as it is read
    editor/kml_document_model_tables.cpp       # KML reader: the tables of a chapter
    editor/kml_document_filling.cpp            # A document filled from KML as the editor reads it
    editor/clipboard_handler.cpp       # Phase 4.13-4.16: Clipboard operations
    editor/clipboard_kml_html.cpp  # Clipboard: the HTML of KML for other programs
    editor/clipboard_html_notes.cpp  # Clipboard: marks of HTML of other programs, notes of Word and LibreOffice
    editor/clipboard_kml_text.cpp  # Clipboard: the plain text of KML, the marks of list items, fields and notes
    editor/clipboard_paste.cpp  # Clipboard: the content for a paste (KML, HTML, text) and where it comes from
    editor/clipboard_pasted_kml.cpp  # Clipboard: KML of pasted HTML (paragraphs, lines, page breaks, tables)
    editor/clipboard_pasted_lists.cpp  # Clipboard: the lists of pasted HTML and Word list items
    editor/clipboard_pasted_text.cpp  # Clipboard: the text and formats of a pasted paragraph
    editor/editor_appearance.cpp       # Phase 5: Editor appearance configuration
    editor/book_export.cpp             # Export of a book: the texts read as the editor reads them
    editor/spread_look.cpp             # How a spread lies on its two pages and how they are drawn
    editor/docx_writer.cpp             # Export of a book to a Word document (DOCX)
    editor/docx_writer_formats.cpp  # DOCX export: the values of WordprocessingML, the properties of runs and paragraphs
    editor/docx_writer_styles.cpp  # DOCX export: the book's styles with Word's ids and names, Word's own styles
    editor/docx_writer_lists.cpp  # DOCX export: the lists, the look of their levels, their numbers
    editor/docx_writer_paragraphs.cpp  # DOCX export: the paragraphs, their properties, runs, links and fields, the objects of the text
    editor/docx_writer_tables.cpp  # DOCX export: the tables, their rows and cells
    editor/docx_writer_images.cpp  # DOCX export: the images as media of the package, in their lines or anchored
    editor/docx_writer_notes.cpp  # DOCX export: the footnotes and endnotes
    editor/docx_writer_comments.cpp  # DOCX export: the annotations as comments
    editor/docx_writer_sections.cpp  # DOCX export: the sections, their pages, running heads and footer
    editor/docx_writer_contents.cpp  # DOCX export: the table of contents, the list of figures, their bookmarks
    editor/docx_writer_package.cpp  # DOCX export: the relationships, settings, content types, properties and files of the package
    editor/markdown_writer.cpp         # Export of a book to Markdown (GitHub Flavored)
    editor/markdown_images.cpp         # Export to Markdown: the images, referenced or copied
    editor/markdown_text.cpp           # Export to Markdown: the text escaped, links and anchors
    editor/book_import.cpp             # Import of a file into a book: texts, parts, kinds, styles
    editor/auto_correct.cpp            # Autocorrect: the changes of the text as it is typed
    editor/auto_correct_marks.cpp      # Autocorrect: quotation marks and the characters around words
    editor/auto_correct_words.cpp      # Autocorrect: the changes of a word when what ends it is typed
    editor/auto_link.cpp               # Autocorrect: Internet addresses typed in the text become links
    editor/book_import_kml.cpp         # Import of a file into a book: the KML of a text
    editor/book_import_cleanups.cpp    # Import of a file into a book: cleanups of its paragraphs
    editor/book_import_kml_formats.cpp # Import of a file into a book: its formats in KML
    editor/docx_reader.cpp             # Import of a Word document (DOCX)
    editor/docx_reader_package.cpp  # DOCX import: the package, the elements of its parts, relationships, properties
    editor/docx_reader_formats.cpp  # DOCX import: the formatting of paragraphs and runs
    editor/docx_reader_styles.cpp  # DOCX import: the paragraph and character styles
    editor/docx_reader_lists.cpp  # DOCX import: the lists, their levels, numbers and bullets
    editor/docx_reader_notes.cpp  # DOCX import: the parts of the notes, the comments with their replies
    editor/docx_reader_paragraphs.cpp  # DOCX import: the properties of paragraphs, their blocks and page breaks
    editor/docx_reader_fields.cpp  # DOCX import: the fields, what each becomes, the fields open
    editor/docx_reader_runs.cpp  # DOCX import: the runs of paragraphs, their links, changes and comments
    editor/docx_reader_images.cpp  # DOCX import: the images of drawings and VML pictures, shapes, text boxes
    editor/docx_reader_tables.cpp  # DOCX import: the tables, their rows, cells and merges
    editor/markdown_reader.cpp         # Import of Markdown
    editor/markdown_marks.cpp          # Import of Markdown: what Qt does not read, marked before it
    editor/rtf_reader.cpp              # Import of RTF (Scrivener, Word, TextEdit)
    editor/rtf_reader_controls.cpp  # RTF import: the control words and symbols
    editor/rtf_reader_formatting.cpp  # RTF import: the words of the characters, paragraphs, fonts and colors
    editor/rtf_reader_text.cpp  # RTF import: the text in the code pages of its fonts
    editor/rtf_reader_paragraphs.cpp  # RTF import: the paragraphs, lists, page breaks and sections
    editor/rtf_reader_tables.cpp  # RTF import: the tables, their rows and cells
    editor/rtf_reader_notes.cpp  # RTF import: the notes, annotations and fields
    editor/rtf_reader_pictures.cpp  # RTF import: the pictures and the attachments of TextEdit
    editor/rtf_reader_styles.cpp  # RTF import: the stylesheet and the formatting of the styles
    editor/scrivener_reader.cpp        # Import of a project of Scrivener
    editor/text_reader.cpp             # Import of plain text: encodings, paragraphs, titles
    editor/epub_writer.cpp             # Export of a book to an EPUB 3 e-book
    editor/epub_writer_look.cpp  # EPUB: the styles of the book as CSS, the font of the text in its files
    editor/epub_writer_package.cpp  # EPUB: the tables of contents, the cover, the package and the archive's files
    editor/epub_writer_text.cpp  # EPUB: the paragraphs of the texts as XHTML, and their notes
    core/database_schema_manager.cpp
    core/project_lock.cpp
    core/backup_manager.cpp
    core/project_database.cpp
    core/python_interpreter.cpp
    core/cmd_line_parser.cpp
    core/plugin_manager.cpp
    core/plugin_manifest.cpp
    core/plugin_archive.cpp
    core/plugin_signature.cpp   # OpenSpec #00038: Plugin signature verification (Ed25519)
    core/trusted_keys.cpp       # OpenSpec #00038: Trusted publisher key management
    core/plugin_host.cpp        # What the program gives the plugins (the book, messages)
    core/plugin_api.cpp         # The kalahari_api module of the plugins (its contents)
    core/plugin_settings.cpp    # The settings plugins declare and their values
    core/python_plugin.cpp      # A Python plugin behind the extension points
    core/extension_points.cpp
    core/window_editor_provider.cpp # The editors of the window kinds that modules bring
    core/event_bus.cpp
    core/busy_pulse.cpp       # The beats of long work, for a spinner that waits for it
    core/chapter_document.cpp
    core/chapter_scenes.cpp     # The scenes of a text: what their breaks say, moved, added, deleted
    core/chapter_versions.cpp   # Versions of the texts of the chapter files
    core/text_diff.cpp          # Differences between two texts, word by word
    core/access_keys.cpp        # The access keys of menu texts, a key of its own for each item
    core/text_statistics.cpp    # Word/character counting shared by the whole application
    core/writing_activity.cpp   # The record of writing in 5-minute slots, and its recorder
    core/writing_statistics.cpp # The statistics of writing: writing days, days in a row, hours
    core/writing_goals.cpp      # The goals of a book, its deadlines and their reckoning
    core/writing_plan.cpp       # The schedule of a book: when its texts are written and revised
    core/writing_awards.cpp     # The badges of writing and the writer's challenges
    core/writing_journal.cpp    # The record of writing in a database; the writer's journal
    core/text_file.cpp          # Plain text files in their own encoding and line ends
    core/standalone_file.cpp    # Chapters and text files opened outside a book project
    core/file_trash.cpp         # Files to the Trash of the system
    core/book_type_package.cpp  # Book type packages: kinds, structure and styles as data
    core/roman_numerals.cpp     # Numbers written in Roman numerals, and read back
    core/package_json.cpp       # The parts of booktype.json that its readers share
    core/card_package.cpp       # The fields of the kinds of cards and the relations of a package
    core/kind_package.cpp       # A kind of elements of a package: its form, names, places, title
    core/style_package.cpp      # The styles of a package: its styles file and their properties
    core/card_field_set.cpp     # The fields of the cards as a book has them
    core/card_names.cpp         # The names of the cards in the book's dictionary
    core/card_name_index.cpp    # Which card a name at a place of a text is
    core/book_type_registry.cpp # Book type packages loaded from folders
    core/kind_words.cpp         # Forms of the names of kinds in the program's sentences
    core/affix_expander.cpp     # The forms a Hunspell dictionary gives its words
    core/name_declension.cpp    # The forms of names in the grammatical cases
    core/name_declension_polish.cpp # The Polish models of declension
    core/book_dictionary.cpp    # The dictionary of a book: names, rules of spelling, words
    core/book_dictionary_rules.cpp # Its words of a text, the places against its rules
    core/book_dictionary_file.cpp  # Its file
    core/material_kinds.cpp     # The kinds of materials, and the kind a file or an address gives
    core/cover_material.cpp     # The materials of the cover: parts, places, states and lengths
    core/spread.cpp             # A spread: one picture over a left and a right page
    core/publishing_texts.cpp   # The texts for publishers: data, templates, lengths, the set
    core/publishing_texts_templates.cpp # Their templates: of the packages and the writer's own
    core/volume_materials.cpp   # The cover and the texts for publishers of each volume
    core/card_data.cpp          # The cards of the Workshop: the values of their fields, colors
    core/source_description.cpp # The bibliographic description of a source, its bookmarks
    core/bibliography.cpp       # The entries of a bibliography and the references in the text
    core/bibliography_records.cpp  # The descriptions pasted as BibTeX and RIS
    core/source_catalogs.cpp    # The catalogs on the web of an ISBN and a DOI, their answers
    core/link_roles.cpp         # The roles of links, and the paragraph a link names
    core/book_project.cpp       # Book project: the parts of its books, its elements and where they are
    core/book_project_kinds.cpp # Book project: the kinds of its elements and the places they allow
    core/book_project_reading.cpp # Book project: reading its .klh file
    core/book_project_reading_elements.cpp # Book project: reading the elements of its .klh file
    core/book_project_writing.cpp # Book project: writing its .klh file
    core/element_tree.cpp       # The elements of a list together with the elements inside them
    core/clipping.cpp           # Clippings: their titles and the places they were cut from
    core/old_book_conversion.cpp # Books of the first .klh format, converted to this version
    core/unicode_paths.cpp      # Paths with any characters, as UTF-8 text, and their ZIP archives
    core/utils/svg_converter.cpp
    core/theme.cpp
    # NOTE: icon_downloader.cpp, theme_manager.cpp, icon_registry.cpp moved to kalahari executable
    # (avoid Q_OBJECT DLL export issues with MOC-generated symbols)
)

# Create core library as SHARED for Python module compatibility
# SHARED library ensures Python module can link correctly across all platforms
add_library(kalahari_core SHARED ${KALAHARI_CORE_SOURCES})

# Precompiled headers — activate the function defined in cmake/PrecompiledHeaders.cmake.
# Covers stdlib + spdlog + nlohmann_json. Qt6 headers are intentionally left out of the
# PCH set in Sub-Project D1 (they carry higher risk of MOC macro collisions and will be
# tuned in a later phase). Guarded with if(COMMAND ...) so the build still works if
# PrecompiledHeaders.cmake is ever removed or renamed.
if(COMMAND kalahari_add_pch)
    kalahari_add_pch(kalahari_core)
endif()

# Core library properties
set_target_properties(kalahari_core PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    WINDOWS_EXPORT_ALL_SYMBOLS TRUE
)

# MSVC Release: Disable LTCG (Link-Time Code Generation) to avoid corrupted .obj files
# Issue: vcpkg Python3 + LTCG produces "unrecognized file format" errors in Release builds
if(MSVC)
    target_compile_options(kalahari_core PRIVATE
        $<$<CONFIG:Release>:/GL->  # Disable whole program optimization
    )
    target_link_options(kalahari_core PRIVATE
        $<$<CONFIG:Release>:/LTCG:OFF>  # Disable link-time code generation
    )
endif()

# On Windows with multi-config generators (Visual Studio), explicitly set output dirs
# This is needed because CMAKE_<CONFIG>_POSTFIX doesn't affect import library placement
if(MSVC AND CMAKE_CONFIGURATION_TYPES)
    set_target_properties(kalahari_core PROPERTIES
        PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    )
    # For multi-config, we need to handle each config
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER ${config} config_upper)
        set_target_properties(kalahari_core PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/lib"
            RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/lib"
            ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/lib"
        )
    endforeach()
endif()

# Core library include directories
target_include_directories(kalahari_core PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_BINARY_DIR}/include
)

# Core library dependencies (includes Qt6::Core for QSize/QPoint in SettingsManager)
# Task #00020: Qt6::Network for IconDownloader, Qt6::Xml for SvgConverter
# Task #00021: Qt6::Svg for IconRegistry (QSvgRenderer), Qt6::Gui for QPixmap/QIcon
# OpenSpec #00041: Qt6::Sql for ProjectDatabase (SQLite)
target_link_libraries(kalahari_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Svg
    Qt6::Network
    Qt6::Xml
    Qt6::Sql
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    libzip::zip
    Python3::Python
    pybind11::embed
    ${CMAKE_DL_LIBS}  # dladdr (Python home detection on Linux)
    OpenSSL::SSL      # OpenSpec #00038: Ed25519 signature verification
    OpenSSL::Crypto   # OpenSpec #00038: SHA256 hashing
)

# Kalahari executable target

# Executable source files
set(KALAHARI_SOURCES
    main.cpp
    core/plugin_api_embedded.cpp  # kalahari_api built into the program (not into kalahari_core)
    core/utils/icon_downloader.cpp  # IconDownloader moved to executable (avoid moc DLL export issues)
    core/theme_manager.cpp  # ThemeManager moved to executable (avoid moc DLL export issues)
    core/icon_registry.cpp  # IconRegistry moved to executable (Task #00025: Q_OBJECT for theme signals)
    core/art_provider.cpp   # ArtProvider - Central Visual Resource Manager (OpenSpec #00026)
    core/log_panel_sink.cpp # LogPanelSink - spdlog Qt sink (OpenSpec #00024)
    core/resource_paths.cpp # ResourcePaths - Platform-aware resource locator (OpenSpec #00029)
    core/recent_books_manager.cpp # RecentBooksManager - Recent files management (OpenSpec #00030)
    core/project_manager.cpp # ProjectManager: the book project open, its paths and state
    core/card_relations.cpp # The relations between the cards of a book (uses ProjectManager)
    core/volume_copies.cpp  # The volumes of a series as books, and books as volumes (card_relations)
    core/project_manager_card_fields.cpp # ProjectManager: the fields of the cards of the book
    core/project_manager_publishing.cpp # ProjectManager: the texts for publishers of the book
    core/project_manager_series.cpp     # ProjectManager: a series, several books of one project
    core/project_manager_plan.cpp       # ProjectManager: the texts in the plan, without files
    core/project_manager_older_books.cpp # ProjectManager: books of older versions of Kalahari
    core/project_manager_new_project.cpp # ProjectManager: a new project, its folder and .klh file
    core/project_manager_book_types.cpp # ProjectManager: the types of books and kinds of elements
    core/project_manager_elements.cpp # ProjectManager: adding, renaming and removing elements
    core/project_manager_places.cpp # ProjectManager: where elements go and move
    core/project_manager_files.cpp # ProjectManager: files of the disk in the book
    core/project_manager_book_settings.cpp # ProjectManager: the settings of the book in its .klh file
    core/project_manager_details.cpp # ProjectManager: the details of an element
    core/project_manager_scenes.cpp # ProjectManager: the scenes of a text
    core/project_manager_links.cpp # ProjectManager: the links of elements and paragraphs
    core/project_manager_cards.cpp # ProjectManager: the cards of the Workshop and relations
    core/project_manager_dictionary.cpp # ProjectManager: the dictionary of the book
    core/project_manager_sources.cpp # ProjectManager: sources, bookmarks and quotes
    core/project_manager_clippings.cpp # ProjectManager: clippings of text
    core/project_manager_texts.cpp # ProjectManager: the texts of elements and chapter files
    core/project_manager_statistics.cpp # ProjectManager: the words and statuses of the texts
    core/project_manager_versions.cpp # ProjectManager: the versions of the texts
    core/project_manager_archive.cpp # ProjectManager: writing the archive of a project
    core/project_manager_archive_unpacking.cpp # ProjectManager: reading and unpacking an archive
    core/package_card.cpp   # Cards of the packages a book uses: names and icons (IconRegistry)
    gui/kalahari_style.cpp  # KalahariStyle - Dynamic icon sizing (OpenSpec #00026)
    gui/widget_wheel.cpp  # The mouse wheel changes only the field with the focus
    gui/command.cpp
    gui/command_registry.cpp
    gui/dialogs/about_dialog.cpp
    gui/dialogs/icon_downloader_dialog.cpp
    gui/dialogs/item_templates.cpp  # TemplateRegistry - Project/file templates (OpenSpec #00033)
    gui/dialogs/new_item_dialog.cpp  # NewItemDialog - New project/file dialog (OpenSpec #00033)
    gui/dialogs/toolbar_manager_dialog.cpp  # ToolbarManagerDialog - Visual Studio-style toolbar customization (OpenSpec #00031)
    gui/dialogs/kalahari_dialog.cpp  # KalahariDialog - base of the program's own dialogs
    gui/dialogs/message_dialog.cpp  # MessageDialog, TextInputDialog - own messages, questions, typed texts
    gui/dialogs/notification_dialog.cpp  # NotificationDialog - the program's own window of notifications
    gui/dialogs/open_book_dialog.cpp  # Opening a Book: in a new window or in this one
    gui/dialogs/grammar_setup_dialog.cpp  # GrammarSetupDialog - the window of the grammar preparation
    gui/dialogs/progress_dialog.cpp  # ProgressDialog - own window for the progress of a long task
    gui/dialogs/color_dialog.cpp  # ColorDialog - own window for choosing a color
    gui/dialogs/color_palettes.cpp  # The palettes of the color window
    gui/dialogs/add_to_book_dialog.cpp  # AddToBookDialog - a file as a new element of the book
    gui/dialogs/new_file_dialog.cpp  # NewFileDialog - New File: a new element of the open book
    gui/dialogs/new_file_dialog_book.cpp  # New File: the kinds it offers, the kind chosen at the start
    gui/dialogs/new_file_dialog_cover.cpp  # New File: a material of the cover, a text for publishers
    gui/dialogs/new_file_dialog_kind.cpp  # New File: the chosen tile, its description and heading
    gui/dialogs/new_file_dialog_place.cpp  # New File: the place of the new element, a new group
    gui/dialogs/new_file_dialog_source.cpp  # New File: the source of a new material
    gui/dialogs/new_file_dialog_tiles.cpp  # New File: the tiles and the choice at the top of Add Element
    gui/dialogs/new_file_entry.cpp  # New File: a kind as the window describes it
    gui/dialogs/new_file_kind_list.cpp  # New File: the list of the kinds, with the parts of the book
    gui/dialogs/new_volume_dialog.cpp  # NewVolumeDialog - Book > New Volume...: a new book of a series
    gui/dialogs/take_out_volume_dialog.cpp  # TakeOutVolumeDialog - a volume as a book of its own
    gui/dialogs/join_book_dialog.cpp  # JoinBookDialog - a book joined as a volume
    gui/dialogs/publishing_choice.cpp  # PublishingChoice - the part and the template of a new text for publishers
    gui/widgets/publishing_template_editor.cpp  # PublishingTemplateEditor - a template changed beside a text for publishers
    gui/dialogs/move_element_dialog.cpp  # MoveElementDialog - a new place in the book for an element
    gui/dialogs/delete_dialogs.cpp  # DeleteFromBookDialog, DeleteFilesDialog - what goes, and its files
    gui/dialogs/dialog_parts.cpp  # Parts of the own dialogs: a list as high as its rows, a note, Copy
    gui/dialogs/archive_dialogs.cpp  # ArchiveDialog - what both archive windows share
    gui/dialogs/archive_dialogs_export.cpp  # Export Project Archive
    gui/dialogs/archive_dialogs_import.cpp  # Import Project Archive
    gui/dialogs/book_output_dialog.cpp  # BookOutputDialog - the tabs of the texts and the layout of the export and the print
    gui/dialogs/print_book_dialog.cpp  # PrintBookDialog - File > Print
    gui/dialogs/print_book_dialog_sections.cpp  # PrintBookDialog - its sections, the page of the book
    gui/dialogs/print_book_dialog_printer.cpp  # PrintBookDialog - the printer chosen
    gui/dialogs/print_sheet_preview.cpp  # SheetPreview - a side of a sheet in File > Print
    gui/dialogs/export_book_dialog.cpp  # ExportBookDialog - File > Export > DOCX, PDF, Markdown and EPUB
    gui/dialogs/import_book_dialog.cpp  # ImportBookDialog - File > Import > DOCX, Markdown and Plain Text
    gui/dialogs/import_book_dialog_files.cpp  # ImportBookDialog - the tab File: the files, their encoding, how they are read
    gui/dialogs/import_book_dialog_contents.cpp  # ImportBookDialog - what the tab File says is in the files and in a project of Scrivener
    gui/dialogs/import_book_dialog_place.cpp  # ImportBookDialog - the tab Place: the book the texts go to, a new book
    gui/dialogs/import_book_dialog_division.cpp  # ImportBookDialog - the tab Division: where the texts start, the list of the texts
    gui/dialogs/import_book_dialog_styles.cpp  # ImportBookDialog - the tabs Styles and Cleanup: how the text is written in the book
    gui/dialogs/import_book_dialog_extras.cpp  # ImportBookDialog - the tab Annotations and Images: comments, notes, images, research
    gui/dialogs/import_book_dialog_choices.cpp  # ImportBookDialog - the choices of the window and the settings import.*
    gui/dialogs/import_book_dialog_run.cpp  # ImportBookDialog - the import, its result and Undo Import
    gui/dialogs/file_preview_dialog.cpp  # FilePreviewDialog - the text of a file no element has
    gui/dialogs/user_project_dialog.cpp  # UserProjectDialog - the kinds of elements of a user project
    gui/section_words.cpp  # SectionWords - the front, main and back part of a book in sentences
    gui/kind_names.cpp     # The names of kinds of elements in sentences, in the program's language
    gui/avatar.cpp         # Avatar - the parts of a portrait put together from parts
    gui/avatar_art.cpp     # AvatarArt - the drawings of the parts (resources/portraits)
    gui/avatar_palettes.cpp  # AvatarPalettes - the colors of the portraits and their names
    gui/avatar_words.cpp   # The look of a portrait in words
    gui/name_labels.cpp    # The cases and kinds of the names of the book dictionary, in the program's language
    gui/cover_names.cpp    # The materials of the cover in the program's words
    gui/publishing_names.cpp # The texts for publishers in the program's words
    gui/publishing_set.cpp   # The set for a publisher in the program's words
    gui/volume_names.cpp     # The volumes of the cover and the texts for publishers in words
    gui/source_names.cpp   # The sources in the program's words
    gui/pdf_files.cpp      # PDF files: whether the program shows them, their first page and data
    gui/quick_insert_items.cpp  # What the list of quick insert offers: cards, fragments, characters
    gui/read_only_book.cpp # What the program says of a book open read-only
    gui/dialogs/rename_element_dialog.cpp  # RenameElementDialog - new name of an element in the Navigator
    gui/dialogs/special_character_dialog.cpp  # SpecialCharacterDialog - Insert > Special Character...
    gui/dialogs/list_dialogs.cpp           # Bullets and Numbering, Set Numbering Value
    gui/dialogs/font_dialog.cpp            # Format > Font...
    gui/dialogs/paragraph_dialog.cpp       # Format > Paragraph...
    gui/dialogs/hyperlink_dialog.cpp       # Insert > Link...
    gui/dialogs/insert_table_dialog.cpp    # Insert > Table...
    gui/dialogs/caption_dialogs.cpp        # Insert Caption, Caption Numbering, Insert Cross-Reference
    gui/dialogs/footnote_settings_dialog.cpp  # Format > Footnote Layout...: the numbering of the notes
    gui/dialogs/field_dialogs.cpp          # Insert > Date && Time... and Insert > Field...
    gui/dialogs/edit_dialogs.cpp           # Edit > Paste Special... and Edit > Go To...
    gui/dialogs/table_dialogs.cpp          # The windows of the Table menu
    gui/dialogs/table_dialogs_convert.cpp  # Text to Table... and Table to Text...
    gui/dialogs/image_properties_dialog.cpp  # Image > Image Properties...
    gui/dialogs/image_properties_dialog_previews.cpp  # Image Properties: the pictures of the image and of the wrapping
    gui/dialogs/image_properties_dialog_size.cpp  # Image Properties: the page Size and Rotation
    gui/widgets/character_grid.cpp  # CharacterGrid - characters in cells, in the font of the text
    gui/widgets/quick_character_palette.cpp  # QuickCharacterPalette - Insert > Quick Character
    gui/dialogs/character_dialogs.cpp  # The keys of a character, a replacement of auto-correct
    gui/dialogs/link_dialog.cpp  # LinkDialog - what a material is about, or the materials of an element
    gui/dialogs/relation_dialog.cpp  # RelationDialog - a relation of a card with another card
    gui/dialogs/portrait_dialog.cpp  # PortraitDialog - a portrait of a card put together from parts
    gui/dialogs/portrait_palettes_dialog.cpp  # PortraitPalettesDialog - the palettes of the portraits
    gui/dialogs/paragraph_card_dialog.cpp  # ParagraphCardDialog - a paragraph linked with a card
    gui/dialogs/card_fields_dialog.cpp  # CardFieldsDialog - the fields of the cards of each kind
    gui/dialogs/card_fields_dialog_changes.cpp  # Card Fields: the changes of the fields
    gui/dialogs/card_field_dialogs.cpp  # CardFieldDialog, CardChoicesDialog - a field of the writer, its list
    gui/material_file.cpp  # MaterialFile - the file of a material: its name, format, size and picture
    gui/material_source.cpp  # MaterialSource - a file, a web page, a picture on the web or none
    gui/material_downloader.cpp  # MaterialDownloader - the title of a page, the copy of a picture
    gui/source_lookup.cpp  # SourceLookup - the description of a source from a catalog on the web
    gui/link_names.cpp  # The titles, icons and places of the links of a material
    gui/material_list.cpp  # MaterialList - the lists of the materials: their kinds, columns and rows
    gui/material_list_clippings.cpp  # MaterialList - the columns of the clippings
    gui/material_list_rows.cpp  # MaterialList - what a material shows in the columns
    gui/clipping_texts.cpp  # What the program says of a clipping
    gui/card_list.cpp  # CardList - the lists of the cards: their columns and rows
    gui/version_texts.cpp  # What the program says of a version of a text
    gui/versions_coordinator.cpp  # VersionsCoordinator - Save Version and Version History
    gui/dialogs/version_name_dialog.cpp  # VersionNameDialog - the description of a version
    gui/dialogs/element_choice_dialog.cpp  # ElementChoiceDialog - choose an element of the book
    gui/dialogs/quick_insert_item_dialog.cpp  # QuickInsertItemDialog - a fragment or a character of quick insert
    gui/dialogs/name_dialog.cpp  # NameDialog - a name of the book dictionary with its forms
    gui/dialogs/rule_dialog.cpp  # RuleDialog - a spelling rule of the book dictionary
    gui/dialogs/deadline_dialog.cpp  # DeadlineDialog - a deadline of the book
    gui/dialogs/text_plan_dialog.cpp  # TextPlanDialog - the schedule of a text
    gui/dialogs/spread_plan_dialog.cpp  # SpreadPlanDialog - the writing of many texts planned
    gui/dialogs/new_quote_dialog.cpp  # NewQuoteDialog - a quote from a selection of a PDF
    gui/dialogs/source_lookup_dialog.cpp  # SourceLookupDialog - From the Web by ISBN or DOI...
    gui/dialogs/challenge_dialog.cpp  # ChallengeDialog - Add Challenge
    gui/dialogs/session_summary_dialog.cpp  # SessionSummaryDialog - the summary of the session
    gui/dialogs/version_history_dialog.cpp  # VersionHistoryDialog - the versions of a text
    gui/dialogs/clipping_dialogs.cpp  # Cut to Clippings, Insert > Clipping: the windows and the list
    gui/kalahari_syntax_highlighter.cpp
    gui/icon_registrar.cpp  # IconRegistrar - Icon registration extracted from MainWindow (OpenSpec #00038)
    gui/command_registrar.cpp  # CommandRegistrar - Command registration extracted from MainWindow (OpenSpec #00038)
    gui/diagnostic_controller.cpp  # DiagnosticController - Diagnostic/dev mode extracted from MainWindow (OpenSpec #00038)
    gui/diagnostic_menus.cpp  # The items of the Diagnostics and Dev Tools menus
    gui/dock_coordinator.cpp  # DockCoordinator - Dock/panel management extracted from MainWindow (OpenSpec #00038 Phase 4)
    gui/panel_tabs.cpp  # The program's own tabs of the panels docked one over another
    gui/settings_coordinator.cpp  # SettingsCoordinator - Settings management extracted from MainWindow (OpenSpec #00038 Phase 5)
    gui/navigator_coordinator.cpp  # NavigatorCoordinator - Navigator handlers extracted from MainWindow (OpenSpec #00038 Phase 6)
    gui/navigator_coordinator_series.cpp  # The volumes of a series: new, in order, deleted
    gui/navigator_coordinator_editors.cpp  # NavigatorCoordinator - the elements open on tabs to edit them
    gui/navigator_coordinator_adding.cpp  # NavigatorCoordinator - the elements added and shown where they went
    gui/navigator_coordinator_deleting.cpp  # NavigatorCoordinator - an element deleted from the book, with its files
    gui/navigator_coordinator_unassigned.cpp  # NavigatorCoordinator - the files of "Unassigned Files"
    gui/navigator_coordinator_moving.cpp  # NavigatorCoordinator - the elements moved
    gui/navigator_coordinator_renaming.cpp  # NavigatorCoordinator - the names of elements, nodes and sections
    gui/navigator_coordinator_grouping.cpp  # NavigatorCoordinator - the sections shown, the Workshop grouped
    gui/navigator_coordinator_materials.cpp  # NavigatorCoordinator - the materials open: cards, previews, browser
    gui/navigator_coordinator_downloads.cpp  # NavigatorCoordinator - the titles and pictures downloaded for materials
    gui/navigator_coordinator_quotes.cpp  # NavigatorCoordinator - the quotes of the sources
    gui/navigator_coordinator_incoming.cpp  # NavigatorCoordinator - the materials dropped or pasted on the Navigator
    gui/document_coordinator.cpp  # DocumentCoordinator - Document operations extracted from MainWindow (OpenSpec #00038 Phase 7)
    gui/document_coordinator_new.cpp  # New files and books
    gui/document_coordinator_books.cpp  # Opening and closing books
    gui/document_coordinator_open_errors.cpp  # Why a book does not open
    gui/document_coordinator_saving.cpp  # Save, Save As, Save All
    gui/document_coordinator_standalone_files.cpp  # The files outside the book
    gui/document_coordinator_standalone_saving.cpp  # Saving them
    gui/document_coordinator_info_bar.cpp  # The info bar and its notices
    gui/document_coordinator_add_to_book.cpp  # Add to Book
    gui/document_coordinator_archives.cpp  # Project archives
    gui/document_coordinator_lifecycle.cpp  # A book opened and closed
    gui/document_windows.cpp  # The texts of the book window in its tabs and in windows of their own
    gui/document_windows_menu.cpp  # The Window menu
    gui/detached_window.cpp  # A window of its own of tabs of the book window
    gui/annotations_coordinator.cpp  # AnnotationsCoordinator - annotation commands and the Annotations panel
    gui/annotations_coordinator_frame.cpp  # The frame an annotation's text is written in
    gui/paragraph_marks_coordinator.cpp  # ParagraphMarksCoordinator - paperclips of linked paragraphs
    gui/paragraph_marks_clippings.cpp  # ParagraphMarksCoordinator - scissors of the clippings
    gui/writing_stats_coordinator.cpp  # WritingStatsCoordinator - the statistics bar and goals
    gui/notifications.cpp  # NotificationCoordinator - the notifications where Settings > Notifications says
    gui/writing_awards_tracker.cpp  # WritingAwardsTracker - the badges and challenges won
    gui/writing_stats_model.cpp  # WritingStatsModel - the statistics of writing shown
    gui/material_list_coordinator.cpp  # MaterialListCoordinator - the lists of the materials on tabs
    gui/plot_board.cpp  # PlotBoard - what the plot board shows of the book, where its cards move
    gui/plot_board_titles.cpp  # PlotBoard - the numbers in the titles after a move
    gui/plot_board_coordinator.cpp  # PlotBoardCoordinator - the plot board on its tab, its changes
    gui/plot_board_coordinator_texts.cpp  # PlotBoardCoordinator - new texts, texts in the plan
    gui/plot_board_coordinator_arrange.cpp  # PlotBoardCoordinator - cards moved, added, cut
    gui/plot_board_coordinator_plan.cpp  # PlotBoardCoordinator - the scenes moved, the plans
    gui/plot_board_coordinator_scenes.cpp  # PlotBoardCoordinator - the scenes changed
    gui/plot_board_coordinator_chronology.cpp  # PlotBoardCoordinator - the chronology of the plan
    gui/plan_chronology.cpp  # The module of the chronology of the Book Plan
    gui/plot_outline_model.cpp  # PlotOutlineModel - the outline: the texts of the book in a table
    gui/edit_coordinator.cpp  # EditCoordinator - clipboard and undo on the element with the keys
    gui/edit_coordinator_reasons.cpp  # EditCoordinator - why the commands are greyed out
    gui/paragraph_style_menu.cpp  # ParagraphStyleMenu - Format > Text Style shows the text's styles
    gui/book_styles.cpp  # The paragraph styles of the open book: its type's and its own
    gui/style_draft.cpp  # StyleDraft - a style as the window of a style changes it
    gui/style_coordinator.cpp  # StyleCoordinator - new, changed, deleted styles of the book
    gui/caption_settings.cpp  # The settings of new images and of the captions of new books
    gui/book_texts.cpp  # The texts of the book in reading order, the saved text of one not open
    gui/book_page_numbers.cpp  # BookPageNumbers - the first pages of the texts in the whole book
    gui/caption_coordinator.cpp  # CaptionCoordinator - the numbered captions of the book
    gui/book_export_coordinator.cpp  # BookExportCoordinator - the export of the book to DOCX and Markdown
    gui/book_export_coordinator_book.cpp  # The book for the file or the printer, with the open texts
    gui/printer_driver.cpp  # The settings of the driver of a printer (Windows)
    gui/plugin_coordinator.cpp  # The commands and panels of the plugins in a book window
    gui/book_import_texts.cpp  # The texts of an imported file added to the book, and Undo import
    gui/book_import_plan.cpp  # The plan of an import: the files read, the texts, their kinds and styles
    gui/book_import_plan_plugins.cpp  # The plan of an import: the formats of the plugins and their texts
    gui/book_import_plan_project.cpp  # The plan of an import: a project of Scrivener: notes, research
    gui/book_import_plan_kinds.cpp  # The plan of an import: the kinds of the texts
    gui/book_import_plan_texts.cpp  # The plan of an import: the rows and the texts they become
    gui/book_import_plan_styles.cpp  # The plan of an import: the styles of the files and new book styles
    gui/book_import_coordinator.cpp  # BookImportCoordinator - the import of DOCX, Markdown and plain text
    gui/footnote_coordinator.cpp  # FootnoteCoordinator - Insert > Footnote, Endnote and the frame of a note
    gui/image_filter_coordinator.cpp  # ImageFilterCoordinator - one filter for every image of the book
    gui/book_search_coordinator.cpp  # BookSearchCoordinator - Find in Book and Replace All in Book
    gui/book_search_coordinator_replace.cpp  # Replace All in Book and its Undo
    gui/chapter_break_coordinator.cpp  # ChapterBreakCoordinator - Book > Chapter Break with Undo
    gui/clippings_coordinator.cpp  # ClippingsCoordinator - Cut to Clippings and Insert > Clipping
    gui/clippings_coordinator_steps.cpp  # ClippingsCoordinator - the undo of the texts, the tabs
    gui/cards_in_text_coordinator.cpp  # CardsInTextCoordinator - the cards in the texts
    gui/field_coordinator.cpp  # FieldCoordinator - the fields of the open texts, Insert > Field...
    gui/own_fields.cpp  # The writer's own fields of a book and of its series
    gui/list_sets.cpp  # The sets of list formats: built-in, of the book and of the program
    gui/list_sets_menu.cpp  # ListSetsMenu - Format > Pick List Set, the arrows of Numbering and Bullets
    gui/go_to_coordinator.cpp  # GoToCoordinator - Edit > Go To..., the window of the places of the text
    gui/dialogs/style_dialog.cpp  # StyleDialog - New Style and Modify Style, in two variants
    gui/dialogs/style_dialog_common_parts.cpp  # The window of a style: the parts both variants have
    gui/dialogs/style_dialog_preview.cpp  # The window of a style: StylePreview
    gui/dialogs/style_dialog_tabs.cpp  # The window of a style on tabs
    gui/dialogs/manage_styles_dialog.cpp  # ManageStylesDialog - Format > Text Style > Manage Styles
    gui/widgets/style_tag_delegate.cpp  # The names of styles in a list, with "own" or "changed"
    gui/auto_correct_coordinator.cpp  # AutoCorrectCoordinator - auto-correct turned on and off as a whole
    gui/toolbar_keys.cpp  # ToolbarKeys - a toolbar gives the keys back after a command
    gui/spelling_coordinator.cpp  # SpellingCoordinator - spelling as you type: the editors' dictionary
    gui/grammar_coordinator.cpp  # GrammarCoordinator - grammar as you type: the editors' LanguageTool server
    gui/spelling_panel_coordinator.cpp  # SpellingPanelCoordinator - the Spelling and Grammar panel and the text in front
    gui/book_dictionary_coordinator.cpp  # BookDictionaryCoordinator - the book dictionary on its tab and its windows
    gui/card_names_coordinator.cpp  # CardNamesCoordinator - the names of the cards in the book's dictionary
    gui/repetitions_coordinator.cpp  # RepetitionsCoordinator - the Repetitions panel, the marks in the text, Next Repetition
    gui/repetitions_coordinator_counting.cpp  # Counting the repetitions of the text in front or of the book
    gui/grammar_components.cpp  # GrammarComponents - Java and LanguageTool on this computer
    gui/language_tool_server.cpp  # LanguageToolServer - the LanguageTool server the program starts
    gui/grammar_setup.cpp  # GrammarSetup - Java and LanguageTool downloaded and prepared
    gui/main_window.cpp  # MainWindow - the book window: its parts, made in order, its commands, its start and its end
    gui/main_window_windows.cpp  # MainWindow - the book windows of the program, closing a window and File > Exit
    gui/main_window_layout.cpp  # MainWindow - the menus, the toolbars, the panels and the layout of the window
    gui/main_window_status_bar.cpp  # MainWindow - the status bar of the window
    gui/main_window_documents.cpp  # MainWindow - the File menu, the documents and the document in front
    gui/main_window_navigator.cpp  # MainWindow - the Navigator, the elements it opens and the cards
    gui/main_window_workshop.cpp  # MainWindow - the Workshop: materials, their lists, the plot board
    gui/main_window_edit.cpp  # MainWindow - the Edit and Insert menus
    gui/main_window_tables.cpp  # MainWindow - the Table menu
    gui/main_window_images.cpp  # MainWindow - the Image menu
    gui/main_window_book.cpp  # MainWindow - the Book menu
    gui/main_window_format.cpp  # MainWindow - the Format menu
    gui/main_window_view.cpp  # MainWindow - the View menu, full screen and Distraction-Free
    gui/main_window_text_tools.cpp  # MainWindow - the tools of the texts: annotations, versions, notes, fields...
    gui/main_window_checking.cpp  # MainWindow - spelling, grammar, the book dictionary, repetitions
    gui/main_window_book_tools.cpp  # MainWindow - notifications, export, plugins, import, Find in Book
    gui/menu_builder.cpp
    gui/program_instance.cpp  # ProgramInstance - a later start hands its request to the program that runs
    gui/installation.cpp  # Where the installed program keeps its log, and --self-test
    gui/recent_books_menu.cpp
    gui/settings_dialog.cpp
    gui/settings/settings_page.cpp
    gui/settings/settings_search.cpp
    gui/settings/general_pages.cpp
    gui/settings/spelling_page.cpp
    gui/settings/grammar_page.cpp
    gui/settings/appearance_pages.cpp
    gui/settings/editor_pages.cpp
    gui/settings/images_page.cpp
    gui/settings/tables_page.cpp
    gui/settings/auto_correct_page.cpp  # Settings > Editor > Auto-correct
    gui/settings/quick_insert_page.cpp  # Settings > Editor > Quick Insert
    gui/settings/repetitions_page.cpp  # Settings > Editor > Repetitions
    gui/settings/versions_page.cpp  # Settings > Editor > Versions
    gui/settings/clippings_page.cpp  # Settings > Editor > Clippings
    gui/settings/lists_page.cpp  # Settings > Editor > Lists
    gui/settings/annotations_page.cpp
    gui/settings/notifications_page.cpp  # Settings > Notifications
    gui/settings/navigator_page.cpp  # Settings > Navigator
    gui/settings/cards_page.cpp  # Settings > Cards
    gui/settings/materials_page.cpp  # Settings > Materials
    gui/settings/plot_board_page.cpp  # Settings > Plot Board
    gui/settings/network_page.cpp  # Settings > Network > Materials
    gui/settings/folders_page.cpp
    gui/settings/import_page.cpp
    gui/settings/file_associations_page.cpp  # Settings > Files > File Associations
    gui/settings/shortcuts_page.cpp  # Settings > Keyboard Shortcuts
    gui/settings/shortcuts_page_list.cpp  # Keyboard Shortcuts: the list
    gui/settings/shortcuts_page_search.cpp  # Keyboard Shortcuts: the search
    gui/settings/shortcuts_page_detail.cpp  # Keyboard Shortcuts: the selected command, messages
    gui/settings/shortcuts_page_files.cpp  # Keyboard Shortcuts: Import and Export
    gui/settings/stats_pages.cpp  # Settings > Statistics and Goals
    gui/shortcut_rules.cpp  # Which keys a command can have
    gui/shortcut_settings.cpp  # The user's keys in the settings and in the files
    gui/special_characters.cpp  # The characters of Insert > Special Character, by group, with names
    gui/special_character_choices.cpp  # The favorite characters and those inserted last
    gui/character_commands.cpp  # The commands of the characters given keys
    gui/auto_correct_replacements.cpp  # The replacement table of auto-correct in the settings
    gui/special_character_coordinator.cpp  # SpecialCharacterCoordinator - Insert > Special Character...
    gui/widget_keys.cpp  # Qt's widgets have the keys of Windows, also on Linux
    gui/widgets/color_config_widget.cpp
    gui/widgets/path_label.cpp  # A file path that wraps also inside a long name
    gui/widgets/length_spin_box.cpp
    gui/widgets/line_width_box.cpp
    gui/widgets/color_menu.cpp             # The submenus Font Color and Highlight Color
    gui/widgets/list_set_tile.cpp          # A tile of a set of list formats
    gui/widgets/info_bar.cpp  # InfoBar - a message across the text area, with a button
    gui/widgets/plot_board_view.cpp  # PlotBoardView - the cards of the texts of the book
    gui/widgets/plot_board_view_input.cpp  # PlotBoardView - its keys, the mouse, a card dragged
    gui/widgets/plot_board_view_layout.cpp  # PlotBoardView - where the cards are
    gui/widgets/plot_board_view_paint.cpp  # PlotBoardView - the cards painted
    gui/widgets/plot_card_editor.cpp  # PlotCardEditor - a card of the plot board edited (F2)
    gui/widgets/cover_plan.cpp  # CoverPlan - the plan of the cover with its materials in their places
    gui/widgets/cover_plan_endpapers.cpp  # CoverPlan - the endpapers: their spreads and settings
    gui/widgets/cover_plan_sheets.cpp  # CoverPlan - its options, sheets, designs and columns
    gui/widgets/publishing_set_view.cpp  # PublishingSetView - the set for a publisher as a page
    gui/widgets/wrapping_label.cpp  # A label that wraps only where its line does not fit
    gui/widgets/collapsible_section.cpp  # Fields under a header that opens and closes them
    gui/widgets/wrapping_button.cpp  # A button that wraps its text only where it does not fit
    gui/widgets/flow_layout.cpp  # A row of buttons that wraps on a narrow panel
    gui/widgets/card_bar.cpp  # The commands of the bar over a tab in the middle of the window
    gui/widgets/length_meter.cpp  # LengthMeter - the length of a text against its target
    gui/widgets/segmented_layout.cpp  # Joined buttons, one under another on a narrow panel
    gui/widgets/height_for_width_scroll_area.cpp  # Rows that wrap, and scroll in a low panel
    gui/widgets/shortcut_recorder.cpp  # A field that records key presses
    gui/widgets/tool_button_columns.cpp  # Panel buttons that wrap into columns
    gui/widgets/panel_tab_bar.cpp  # The tabs of a group of panels: icons, names, rows
    gui/widgets/panel_tab_bar_input.cpp  # Their mouse and keys, dragging a tab
    gui/widgets/panel_tab_bar_layout.cpp  # Their sizes and places in rows
    gui/widgets/central_tabs.cpp  # The tabs in the middle of the window: one row or more
    gui/widgets/fitting_scroll_area.cpp  # Content that scrolls only on a small screen
    gui/widgets/standalone_info_bar.cpp  # StandaloneInfoBar widget (OpenSpec #00033 Phase F)
    gui/widgets/element_place_picker.cpp  # ElementPlacePicker - the place of an element in the book
    gui/widgets/flow_layout.cpp  # FlowLayout - items in more rows in a narrow panel
    gui/widgets/sections_field.cpp  # Fields of the sections of a book: their names or none
    gui/widgets/kind_palette.cpp  # KindPalette - the kinds of elements of all book types
    gui/widgets/folder_field.cpp  # FolderField - the path of a folder, Browse... and Restore Default
    gui/widgets/name_forms_table.cpp  # NameFormsTable - the forms of a name by case and number
    gui/widgets/card_name_box.cpp  # CardNameBox - the declension of the name of a card
    gui/toolbar_manager.cpp  # ToolbarManager - the toolbars of the window and their items
    gui/toolbar_manager_defaults.cpp  # The built-in toolbars
    gui/toolbar_manager_layout.cpp  # Their places and whether they are shown, the default layout
    gui/toolbar_manager_menus.cpp  # View > Toolbars, the context menu, the Toolbar Manager
    gui/toolbar_manager_customization.cpp  # The writer's commands and toolbars
    gui/toolbar_manager_configurations.cpp  # The customized toolbars saved and loaded
    gui/toolbar_manager_font_widgets.cpp  # The font fields of the Format toolbar
    gui/widgets/status_bar_statistics.cpp  # Counts of the document in front in the status bar
    gui/widgets/status_bar_page.cpp  # The page and the zoom of the document in front in the status bar
    gui/widgets/stats_painter.cpp  # Colors and drawing of the statistics graphs
    gui/widgets/badge_painter.cpp  # The look of the badges and their texts
    gui/widgets/status_bar_writing.cpp  # The time of writing and the days in a row in the status bar
    gui/widgets/writing_stats_bar.cpp  # The statistics bar above the tabs of the texts
    gui/widgets/writing_stats_bar_graph.cpp  # Its graph: the grid, the words, now, the hours
    gui/widgets/schedule_view.cpp  # The chart of the schedule of a book
    gui/widgets/schedule_view_input.cpp  # ScheduleView - the mouse and the keys, a bar dragged
    gui/widgets/schedule_view_paint.cpp  # ScheduleView - the chart painted
    gui/panels/annotation_card.cpp
    gui/panels/annotation_colors.cpp
    gui/panels/annotation_entry.cpp
    gui/panels/annotation_frame.cpp
    gui/panels/note_frame.cpp  # The frame a note's text is written in
    gui/panels/writing_frame.cpp  # A frame over the editor a text is written in
    gui/panels/annotations_panel.cpp
    gui/panels/assistant_panel.cpp
    gui/panels/dashboard_panel.cpp
    gui/widgets/loading_overlay.cpp       # The card of a book being opened: darkened, a spinner
    gui/panels/dashboard_layouts.cpp  # The Dashboard on a narrow or a low panel
    gui/panels/editor_panel.cpp
    gui/panels/editor_panel_auto_correct.cpp  # Its autocorrect: the settings, the exceptions learned
    gui/panels/log_panel.cpp
    gui/panels/notifications_panel.cpp  # The notifications of the session
    gui/panels/navigator_panel.cpp
    gui/panels/navigator_panel_activation.cpp
    gui/panels/navigator_panel_adding.cpp
    gui/panels/navigator_panel_elements.cpp
    gui/panels/navigator_panel_expansion.cpp
    gui/panels/navigator_panel_files.cpp
    gui/panels/navigator_panel_filter.cpp
    gui/panels/navigator_panel_highlight.cpp
    gui/panels/navigator_panel_icons.cpp
    gui/panels/navigator_panel_menu.cpp
    gui/panels/navigator_panel_places.cpp
    gui/panels/navigator_panel_series.cpp
    gui/panels/navigator_panel_workshop.cpp
    gui/panels/navigator_tree.cpp
    gui/panels/properties_panel.cpp
    gui/panels/properties_panel_book.cpp  # The page of the book
    gui/panels/properties_panel_chapter.cpp  # The page of an element of the book
    gui/panels/properties_panel_spread.cpp  # A spread on the page of an element
    gui/panels/properties_panel_versions.cpp  # The group of the versions of a text
    gui/panels/properties_panel_divisions.cpp  # The pages of a section and of a part
    gui/panels/properties_panel_editor.cpp  # The page of the text in the editor
    gui/panels/properties_panel_endpaper.cpp  # The page of an endpaper
    gui/panels/plot_fields_box.cpp   # PlotFieldsBox - the plot of a text in the Properties panel
    gui/panels/book_fields_box.cpp   # BookFieldsBox - the own fields of the book in the Properties panel
    gui/panels/footnotes_panel.cpp   # FootnotesPanel - the footnotes and endnotes of a text or the book
    gui/footnotes_panel_coordinator.cpp  # The Footnotes panel and the texts
    gui/panels/figures_panel.cpp     # FiguresPanel - the images and tables of a text or the book
    gui/figures_panel_coordinator.cpp  # The panel Images and Tables and the texts
    gui/panels/material_page.cpp  # MaterialPage, MaterialCardPanel - the card of a material
    gui/panels/material_page_cover.cpp  # The data of a material of the cover on its card
    gui/panels/material_page_cover_text.cpp  # The text of a material of the cover on its card
    gui/panels/material_page_links.cpp  # The links of a material on its card
    gui/panels/material_page_source.cpp  # Where a material comes from, on its card
    gui/panels/linked_materials_box.cpp  # LinkedMaterialsBox - the materials of an element
    gui/widgets/own_fields_box.cpp  # OwnFieldsBox - the writer's own fields of a material or a card
    gui/widgets/relations_box.cpp  # RelationsBox - the relations of a card with the other cards
    gui/widgets/card_chapters_box.cpp  # CardChaptersBox - the chapters a card is in
    gui/widgets/card_cell_delegate.cpp  # CardCellDelegate - the cells of a list of cards that F2 edits
    gui/widgets/palette_edit.cpp  # PaletteEdit - a palette of colors to change in the Settings
    gui/panels/card_page.cpp      # CardPage - the card of a character, a location or an item
    gui/panels/card_page_portraits.cpp      # The portraits of a card
    gui/panels/card_page_portrait_drawing.cpp  # How the portrait of a card is drawn
    gui/panels/cursor_card_box.cpp  # CursorCardBox - the card at the cursor in the Properties panel
    gui/panels/paragraph_cards_box.cpp  # ParagraphCardsBox - the cards of the paragraph at the cursor
    gui/panels/card_panel.cpp     # CardPanel - the full card on a tab beside the chapters
    gui/panels/publishing_card_panel.cpp  # PublishingCardPanel - the card For Publishers
    gui/panels/publishing_card_versions.cpp  # PublishingCardPanel - the versions of a part
    gui/panels/series_page.cpp  # SeriesPage - the name and the volumes of a series in Properties
    gui/panels/publishing_text_box.cpp  # PublishingTextBox - a text for publishers in Properties
    gui/panels/card_parts.cpp  # The small parts of the cards of the materials
    gui/panels/source_boxes.cpp  # The groups of the card of a source and of a quote
    gui/panels/source_description_box.cpp  # SourceDescriptionBox - the description of a source on its card
    gui/panels/preview_panel.cpp  # PreviewPanel - what the window asks of a preview of a file
    gui/panels/image_preview_panel.cpp  # ImagePreviewPanel - the preview of a material's picture on a tab
    gui/panels/spread_card.cpp  # SpreadCard - the card of a spread: its two pages and its settings
    gui/panels/spread_card_views.cpp  # SpreadPagesView, SpreadStrip - the pages of a spread drawn
    gui/panels/material_list_filter.cpp  # MaterialListFilter - the rows a list of materials lets through, sorted
    gui/panels/material_list_model.cpp  # MaterialListModel - the rows of a list of materials
    gui/panels/material_list_panel.cpp  # MaterialListPanel - the list of a kind of materials on a tab
    gui/panels/material_list_panel_clippings.cpp  # MaterialListPanel - the commands of the clippings
    gui/panels/material_list_panel_columns.cpp  # MaterialListPanel - the columns of the table
    gui/panels/material_list_panel_commands.cpp  # MaterialListPanel - the commands over the list
    gui/panels/material_list_panel_cover.cpp  # MaterialListPanel - the list of the cover
    gui/panels/material_list_panel_filters.cpp  # MaterialListPanel - the search and the filters
    gui/panels/material_list_panel_keys.cpp  # MaterialListPanel - the keys of the list
    gui/panels/material_list_panel_layout.cpp  # MaterialListPanel - its widgets
    gui/panels/material_list_panel_menus.cpp  # MaterialListPanel - the menu of a row
    gui/panels/material_list_panel_volumes.cpp  # MaterialListPanel - the volumes of a series
    gui/panels/material_list_views.cpp  # The table, its header and the tiles of a list of materials
    gui/panels/clipping_origin_box.cpp  # ClippingOriginBox - where a clipping comes from, in the Properties
    gui/panels/book_dictionary_panel.cpp  # BookDictionaryPanel - the book dictionary on a tab
    gui/panels/plot_board_panel.cpp  # PlotBoardPanel - the tab of the plot board and the outline
    gui/panels/plot_board_panel_header.cpp  # PlotBoardPanel - its switches and look from the settings
    gui/panels/plot_board_panel_commands.cpp  # PlotBoardPanel - the bar of its commands, the line under it
    gui/panels/plot_board_panel_chronology.cpp  # PlotBoardPanel - the chronology of the scenes
    gui/panels/paragraph_panel.cpp
    gui/panels/search_panel.cpp
    gui/panels/spelling_issue_list.cpp  # Spelling and Grammar panel: the cards, made only in view
    gui/panels/spelling_issue_card.cpp  # Spelling and Grammar panel: the card of an issue, its colors
    gui/panels/spelling_issue_buttons.cpp  # Spelling and Grammar panel: a card's suggestions, actions
    gui/panels/spelling_issue_context.cpp  # Spelling and Grammar panel: the words around an issue
    gui/panels/spelling_panel.cpp  # Spelling and Grammar panel: the counts, the state, the keys
    gui/panels/repetitions_panel.cpp  # Repetitions panel: the words too close, the most frequent, the keys
    gui/panels/writing_stats_panel.cpp  # Statistics panel: the views of the writing
    gui/panels/writing_stats_panel_today.cpp  # Statistics panel: the view Today
    gui/panels/writing_stats_panel_days.cpp  # Statistics panel: the views Week and 30 Days
    gui/panels/writing_stats_panel_book.cpp  # Statistics panel: the view Book
    gui/panels/writing_stats_panel_hours.cpp  # Statistics panel: the view When You Write
    gui/panels/writing_stats_panel_awards.cpp  # Statistics panel: the view Achievements
    gui/panels/writing_stats_graph.cpp  # Statistics panel: the graphs
    gui/panels/writing_stats_numbers.cpp  # Statistics panel: the numbers under a graph
    gui/panels/writing_stats_badge.cpp  # Statistics panel: the badge won last
    gui/panels/writing_goals_tab.cpp  # The tab Writing Goals and Deadlines
    gui/panels/writing_awards_tab.cpp  # The tab Challenges and Badges
    gui/panels/writing_schedule_tab.cpp  # The tab Writing Schedule
    gui/panels/tags_panel.cpp       # TagsPanel - Tags panel (OpenSpec #00042 Task 7.10)
    gui/utils/access_keys.cpp  # The access keys of the menus of the window
    gui/utils/language_names.cpp  # Names of languages in the language of the user interface
    gui/utils/layout_utils.cpp  # OpenSpec #00038: Layout utilities (clearLayout)
    gui/utils/panel_toggle.cpp  # Show/hide toggles of the dock panels
    gui/utils/reading_time.cpp  # The reading time of a text as the program shows it
    gui/utils/scaled_font.cpp  # A font of another size, in its own unit
    gui/utils/setting_toggle.cpp  # Toggles that show an on/off setting
    gui/utils/program_folders.cpp  # The folders of the program and of the windows choosing files
    gui/utils/file_location.cpp  # A file or a folder shown in the file manager of the system
    gui/utils/file_associations.cpp  # The program the system opens the files of Kalahari with
    gui/utils/caps_lock.cpp  # Caps Lock turned off after autocorrect changed a word typed with it
    gui/utils/document_commands.cpp  # The commands that work on the document in front
    gui/utils/distraction_free_layout.cpp  # The main window's layout for Distraction-Free writing
    gui/utils/tab_focus.cpp  # The keys go to the page in front of the tabs
    gui/utils/key_modifiers.cpp  # The modifiers of a key, the keypad aside
    gui/utils/text_flags.cpp  # The flags of a text drawn in a rectangle
    gui/utils/color_group.cpp  # The colours of an item drawn by a delegate, in its state
    gui/utils/chapter_cursor.cpp  # A chapter opens where its cursor was
    gui/utils/qt_standard_texts.cpp  # Qt's own texts (standard buttons) for the translations
    gui/utils/core_texts.cpp  # The core library's texts for the translations
    # OpenSpec #00042: BookEditor (Q_OBJECT requires executable, not DLL)
    editor/book_editor.cpp      # Phase 3.1: BookEditor widget
    editor/book_editor_counts.cpp
    editor/annotation_cards.cpp  # The cards of the annotations under their paragraphs
    editor/book_editor_annotations.cpp
    editor/book_editor_cards.cpp
    editor/book_editor_checking.cpp
    editor/book_editor_issue_search.cpp  # BookEditor: going to the next issue of spelling and grammar
    editor/book_editor_tooltips.cpp  # BookEditor: the tooltips of the text
    editor/book_editor_spelling.cpp
    editor/book_editor_grammar.cpp
    editor/book_editor_cursor.cpp
    editor/book_editor_page_keys.cpp  # BookEditor: Page Up and Page Down
    editor/book_editor_caret.cpp
    editor/book_editor_text_keys.cpp
    editor/book_editor_editing.cpp
    editor/book_editor_autocorrect.cpp
    editor/book_editor_undo.cpp
    editor/book_editor_clipboard.cpp
    editor/pasted_content.cpp
    editor/book_editor_formatting.cpp
    editor/book_editor_paragraph_format.cpp
    editor/book_editor_format_painter.cpp
    editor/book_editor_lists.cpp
    editor/book_editor_links.cpp
    editor/book_editor_notes.cpp  # BookEditor: footnotes and endnotes
    editor/book_editor_images.cpp
    editor/book_editor_image_selection.cpp
    editor/book_editor_captions.cpp
    editor/book_editor_fields.cpp  # BookEditor: the fields of the book, the page, the words, the date
    editor/book_editor_points.cpp  # BookEditor: fragments linked to the points of a template
    editor/book_editor_places.cpp  # BookEditor: Edit > Go To..., the places of the text
    editor/book_editor_tab_guides.cpp  # BookEditor: the tab guides (Format > Align Text)
    editor/book_editor_image_look.cpp
    editor/book_editor_input.cpp
    editor/book_editor_drag.cpp
    editor/book_editor_context_menu.cpp
    editor/book_editor_search.cpp
    editor/book_editor_tables.cpp
    editor/book_editor_table_commands.cpp
    editor/book_editor_sorting.cpp
    editor/book_editor_view.cpp
    editor/find_replace_bar.cpp  # Find/Replace bar of the editor
    editor/version_comparison.cpp  # A version of a text compared with the text now
    editor/book_editor_accessible.cpp  # Task 7.16: Accessibility interface
    editor/buffer_commands.cpp  # Cursor position helpers
    editor/text_keys.cpp  # The keys of the text on each system
    editor/split_editor_panel.cpp  # Phase 5.8: Split view panel
    editor/statistics_collector.cpp  # Phase 6.10-6.13: Statistics collector
    editor/style_resolver.cpp        # Phase 6.1-6.3: Style resolver with inheritance
    editor/spell_check_service.cpp   # Phase 6.4-6.9: Spell check service with Hunspell
    editor/spell_check_dictionaries.cpp    # Spell check: the dictionary files and the one in use
    editor/spell_check_suggestions.cpp     # Spell check: the suggestions for a wrong word
    editor/spell_check_user_dictionary.cpp # Spell check: the user dictionary and ignored words
    editor/grammar_check_service.cpp # Phase 6.14-6.17: Grammar check service with LanguageTool
    editor/word_repetitions.cpp  # The repetitions of words: too close and most frequent
    editor/text_to_speech_service.cpp   # Phase 6.21-6.24: Text-to-speech service (optional Qt Speech)
    editor/tag_detector.cpp              # Task 7.10: Tag detector service
    editor/quick_insert.cpp              # Quick insert: the items the typed letters find
    editor/quick_insert_controller.cpp   # Quick insert: the list at the cursor of an editor
    editor/viewport_manager.cpp          # OpenSpec #00043: Viewport manager for Word/Writer-style scrolling
    editor/search_engine.cpp             # OpenSpec #00044 Task 9.4: Search engine for Find/Replace
    editor/search_forms.cpp              # The forms the search of all forms finds ("Odm")
    editor/kalahari_text_document_layout.cpp  # OpenSpec #00043 Phase 11.11: Custom layout without Qt leading gaps
    editor/kalahari_text_document_layout_geometry.cpp  # The layout: where the blocks and lines are, the QAbstractTextDocumentLayout queries
    editor/kalahari_text_document_layout_tables.cpp  # The layout of tables: columns, rows, cells, headers on each page
    editor/kalahari_text_document_layout_settings.cpp  # The layout: its settings
    editor/kalahari_text_document_layout_on_demand.cpp  # The layout: the layout on demand
    editor/kalahari_text_document_layout_page_flow.cpp  # The layout: the positions of the blocks, the blocks and lines placed on the pages
    editor/kalahari_text_document_layout_styles.cpp  # The layout: paragraph metrics from styles, numbers on the margin, list markers
    editor/kalahari_text_document_layout_fields.cpp  # The layout: captions, cross-references, the list of figures, fields
    editor/kalahari_text_document_layout_objects.cpp  # The layout: objects of the text and images
    editor/kalahari_text_document_layout_notes.cpp  # The layout of the notes: numbers, under paragraphs, at the bottom of pages
    editor/kalahari_text_document_layout_note_drawing.cpp  # The layout of the notes: drawn under paragraphs and at the bottom of pages
    editor/kalahari_text_document_layout_note_numbers.cpp  # The layout of the notes: their numbers in the text
    editor/kalahari_text_document_layout_note_rooms.cpp  # The layout of the notes: the room under paragraphs
    editor/kalahari_text_document_layout_floats.cpp  # The images the text flows around
    editor/formatting_marks.cpp               # The formatting marks of a paragraph (¶ · ° → ↵ ¬), drawn by the layout
    editor/text_source_adapter.cpp            # OpenSpec #00043 Phase 12.1: Text source adapters
    editor/editor_render_pipeline.cpp         # OpenSpec #00043 Phase 12.1: Unified render pipeline
    editor/editor_render_pipeline_settings.cpp # Render pipeline: its settings and what they compute
    editor/editor_render_pipeline_geometry.cpp # Render pipeline: where the document is in the widget, its pages
    editor/editor_render_pipeline_pages.cpp   # Render pipeline: the desk, the sheets, a page as printed
    editor/editor_render_pipeline_text.cpp    # Render pipeline: the paragraphs, their colors as shown, Focus
    editor/editor_render_pipeline_tables.cpp  # Render pipeline: the grids of the tables, their header copies
    editor/editor_render_pipeline_highlights.cpp # Render pipeline: ranges of the text and their highlights
    editor/editor_render_pipeline_cursor.cpp  # Render pipeline: the cursor, the drop caret, the selection
    editor/editor_render_pipeline_marks.cpp   # Render pipeline: the marks of the annotations and of the paragraphs
    editor/editor_render_pipeline_margin_numbers.cpp # Render pipeline: the numbers on the margin
    # The pages of a book use the layout of the editor above, so they are not in kalahari_core
    editor/book_pages.cpp                     # The pages of a book as the page view shows them (PDF, printer)
    editor/book_pages_items.cpp               # The pages of a book: the documents of the items, their headings
    editor/book_pages_places.cpp              # The pages of a book: where the headings, images, links are
    editor/book_print.cpp                     # The print of a book: the pages on the sheets, their drawing
    editor/pdf_writer.cpp                     # Export of a book to a PDF document
    editor/editor_benchmark.cpp               # OpenSpec #00043 Phase 11.11: Performance benchmarks
    # Headers with Q_OBJECT (needed for AUTOMOC to generate moc files)
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/utils/icon_downloader.h  # IconDownloader with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/theme_manager.h  # ThemeManager with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/icon_registry.h  # IconRegistry with Q_OBJECT (Task #00025)
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/art_provider.h   # ArtProvider with Q_OBJECT (OpenSpec #00026)
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/recent_books_manager.h  # RecentBooksManager with Q_OBJECT (OpenSpec #00030)
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/project_manager.h  # ProjectManager with Q_OBJECT (OpenSpec #00033)
    ${CMAKE_SOURCE_DIR}/include/kalahari/core/log_panel_sink.h # LogPanelSink with Q_OBJECT (OpenSpec #00024)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/kalahari_style.h  # KalahariStyle with Q_OBJECT (OpenSpec #00026)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/recent_books_menu.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/program_instance.h  # ProgramInstance with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dock_coordinator.h  # DockCoordinator with Q_OBJECT (OpenSpec #00038 Phase 4)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/document_windows.h  # DocumentWindows with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/detached_window.h  # DetachedWindow with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/element_choice_dialog.h  # ElementChoiceDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panel_tabs.h  # PanelTabs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/panel_tab_bar.h  # PanelTabBar with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/central_tabs.h  # CentralTabs with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/about_dialog.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/icon_downloader_dialog.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/toolbar_manager_dialog.h  # ToolbarManagerDialog with Q_OBJECT (OpenSpec #00031)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/new_item_dialog.h  # NewItemDialog with Q_OBJECT (OpenSpec #00033)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/kalahari_dialog.h  # KalahariDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/message_dialog.h  # MessageDialog, TextInputDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/notification_dialog.h  # NotificationDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/open_book_dialog.h  # OpenBookDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/grammar_setup_dialog.h  # GrammarSetupDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/progress_dialog.h  # ProgressDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/color_dialog.h  # ColorDialog with Q_OBJECT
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
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/user_project_dialog.h  # UserProjectDialog with Q_OBJECT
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
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/version_name_dialog.h  # VersionNameDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/quick_insert_item_dialog.h  # QuickInsertItemDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/name_dialog.h  # NameDialog with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/dialogs/rule_dialog.h  # RuleDialog with Q_OBJECT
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
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/kalahari_syntax_highlighter.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/main_window.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/diagnostic_controller.h  # DiagnosticController with Q_OBJECT (OpenSpec #00038)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings_coordinator.h  # SettingsCoordinator with Q_OBJECT (OpenSpec #00038 Phase 5)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/navigator_coordinator.h  # NavigatorCoordinator with Q_OBJECT (OpenSpec #00038 Phase 6)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/document_coordinator.h  # DocumentCoordinator with Q_OBJECT (OpenSpec #00038 Phase 7)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/annotations_coordinator.h  # AnnotationsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/paragraph_marks_coordinator.h  # ParagraphMarksCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_stats_coordinator.h  # WritingStatsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/notifications.h  # NotificationCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_awards_tracker.h  # WritingAwardsTracker with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/writing_stats_model.h  # WritingStatsModel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/material_list_coordinator.h  # MaterialListCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plot_board_coordinator.h  # PlotBoardCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plan_chronology.h  # PlanChronology with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/plot_outline_model.h  # PlotOutlineModel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/edit_coordinator.h  # EditCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/auto_correct_coordinator.h  # AutoCorrectCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/special_character_coordinator.h  # SpecialCharacterCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/toolbar_keys.h  # ToolbarKeys with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/spelling_coordinator.h  # SpellingCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/grammar_coordinator.h  # GrammarCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/spelling_panel_coordinator.h  # SpellingPanelCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/book_dictionary_coordinator.h  # BookDictionaryCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/card_names_coordinator.h  # CardNamesCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/repetitions_coordinator.h  # RepetitionsCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/language_tool_server.h  # LanguageToolServer with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/grammar_setup.h  # GrammarSetup with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings_dialog.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_search.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/settings_pages.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/grammar_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/shortcuts_page.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/settings/stats_pages.h  # Statistics pages with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/color_config_widget.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/length_spin_box.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/line_width_box.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/color_menu.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/list_sets_menu.h  # ListSetsMenu with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/info_bar.h  # InfoBar with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/plot_board_view.h  # PlotBoardView with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/plot_card_editor.h  # PlotCardEditor with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/cover_plan.h  # CoverPlan with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/publishing_set_view.h  # PublishingSetView with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/shortcut_recorder.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/tool_button_columns.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/fitting_scroll_area.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/collapsible_section.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/standalone_info_bar.h  # StandaloneInfoBar with Q_OBJECT (OpenSpec #00033)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/element_place_picker.h  # ElementPlacePicker with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/flow_layout.h  # FlowLayout with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/sections_field.h  # SectionsComboBox, SectionNamesEdit with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/kind_palette.h  # KindPalette with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/folder_field.h  # FolderField with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/name_forms_table.h  # NameFormsTable with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/card_name_box.h  # CardNameBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widget_keys.h  # WidgetKeys with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/utils/distraction_free_layout.h  # DistractionFreeLayout with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_statistics.h  # StatusBarStatistics with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_page.h  # StatusBarPage with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/status_bar_writing.h  # StatusBarWriting with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/writing_stats_bar.h  # WritingStatsBar with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/schedule_view.h  # ScheduleView with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/find_replace_bar.h  # FindReplaceBar with Q_OBJECT (OpenSpec #00044 Task 9.6)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotation_card.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotation_frame.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/note_frame.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_frame.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/annotations_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/assistant_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/dashboard_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/widgets/loading_overlay.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/editor_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/log_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/notifications_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/navigator_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/paragraph_panel.h  # ParagraphPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/properties_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/plot_fields_box.h  # PlotFieldsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/book_fields_box.h  # BookFieldsBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/footnotes_panel.h  # FootnotesPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/footnotes_panel_coordinator.h  # FootnotesPanelCoordinator with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/figures_panel.h  # FiguresPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/figures_panel_coordinator.h  # FiguresPanelCoordinator with Q_OBJECT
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
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/source_boxes.h  # The groups of the card of a source with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/preview_panel.h  # PreviewPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/image_preview_panel.h  # ImagePreviewPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spread_card.h  # SpreadCard with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/material_list_panel.h  # MaterialListPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/clipping_origin_box.h  # ClippingOriginBox with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/book_dictionary_panel.h  # BookDictionaryPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/plot_board_panel.h  # PlotBoardPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/material_downloader.h  # MaterialDownloader with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/source_lookup.h  # SourceLookup with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/search_panel.h
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_issue_list.h  # SpellingIssueList with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_issue_card.h  # SpellingIssueCard with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/spelling_panel.h  # SpellingPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/repetitions_panel.h  # RepetitionsPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_stats_panel.h  # WritingStatsPanel with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_goals_tab.h  # WritingGoalsTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_awards_tab.h  # WritingAwardsTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/writing_schedule_tab.h  # WritingScheduleTab with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/tags_panel.h     # TagsPanel with Q_OBJECT (OpenSpec #00042 Task 7.10)
    ${CMAKE_SOURCE_DIR}/include/kalahari/gui/command_registry.h  # CommandRegistry with Q_OBJECT (OpenSpec #00040)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/book_editor.h  # BookEditor with Q_OBJECT (OpenSpec #00042 Phase 3.1)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/split_editor_panel.h  # SplitEditorPanel with Q_OBJECT (OpenSpec #00042 Phase 5.8)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/statistics_collector.h  # StatisticsCollector with Q_OBJECT (OpenSpec #00042 Phase 6)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/style_resolver.h  # StyleResolver with Q_OBJECT (OpenSpec #00042 Phase 6.1-6.3)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/spell_check_service.h  # SpellCheckService with Q_OBJECT (OpenSpec #00042 Phase 6.4-6.9)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/grammar_check_service.h  # GrammarCheckService with Q_OBJECT (OpenSpec #00042 Phase 6.14-6.17)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/text_to_speech_service.h  # TextToSpeechService with Q_OBJECT (OpenSpec #00042 Phase 6.21-6.24)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/tag_detector.h  # TagDetector with Q_OBJECT (OpenSpec #00042 Task 7.10)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/quick_insert_controller.h  # QuickInsertList, QuickInsertController with Q_OBJECT
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/viewport_manager.h     # ViewportManager with Q_OBJECT (OpenSpec #00043 Phase 4)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/search_engine.h       # SearchEngine with Q_OBJECT (OpenSpec #00044 Task 9.4)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/kalahari_text_document_layout.h  # KalahariTextDocumentLayout with Q_OBJECT (OpenSpec #00043 Phase 11.11)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/editor_render_pipeline.h       # EditorRenderPipeline with Q_OBJECT (OpenSpec #00043 Phase 12.1)
    ${CMAKE_SOURCE_DIR}/include/kalahari/editor/editor_benchmark.h            # EditorBenchmark with Q_OBJECT (OpenSpec #00043 Phase 11.11)
)

# The preview of PDF files: only with PDFium (cmake/Pdfium.cmake)
if(KALAHARI_PDF_AVAILABLE)
    list(APPEND KALAHARI_SOURCES
        gui/pdf_document.cpp              # PdfDocument - a PDF file read by PDFium
        gui/pdf_models.cpp                # PdfSearchModel, PdfContentsModel - its search and contents
        gui/panels/pdf_preview_panel.cpp  # PdfPreviewPanel - a PDF on a tab: pages, side panel, search
        gui/panels/pdf_preview_parts.cpp  # PdfPreviewPanel - its tool bar, side panel, selection bar
        gui/panels/pdf_preview_highlights.cpp  # PdfPreviewPanel - the highlights kept in the book
        gui/panels/pdf_pages_view.cpp     # PdfPagesView - the pages of a PDF, drawn by the program
        gui/panels/pdf_pages_layout.cpp   # PdfPagesView - the rows, the zoom and the page shown
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/pdf_preview_panel.h  # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/panels/pdf_pages_view.h     # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/pdf_document.h              # with Q_OBJECT
        ${CMAKE_SOURCE_DIR}/include/kalahari/gui/pdf_models.h                # with Q_OBJECT
    )
endif()

# The modules of the Workshop's tools: each lists its own sources and talks to the program
# only through core::IWindowEditorProvider (core/window_editor_provider.h), so that it can
# leave the program as an add-on of its own
include(${CMAKE_CURRENT_SOURCE_DIR}/mindmap/module.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/timeline/module.cmake)
list(APPEND KALAHARI_SOURCES
    ${KALAHARI_MINDMAP_SOURCES} ${KALAHARI_MINDMAP_GUI_SOURCES}
    ${KALAHARI_TIMELINE_SOURCES} ${KALAHARI_TIMELINE_GUI_SOURCES}
)

# Create executable
add_executable(kalahari ${KALAHARI_SOURCES})

# The program the system opens the files of Kalahari with (gui/utils/file_associations.cpp):
# AssocQueryStringW of Windows, NSWorkspace of macOS (Objective-C++, which the precompiled
# headers of C++ do not serve)
if(WIN32)
    target_link_libraries(kalahari PRIVATE shlwapi)
elseif(APPLE)
    target_sources(kalahari PRIVATE gui/utils/file_associations_mac.mm)
    set_source_files_properties(gui/utils/file_associations_mac.mm PROPERTIES
                                SKIP_PRECOMPILE_HEADERS ON)
    target_link_libraries(kalahari PRIVATE "-framework AppKit" "-framework UniformTypeIdentifiers")
endif()

# Precompiled headers for the executable target (same rationale as kalahari_core above).
if(COMMAND kalahari_add_pch)
    kalahari_add_pch(kalahari)
endif()

# UI translations: lrelease compiles the .ts files into .qm files embedded under :/i18n.
# After changing UI strings, refresh the .ts files with: cmake --build <dir> --target update_translations
# lupdate reads the executable's sources and the core's that have texts the writer sees: the
# names of the fields and where a caption is ("above")
qt_add_translations(kalahari
    TS_FILES ${CMAKE_SOURCE_DIR}/translations/kalahari_pl.ts
    SOURCES ${KALAHARI_SOURCES}
        editor/text_caption_numbers.cpp
        editor/text_fields.cpp
    LUPDATE_OPTIONS -no-obsolete -locations none
)

# The text of the licence (the GNU GPL version 3) for the License tab of About, under
# :/licenses/LICENSE (AboutDialog::licenseText())
qt_add_resources(kalahari "kalahari_licenses"
    PREFIX "/licenses"
    BASE ${CMAKE_SOURCE_DIR}
    FILES ${CMAKE_SOURCE_DIR}/LICENSE
)

# The full logo of the authors for the About tab, its black letters for a light theme and
# its white ones for a dark one, under :/images/ (AboutDialog::companyLogo())
qt_add_resources(kalahari "kalahari_company_logo"
    PREFIX "/images"
    BASE ${CMAKE_SOURCE_DIR}/resources/images
    FILES
        ${CMAKE_SOURCE_DIR}/resources/images/bwdsp_logo_black.png
        ${CMAKE_SOURCE_DIR}/resources/images/bwdsp_logo_white.png
)

# Target properties
set_target_properties(kalahari PROPERTIES
    OUTPUT_NAME "kalahari"
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Include directories (for this target)
target_include_directories(kalahari PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_BINARY_DIR}/include
)

# Link libraries (Qt6 Hello World - Task #00001)
# Task #00020: Added SvgWidgets for IconDownloaderDialog preview
# OpenSpec #00042: Added Hunspell for spell checking (via pkg-config)
target_link_libraries(kalahari PRIVATE
    kalahari_core
    kalahari_build_info  # What the program is built from (kalahari/build_info.h)
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::SvgWidgets
    Qt6::PrintSupport  # The print of the book
    ${HUNSPELL_LIBRARIES}
)
target_include_directories(kalahari PRIVATE ${HUNSPELL_INCLUDE_DIRS})
target_link_directories(kalahari PRIVATE ${HUNSPELL_LIBRARY_DIRS})

# Windows: the settings of the driver of the printer go to the print engine of Qt (its
# private API) and come from the driver itself (src/gui/printer_driver.cpp)
if(WIN32)
    target_link_libraries(kalahari PRIVATE Qt6::PrintSupportPrivate winspool)
endif()

# The preview of PDF files (PDFium)
if(KALAHARI_PDF_AVAILABLE)
    target_link_libraries(kalahari PRIVATE PDFium::pdfium)
    target_compile_definitions(kalahari PRIVATE KALAHARI_HAS_PDF)
    if(WIN32)
        # One release build of pdfium.dll serves every configuration: the Debug deployment of
        # vcpkg (debug/bin) has none
        add_custom_command(TARGET kalahari POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:PDFium::pdfium>" "$<TARGET_FILE_DIR:kalahari>/"
            COMMENT "Copying pdfium.dll to output directory"
        )
    endif()
    message(STATUS "PDF preview: Enabled (linked PDFium::pdfium)")
else()
    message(STATUS "PDF preview: Disabled (PDF files open in the system program)")
endif()

# OpenSpec #00042: Text-to-Speech (optional Qt Speech module)
if(QT_TEXTTOSPEECH_AVAILABLE)
    target_link_libraries(kalahari PRIVATE Qt6::TextToSpeech)
    target_compile_definitions(kalahari PRIVATE QT_TEXTTOSPEECH_LIB)
    message(STATUS "Text-to-Speech: Enabled (linked Qt6::TextToSpeech)")
else()
    message(STATUS "Text-to-Speech: Disabled (graceful degradation)")
endif()

# Copy resources to output directory after each build (OpenSpec #00029)
# This ensures resources are always up-to-date, unlike file(COPY) which only runs at configure time
# macOS: only in Contents/Resources (below); Contents/MacOS holds code alone, and codesign takes
# its folders with a dot in the name (booktypes/kalahari.base) for bundles and refuses them
if(NOT APPLE)
    add_custom_command(TARGET kalahari POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/resources"
            "$<TARGET_FILE_DIR:kalahari>/resources"
        COMMENT "Copying resources to output directory"
    )
endif()

# Platform-specific settings
if(WIN32)
    # Windows: GUI application (not console)
    set_target_properties(kalahari PROPERTIES WIN32_EXECUTABLE TRUE)

    # Unicode support
    target_compile_definitions(kalahari PRIVATE UNICODE _UNICODE)
elseif(APPLE)
    # macOS: Bundle structure
    set_target_properties(kalahari PROPERTIES MACOSX_BUNDLE TRUE)

    # macOS: Copy resources to bundle (OpenSpec #00029)
    add_custom_command(TARGET kalahari POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/resources"
            "$<TARGET_BUNDLE_CONTENT_DIR:kalahari>/Resources/resources"
        COMMENT "Copying resources to macOS bundle"
    )
endif()

# Copy Qt plugins after build (Windows/Linux/macOS)
# This fixes "no Qt platform plugin could be initialized" error
if(WIN32)
    # Windows: Copy Debug plugins from vcpkg_installed
    add_custom_command(TARGET kalahari POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/platforms"
            "$<TARGET_FILE_DIR:kalahari>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/styles"
            "$<TARGET_FILE_DIR:kalahari>/styles"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/imageformats"
            "$<TARGET_FILE_DIR:kalahari>/imageformats"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/tls"
            "$<TARGET_FILE_DIR:kalahari>/tls"
        # OpenSpec #00041: SQLite database support
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/Qt6/plugins/sqldrivers"
            "$<TARGET_FILE_DIR:kalahari>/sqldrivers"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/bin/libcrypto-3-x64.dll"
            "$<TARGET_FILE_DIR:kalahari>/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/bin/libssl-3-x64.dll"
            "$<TARGET_FILE_DIR:kalahari>/"
        # The libraries the plugins load (libjpeg of the JPEG plugin, libtiff, libwebp), which
        # nothing of the program links: without them the plugins do not load
        COMMAND ${CMAKE_COMMAND}
            "-DFROM_DIR=${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/$<IF:$<CONFIG:Debug>,debug,>/bin"
            "-DTO_DIR=$<TARGET_FILE_DIR:kalahari>"
            -P "${CMAKE_SOURCE_DIR}/cmake/CopyDlls.cmake"
        COMMENT "Copying Qt plugins, the libraries they load and OpenSSL DLLs to output directory"
    )
elseif(UNIX AND NOT APPLE)
    # Linux: Find Qt plugins directory dynamically
    # Check if using system Qt6 (from apt) - skip plugin copying in that case
    # System Qt6 knows where its plugins are at runtime via built-in paths
    if(USE_SYSTEM_PACKAGES)
        message(STATUS "Using system Qt6 - plugins handled by system at runtime (skipping copy)")
    else()
        # vcpkg on Linux places plugins in different locations depending on triplet:
        # - x64-linux-dynamic: lib/qt6/plugins/
        # - system Qt: lib/qt6/plugins/ or lib/x86_64-linux-gnu/qt6/plugins/
        #
        # Qt6_DIR points to: <prefix>/share/Qt6 (cmake config location)
        # Need to find: <prefix>/lib/qt6/plugins/ or <prefix>/plugins/

        # Get vcpkg installed directory (Qt6_DIR is <prefix>/share/Qt6)
        get_filename_component(_qt6_share_dir "${Qt6_DIR}" DIRECTORY)  # <prefix>/share
        get_filename_component(_qt6_prefix "${_qt6_share_dir}" DIRECTORY)  # <prefix>

        message(STATUS "Qt6_DIR: ${Qt6_DIR}")
        message(STATUS "Qt6 prefix (calculated): ${_qt6_prefix}")

        # Try common plugin locations (ordered by likelihood)
        set(_qt6_plugin_candidates
            "${_qt6_prefix}/Qt6/plugins"           # vcpkg x64-linux-dynamic actual location
            "${_qt6_prefix}/lib/qt6/plugins"       # vcpkg x64-linux-dynamic alternative
            "${_qt6_prefix}/plugins"               # some vcpkg configurations
            "${_qt6_prefix}/lib/plugins"           # fallback
            "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/lib/qt6/plugins"
            "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/plugins"
            # System Qt6 from apt (Ubuntu/Debian)
            "/usr/lib/x86_64-linux-gnu/qt6/plugins"
            "/usr/lib/qt6/plugins"
            "/usr/lib64/qt6/plugins"
        )

    set(_qt6_plugins_dir "")
    foreach(_candidate IN LISTS _qt6_plugin_candidates)
        message(STATUS "Checking Qt6 plugins at: ${_candidate}")
        if(EXISTS "${_candidate}/platforms")
            set(_qt6_plugins_dir "${_candidate}")
            message(STATUS "  -> Found platforms/ subdirectory!")
            break()
        endif()
    endforeach()

    if(_qt6_plugins_dir)
        message(STATUS "Using Qt6 plugins directory: ${_qt6_plugins_dir}")

        # REQUIRED: platforms plugin (application cannot start without it)
        if(EXISTS "${_qt6_plugins_dir}/platforms")
            add_custom_command(TARGET kalahari POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${_qt6_plugins_dir}/platforms"
                    "$<TARGET_FILE_DIR:kalahari>/platforms"
                COMMENT "Copying Qt6 platforms plugins"
            )
        else()
            message(FATAL_ERROR "Qt6 platforms plugin not found at ${_qt6_plugins_dir}/platforms - required for application to start")
        endif()

        # OPTIONAL: styles plugin (application works without it, just uses default style)
        if(EXISTS "${_qt6_plugins_dir}/styles")
            add_custom_command(TARGET kalahari POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${_qt6_plugins_dir}/styles"
                    "$<TARGET_FILE_DIR:kalahari>/styles"
                COMMENT "Copying Qt6 styles plugins"
            )
        else()
            message(STATUS "Qt6 styles plugin not found at ${_qt6_plugins_dir}/styles (optional, skipping)")
        endif()

        # OPTIONAL: imageformats plugin (application works without it, just limited image format support)
        if(EXISTS "${_qt6_plugins_dir}/imageformats")
            add_custom_command(TARGET kalahari POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${_qt6_plugins_dir}/imageformats"
                    "$<TARGET_FILE_DIR:kalahari>/imageformats"
                COMMENT "Copying Qt6 imageformats plugins"
            )
        else()
            message(STATUS "Qt6 imageformats plugin not found at ${_qt6_plugins_dir}/imageformats (optional, skipping)")
        endif()
    else()
        message(WARNING "Could not find Qt6 plugins directory!")
        message(WARNING "Searched locations:")
        foreach(_candidate IN LISTS _qt6_plugin_candidates)
            message(WARNING "  - ${_candidate}")
        endforeach()
        message(WARNING "Qt6_DIR: ${Qt6_DIR}")
        message(WARNING "VCPKG_TARGET_TRIPLET: ${VCPKG_TARGET_TRIPLET}")
        message(FATAL_ERROR "Qt6 plugins not found. Cannot build without platform plugin.")
    endif()
    endif()  # Close else() for USE_SYSTEM_PACKAGES
elseif(APPLE)
    # macOS: Plugins are embedded in .app bundle automatically by Qt
    # No manual copying needed
endif()

message(STATUS "Configured executable target: kalahari")
