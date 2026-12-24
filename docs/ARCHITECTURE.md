# Kalahari architecture

The map every change is designed against. Read it before a design document
(`docs/design/`) or code; change it in the same pull request as the code it describes.
`scripts/quality_gate.py` keeps it from going stale: a module folder or a coordinator that
is not named here fails the gate. Figures are of 2026-12-22 (branch of the SonarQube
clean-up, 848ed8cf).

## Modules

Headers in `include/kalahari/<module>/`, sources in `src/<module>/`, the same layout.

| Module | What it is | May include |
|---|---|---|
| `src/core/` | The book and everything that is not shown: project files (.klh, .kchapter), book types, settings, themes, icons, plugins, Python, logging | core |
| `src/editor/` | The text: the KML document model, reading and writing (KML, DOCX, Markdown, EPUB, PDF), layout, rendering, the editor widget `BookEditor` and its services (spelling, grammar, search, speech) | core, editor |
| `src/gui/` | The window: `MainWindow`, its coordinators, panels, dialogs, widgets, the Settings dialog | core, editor, gui |
| `src/mindmap/` | Mind maps, a module of its own on top of the window | core, editor, gui, mindmap |
| `src/timeline/` | Timelines and the plan chronology, a module of its own on top of the window | core, editor, gui, timeline |
| `src/bindings/` | The Python module `kalahari_api` (pybind11) | core |
| `src/main.cpp` | Starts the program, registers the modules | everything |

A module never includes a module that is not in its row (`#include <kalahari/<module>/...>`);
`include/kalahari/resources/` (generated icon data) is open to all. The window (`gui`) does not
know the modules `mindmap` and `timeline`: they register as editors of window kinds
(`core::IWindowEditorProvider`, `registerMindMapModule()` and `registerTimelineModule()` in
`main.cpp`), so that each could become an add-on.

Build targets do not follow the folders: the shared library `kalahari_core` (also used by the
Python module) holds `core/` and the document part of `editor/` (model, KML, readers and
writers); the executable `kalahari` holds `gui/`, the editor widget and its rendering,
`mindmap/`, `timeline/` and the `Q_OBJECT` singletons (ArtProvider, ThemeManager,
IconRegistry). Where a new file goes: `src/CMakeLists.txt`, next to similar files.

Old breaches, which may only go away (`tools/quality/baseline.json`, `module_includes`): six
files of `core/` include editor headers (`chapter_document.cpp`, `chapter_scenes.cpp`,
`project_manager_files.cpp`, `project_manager_older_books.cpp`, `settings_schema.cpp`,
`standalone_file.cpp`), and five of `editor/` include GUI helpers (`scaled_font.h`,
`flow_layout.h`, `annotation_colors.h`).

## Where things go

- **Data and rules** of the book go to `core` (or `editor` for the text): a class that can be
  tested without a window. A panel or a dialog only shows them and passes on what the user did.
- **A coordinator** (`src/gui/*_coordinator.cpp`) joins one feature to the window: it creates or
  receives the panel, registers the commands (`CommandRegistry`), connects the signals and calls
  the model. One feature, one coordinator; it gets what it needs through its constructor
  (`core::ProjectManager& book, CommandRegistry& commands` first, then the panels and functions).
- **`MainWindow`** creates the coordinators and hands them what they need. It holds no feature
  logic: work that it would do belongs to a coordinator or a model. Its lines of code may not grow
  (`main_window_nloc` in the baseline).
- **A panel** is a widget in `gui/panels/`, docked by `DockCoordinator`; a tab in the middle of
  the window comes through `DocumentWindows`.
- **A dialog** derives from `KalahariDialog`; its content scrolls in `FittingScrollArea`.
- **A setting**: its key and default in `core::settings_schema` (the one list of settings), its
  control on a page of the Settings dialog (`gui/settings/`), bound with `SettingsPage`; a panel or
  window with settings gets the gear button that opens the page
  (`SettingsCoordinator::openSettingsPage()`).
- **A colour**: a theme colour (`resources/themes/*.json`, section `editor` for the text;
  `ThemeManager::editorColor()`), changeable in Settings; `scripts/add_theme_color.py` adds one.
- **A user-visible text**: `tr()`, with a `//:` comment where the translator needs context.
- **Something shared by two places**: a function in `gui/utils/` or `core/`, a widget in
  `gui/widgets/` - written once, before the second copy would appear.

## Ready parts - check here before writing new ones

