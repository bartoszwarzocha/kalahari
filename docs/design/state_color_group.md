# The colours of an item in its state, in one function

**Status:** Draft
**Author:** thread "Poprawić 12 160 uwag SonarQube" (step 2 of the plan of 2026-12-23), 2026-12-24
**Mockup:** none
**Review:** <filled in by the review: verdict, who reviewed, date, link>

## 1. Goal

Four item delegates of the window choose the colour group of the palette (disabled, active,
inactive) from the state of the item they draw, each with its own copy of the same function.
The user asked for consistent code without repetitions (2026-12-23); the coordinator chose to
remove this repetition in step 2 (2026-12-24). The writer sees no change: the colours stay
exactly as they are.

## 2. Place in the architecture

Module `gui` (`gui/utils/`, the helpers shared by panels, dialogs and widgets: "Something
shared by two places" in `docs/ARCHITECTURE.md`). No data and no owner: a pure function of a
`QStyle::State`. Nothing is saved in the book's files or the settings.

## 3. Reused parts

- The four copies it replaces, checked in the code of 237bdb8c: `colorGroupOf(QStyle::State)` in
  `src/gui/panels/navigator_tree.cpp`, `src/gui/settings/shortcuts_page_list.cpp` and
  `src/gui/widgets/character_grid.cpp` (anonymous namespaces), and the private static
  `material_list::TileDelegate::groupOf(const QStyleOptionViewItem&)`
  (`include/kalahari/gui/panels/detail/material_list_views.h`). All four give
  `QPalette::Disabled` without `State_Enabled`, else `Active` with `State_Active`, else
  `Inactive`; two of them write `QPalette::Normal`, which Qt defines as `Active`.
- The form of the existing helpers of `gui/utils/`, e.g. `utils::textFlags()`
  (`gui/utils/text_flags.h`): a free function in `kalahari::gui::utils`, a header and a source,
  a test of its own.

## 4. New classes

| Class | File | Single responsibility | Expected size (lines of code) |
|---|---|---|---|
| none: one free function `utils::colorGroupOf(QStyle::State)` | `include/kalahari/gui/utils/color_group.h`, `src/gui/utils/color_group.cpp` | The colour group of the palette for an item in a state | about 10 and 10 |

No new singleton; no dependencies.

## 5. Changed files

| File | What changes | Lines of code now -> after |
|---|---|---|
| `src/gui/panels/navigator_tree.cpp` | its copy removed, `utils::colorGroupOf()` used | 283 -> 278 |
| `src/gui/settings/shortcuts_page_list.cpp` | the same | 425 -> 420 |
| `src/gui/widgets/character_grid.cpp` | the same | 257 -> 251 |
| `src/gui/panels/material_list_views.cpp` | `TileDelegate::groupOf()` removed, `utils::colorGroupOf(option.state)` used | 349 -> 344 |
| `include/kalahari/gui/panels/detail/material_list_views.h` | the declaration of `groupOf()` removed | 69 -> 68 |
| `src/CMakeLists.txt`, `tests/CMakeLists.txt` | the new source and its test, next to `text_flags.cpp` | +1, +2 |
| `docs/ARCHITECTURE.md` | `color_group.h` in the row of `gui/utils/` of the ready parts | +0 (the row grows) |

No file goes over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not change.

## 6. Connections

The delegates call `utils::colorGroupOf(option.state)` in their `paint()` (navigator tree,
list of shortcuts, character grid, tiles of the materials' lists); the function calls
nothing. No signals.

## 7. Settings, colours and the gear button

None: the colours stay those of the palette and of the themes; no setting, no theme colour,
no gear button.

## 8. Keyboard

None: nothing is done by the user.

## 9. Tests

`tests/gui/test_color_group.cpp`: the three groups (a disabled item, also when active; an
active one; an enabled, inactive one), which covers every line of the new source. The
existing tests of the navigator, the shortcuts page, the character grid and the materials'
lists keep checking the four delegates; the whole suite runs once, in step 3 of the plan.

## 10. Rejected alternatives

- A function in an existing header: `gui/utils/` has no header about palettes or states, and
  `kalahari_style.h` is the class of the program's style, not a home for helpers of delegates.
- Keeping the four copies: the same rule written four times, which the user asked to remove.
- A shared base class of the four delegates: all four derive from `QStyledItemDelegate`
  (`CountDelegate`, `NameDelegate`, `CharacterCellDelegate`, `TileDelegate`), but they share
  nothing else; a class between them only for a pure function of a state would tie four
  unrelated delegates together.

## Files

- `include/kalahari/gui/utils/color_group.h`
- `src/gui/utils/color_group.cpp`
