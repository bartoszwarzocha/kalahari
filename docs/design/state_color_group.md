# The colours of an item in its state, in one function

**Status:** Draft
**Author:** thread "Poprawić 12 160 uwag SonarQube" (step 2 of the plan of 2026-12-23), 2026-12-24
**Mockup:** none
**Review:** changes requested - review thread "Sprawdzić projekt wspólnej funkcji kolorów", 2026-12-24, [project thread](https://claude.ai/code/project/chan_01DwhKYSCXto9UcW9aFD3UW4?thread=cmsg_01DwhKYSCXto9UcW9aFD3UW4Ec7gUori3TRvCs1oMCNSyC). Checked on 0a342be4:
- Confirmed: the four copies give the same group for every state (`navigator_tree.cpp:63`,
  `shortcuts_page_list.cpp:119`, `character_grid.cpp:41`, `material_list_views.cpp:217`;
  `QPalette::Normal` equals `Active`); `docs/ARCHITECTURE.md` and `include/kalahari/gui/utils/`
  have no such part yet; the place, the name and the form (like `text_flags.h`, with its
  test and the two entries of `tests/CMakeLists.txt`) fit; the planned test covers both
  branches of the new source.
- To change: two more delegates choose the group from the same state with the same rule
  without its first branch: `src/gui/panels/writing_stats_panel.cpp:143` and
  `src/gui/dialogs/version_history_dialog.cpp:96` (`State_Active` ? `Active` : `Inactive`).
  Section 3 says "four copies" and does not name them. Add them to sections 3 and 5 and use
  `utils::colorGroupOf()` there too (it differs only for a disabled item, which then gets the
  colours of the disabled group, as in the other four), or say in section 10 why they keep
  their own rule. Checked and left as they are, rightly: `kalahari_style.cpp:91/257/333`,
  `card_fields_dialog.cpp:100` and `panel_tab_bar.cpp:390` choose only between enabled and
  disabled, with no inactive group.

## 1. Goal

Six item delegates of the window choose the colour group of the palette (disabled, active,
inactive) from the state of the item they draw, each with its own copy of the same rule.
The user asked for consistent code without repetitions (2026-12-23); the coordinator chose to
remove this repetition in step 2 (2026-12-24). The writer sees no change: the colours stay
exactly as they are (section 3: no item of the two delegates without the disabled branch is
ever disabled).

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
- Two more copies of the same rule without its first branch (`State_Active` ? `Active` :
  `Inactive`), inline in `paint()`: `ViewDelegate::paintTexts()` of the list of the views of
  the statistics (`src/gui/panels/writing_stats_panel.cpp:143`) and
  `VersionRowDelegate::paint()` of the list of versions
  (`src/gui/dialogs/version_history_dialog.cpp:96`). They take the same function: it differs
  only for a disabled item, and none of theirs is ever disabled - both lists are
  `QListWidget`s whose items are made with the default flags (`new QListWidgetItem`,
  `writing_stats_panel.cpp:592`, `version_history_dialog.cpp:528`, no `setFlags()`), and no
  code disables the lists, the panel of the statistics or the dialog of the versions (searched
  for `setEnabled`/`setDisabled` in `src/gui`). A list disabled one day would then show the
  colours of the disabled group, as the other four do.
- Left as they are (they choose only between enabled and disabled, with no inactive group):
  `kalahari_style.cpp:91/257/333`, `card_fields_dialog.cpp:100`, `panel_tab_bar.cpp:390`.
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
| `src/gui/panels/writing_stats_panel.cpp` | `utils::colorGroupOf(option.state)` instead of its own rule | 599 -> 598 |
| `src/gui/dialogs/version_history_dialog.cpp` | the same | 727 -> 726 |
| `src/CMakeLists.txt`, `tests/CMakeLists.txt` | the new source and its test, next to `text_flags.cpp` | +1, +2 |
| `docs/ARCHITECTURE.md` | `color_group.h` in the row of `gui/utils/` of the ready parts | +0 (the row grows) |

No file goes over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not change.

## 6. Connections

The delegates call `utils::colorGroupOf(option.state)` in their `paint()` (navigator tree,
list of shortcuts, character grid, tiles of the materials' lists, list of the views of the
statistics, list of versions); the function calls nothing. No signals.

## 7. Settings, colours and the gear button

None: the colours stay those of the palette and of the themes; no setting, no theme colour,
no gear button.

## 8. Keyboard

None: nothing is done by the user.

## 9. Tests

`tests/gui/test_color_group.cpp`: the three groups (a disabled item, also when active; an
active one; an enabled, inactive one), which covers every line of the new source. The
existing tests of the navigator, the shortcuts page, the character grid, the materials'
lists, the statistics and the versions keep checking the six delegates; the whole suite runs once, in step 3 of the plan.

## 10. Rejected alternatives

- A function in an existing header: `gui/utils/` has no header about palettes or states, and
  `kalahari_style.h` is the class of the program's style, not a home for helpers of delegates.
- Keeping the copies: the same rule written six times, which the user asked to remove.
- Keeping the rule without the disabled branch in the two lists: it gives the same colours
  today (section 3) and would be a second rule for the same question.
- A shared base class of the six delegates: all derive from `QStyledItemDelegate`
  (`CountDelegate`, `NameDelegate`, `CharacterCellDelegate`, `TileDelegate`, `ViewDelegate`,
  `VersionRowDelegate`), but they share nothing else; a class between them only for a pure
  function of a state would tie six unrelated delegates together.

## Files

- `include/kalahari/gui/utils/color_group.h`
- `src/gui/utils/color_group.cpp`