| Need | Use | Header |
|---|---|---|
| A dialog | `KalahariDialog` | `gui/dialogs/kalahari_dialog.h` |
| A message, question, error, typed text | `MessageDialog` (with copying to the clipboard) | `gui/dialogs/message_dialog.h` |
| Content that scrolls only on a small screen | `FittingScrollArea`, `HeightForWidthScrollArea` | `gui/widgets/` |
| A notice under the text (with Undo) | `StandaloneInfoBar::showNotice()` through `DocumentCoordinator::showNotice()` | `gui/widgets/standalone_info_bar.h` |
| A message across the text area | `InfoBar` | `gui/widgets/info_bar.h` |
| Icons, icon colours, actions | `core::ArtProvider` (`getIcon()`, `createAction()`) | `core/art_provider.h` |
| Settings | `core::SettingsManager` (`get<T>()`, `set<T>()`), keys in `core::settings_schema` | `core/settings_manager.h` |
| Themes and colours | `core::ThemeManager` (`getCurrentTheme()`, `editorColor()`) | `core/theme_manager.h` |
| Commands, menus, keys | `CommandRegistry` of the window (`window.commands()`), `CommandRegistrar`, `MenuBuilder` | `gui/command_registry.h` |
| A page of Settings | `SettingsPage` (controls bound to keys) | `gui/settings/settings_page.h` |
| Colour choice in Settings | `ColorConfigWidget` | `gui/widgets/color_config_widget.h` |
| A row that wraps, joined buttons, a collapsible section | `FlowLayout`, `SegmentedLayout`, `CollapsibleSection` | `gui/widgets/` |
| A folder, a path, a length, keys | `FolderField`, `PathLabel`, `LengthSpinBox`, `ShortcutRecorder` | `gui/widgets/` |
| The width of a border's line (a list with a width of its own in its place) | `LineWidthBox` | `gui/widgets/line_width_box.h` |
| The bar of commands over a tab | `CardBar` | `gui/widgets/card_bar.h` |
| Access keys, Tab focus, fonts, text flags, layouts, the colours of an item in its state | `gui/utils/` (`access_keys.h`, `tab_focus.h`, `scaled_font.h`, `text_flags.h`, `layout_utils.h`, `color_group.h`) | `gui/utils/` |
| Names of kinds of elements in sentences | `kind_names.h` | `gui/kind_names.h` |
| JSON fields, texts in several languages, paths with any characters, ZIP | `json_fields.h`, `localized_text.h`, `unicode_paths.h`, `zip_handles.h` | `core/` |
| The elements of a book in tree order | `core::allElementsIn()` | `core/element_tree.h` |
| Numbers in Roman numerals, written and read back | `core::romanNumeral()`, `core::romanNumberOf()` | `core/roman_numerals.h` |
| Logging | `core::Logger` | `core/logger.h` |

A new reusable part is a new row of this table, in the pull request that adds it.

## One owner for each piece of data

| Data | Owner | Stored in |
|---|---|---|
| The book: type, kinds, parts, elements, the Workshop | `core::ProjectManager` of the window (`window.book()`), model `core::BookProject` | the book's `.klh` file |
| The text of a chapter | `core::ChapterDocument`; open in an editor: `editor::KmlDocumentModel` | the chapter's `.kchapter` file (KML) |
| Versions of a text | `core::ChapterVersions` | `versions/` in the book's folder |
| Book types and kinds | `core::BookTypeRegistry` (shared by all windows: `ProjectManager::installedBookTypes()`) | packages; a book keeps copies in `types/` |
| Settings of the program | `core::SettingsManager` | `settings.json` in the user's configuration folder |
| Themes and their colours | `core::ThemeManager` | `resources/themes/*.json` and the user's changes in the settings |
| Commands and their keys | `CommandRegistry` of each window; the user's keys for all windows (`gui::applyCustomShortcuts()`) | the settings |
| Recent books | `core::RecentBooksManager` | the settings |
| Plugins | `core::PluginManager` | the user's plugins folder and the program's `plugins/` |
| Publishers' keys | `core::TrustedKeys` | built into the program (`trusted_keys.cpp`) |

A second copy of such data (a cache, a list kept in step by hand) needs its reason in the design
document; the owner tells the others of changes through signals.

## Coordinators of the book window

`MainWindow` (16 files `src/gui/main_window*.cpp`) creates these; each joins one feature to
the window.

| Coordinator | Feature |
|---|---|
| `annotations_coordinator.h` | annotations: commands, the frame of their text, the Annotations panel |
| `auto_correct_coordinator.h` | auto-correct as you type on and off |
| `book_dictionary_coordinator.h` | the book's dictionary: its tab, windows, commands |
| `book_export_coordinator.h` | File > Export (DOCX, PDF, Markdown, EPUB) and File > Print |
| `book_import_coordinator.h` | File > Import (DOCX, Markdown, plain text, Scrivener) |
| `book_search_coordinator.h` | Edit > Find in Book, the Search panel |
| `caption_coordinator.h` | numbered captions of the book |
| `card_names_coordinator.h` | names of the Workshop's cards in the book's dictionary |
| `cards_in_text_coordinator.h` | cards of characters, locations and items in the texts |
| `chapter_break_coordinator.h` | Book > Chapter Break |
| `clippings_coordinator.h` | clippings: cut to, insert, go back |
| `dock_coordinator.h` | docks and panels, their gears |
| `document_coordinator.h` | open, save, close; notices under the text |
| `edit_coordinator.h` | Undo, Redo, Cut, Copy, Paste, Delete, Select All on the element in focus |
| `field_coordinator.h` | fields of the texts, Insert > Date & Time |
| `figures_panel_coordinator.h` | the Images and Tables panel |
| `footnote_coordinator.h` | footnotes and endnotes |
| `footnotes_panel_coordinator.h` | the Footnotes panel |
| `go_to_coordinator.h` | Edit > Go To |
| `grammar_coordinator.h` | grammar as you type (LanguageTool) |
| `image_filter_coordinator.h` | Image > Filter > Same Filter for All Images |
| `material_list_coordinator.h` | lists of materials on their tabs |
| `navigator_coordinator.h` | the Navigator panel |
| `paragraph_marks_coordinator.h` | paperclips of paragraphs linked with materials |
| `plot_board_coordinator.h` | the plot board on its tab |
| `plugin_coordinator.h` | commands and panels of plugins |
| `repetitions_coordinator.h` | repetitions of words: panel, marks, Next |
| `settings_coordinator.h` | the Settings dialog, opening it at a page |
| `special_character_coordinator.h` | Insert > Special Character, Quick Character |
| `spelling_coordinator.h` | spelling as you type: dictionaries and languages |
| `spelling_panel_coordinator.h` | the Spelling and Grammar panel |
| `style_coordinator.h` | paragraph styles of the book |
| `versions_coordinator.h` | versions of the texts: Save Version, comparing |
| `writing_stats_coordinator.h` | statistics and goals of writing, the statistics bar |

Besides them: `CommandRegistrar` and `IconRegistrar` (commands and icons at start),
`DiagnosticController` (diagnostic mode), `DocumentWindows` (tabs and windows of texts),
`MenuBuilder` and `ToolbarManager` (menus and toolbars from the commands).

Several book windows can be open: each has its own `ProjectManager` and `CommandRegistry`
(`MainWindow::windows()`); settings are applied in every window
(`SettingsCoordinator::coordinators()`).

## Plugins

Plugins implement the interfaces of `core/extension_points.h` (exporter, importer, panel,
commands, assistant), registered in `ExtensionPointRegistry`; Python plugins go through
`core::PythonPlugin` and `core::PluginManager`; their signatures are checked against
`core::TrustedKeys`. Events between the program and plugins: `core::EventBus`.

## Not allowed

- **A new singleton.** The 14 there are (`getInstance()`, baseline `singletons`) stay; a new
  shared object is created by its owner and passed through constructors.
- **`QSettings`.** Settings go through `SettingsManager` and `settings_schema`.
- **`QMessageBox`, `QInputDialog` and other ready dialogs of Qt** - `MessageDialog` and
  `KalahariDialog`; only the system's windows for choosing files and folders stay.
- **Copying code between panels or dialogs** - a shared part (table above); duplicated new code
  over 1 % fails the gate.
- **Logic in `MainWindow`** or in a panel - in a model or a coordinator.
- **A new bar in the window** - notices go to the existing notice bar under the text
  (`showNotice()`); the top of the window is kept for the statistics bar.
- **Literal colours and texts in the UI** - theme colours and `tr()` (`.claude/rules/patterns.md`).
- **A file over the limits** of `docs/QUALITY_GATE.md` (2000 lines of code, complexity 200,
  functions: cognitive 15, cyclomatic 10, 7 parameters, 200 lines).
