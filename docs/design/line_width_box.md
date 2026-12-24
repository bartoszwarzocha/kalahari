# The list of the widths of a border's line, in one widget

**Status:** Approved
**Author:** thread "Poprawić 12 160 uwag SonarQube" (step 2 of the plan of 2026-12-23), 2026-12-24
**Mockup:** none
**Review:** approved - review thread "Sprawdzić projekt wspólnej funkcji kolorów", 2026-12-24, [project thread](https://claude.ai/code/project/chan_01DwhKYSCXto9UcW9aFD3UW4?thread=cmsg_01DwhKYSCXto9UcW9aFD3UW4Ec7gUori3TRvCs1oMCNSyC). Checked on cea11f0e:
the two copies have the same nine widths, the same text and the same insertion in place
(`image_properties_dialog.cpp:119/150-154/708-717/760-765/1275-1278`,
`table_dialogs.cpp:88/163-168/1076-1092/1134-1137`); the only difference is the match, and
the table's tolerance gives the image's list the same result: the dialog gets its image from
`BookEditor::imagePropertiesData()` (`book_editor_images.cpp:507-516`, `imageAt()`, which
returns `normalizedImage()`, `text_images.cpp:235`), and its own changes go through
`normalizedImage()` again (`image_properties_dialog.cpp:684`, `image_properties_dialog_size.cpp`),
so the width is always in hundredths (`text_images.cpp:115-119/427`), and two hundredths that
differ are at least 0.01 pt apart. No such widget in `gui/widgets/` or `docs/ARCHITECTURE.md`
yet; `QComboBox` as the base keeps the tests that find the lists; module, name, form and test
fit. Note for the code, not a change of the design: `setLineWidth()` changes the current
index, so `lineWidthChanged` may come from it as well; both callers are safe as today (the
image's window ignores it while `m_updating`, the table's window sets the width before it
connects the signal) - keep that order in the table's window. The checklist of
`docs/design/README.md` is met.

## 1. Goal

The Image Properties window and the Table Properties window each build the same list of the
widths of a border's line: the same nine widths, the same text of a width and the same way of
putting a width of its own in its place among them. The user asked for consistent code without
repetitions (2026-12-23); the coordinator chose to remove this repetition in step 2
(2026-12-24). The writer sees the same lists in both windows as today (section 3).

## 2. Place in the architecture

Module `gui`, a widget of `gui/widgets/` ("Something shared by two places" in
`docs/ARCHITECTURE.md`), used by two dialogs of `gui/dialogs/`. It holds no data of the book:
the width belongs to the image (`editor::ImageProperties::borderWidth`) and to the table
(`editor::TableBorders::width`); the dialogs read it from the widget and write it to their data
as they do now. Nothing changes in the book's files or the settings.

## 3. Reused parts

- The two copies it replaces, checked in the code of 8730195f:
  - `src/gui/dialogs/image_properties_dialog.cpp`: `LINE_WIDTHS` (line 119), `lineWidthText()`
    (lines 150-154, context `ImagePropertiesDialog`), the filling of `m_lineWidth` with a width
    of its own in its place (lines 708-717), the reading of the chosen width (lines 760-765) and
    the choice of the image's width in `refreshBorderPage()` (lines 1275-1278);
  - `src/gui/dialogs/table_dialogs.cpp`: `LINE_WIDTHS` (line 88), `lineWidthText()` (lines
    163-168, context `TablePropertiesDialog`), the filling and the choice (lines 1076-1092), the
    reading (lines 1134-1137).
  Both have the widths 0.25, 0.5, 0.75, 1, 1.5, 2.25, 3, 4.5 and 6 points (as Word has them),
  write a width as "%1 pt" with `QLocale().toString(points, 'g', 3)`, and put a width that is
  not in the list among the others in its place.
- One difference: the table's window takes a width within 0.005 pt of one of the list as that
  one (`SAME_WIDTH`, `table_dialogs.cpp:85`), the image's window only an equal one
  (`findData()`). The widget takes the table's rule, and the image's list stays the same: the
  width of an image is always rounded to hundredths of a point when it is read from the text or
  from KML (`normalizedImage()`, `src/editor/text_images.cpp:427`, `hundredths()` at lines
  115-119), and the widths of the list are hundredths too, so two of them that differ differ by
  0.01 pt or more - an image's width within 0.005 pt of a width of the list is that width.
  `SAME_WIDTH` stays in `table_dialogs.cpp` for the widths of the columns (line 1233).
- `QComboBox`, which the two windows use now: the widget is one, so the tests that find the
  lists as `QComboBox` by their labels ("&Width", "W&idth") and read their items keep working.
- The form of the existing widgets of `gui/widgets/`, e.g. `LengthSpinBox`
  (`gui/widgets/length_spin_box.h`): a class in `kalahari::gui` derived from the Qt widget it
  extends, its texts in its own translation context.

## 4. New classes

| Class | File | Single responsibility | Expected size (lines of code) |
|---|---|---|---|
| `LineWidthBox` (derives from `QComboBox`) | `include/kalahari/gui/widgets/line_width_box.h`, `src/gui/widgets/line_width_box.cpp` | The list of the widths of a border's line, in points, with a width of its own in its place | about 20 and 40 |

Its parts: the nine widths (`LINE_WIDTHS`, in the source), `setLineWidth(double points)` (the
width of the list within 0.005 pt, or a width of its own put in its place), `lineWidth()` (the
chosen width), and the signal `lineWidthChanged(double points)` when the chosen width changes.
The names are not `width()`/`setWidth()`, which `QWidget` has for its size. No new singleton;
no dependencies.

## 5. Changed files

| File | What changes | Lines of code now -> after |
|---|---|---|
| `src/gui/dialogs/image_properties_dialog.cpp` | `LINE_WIDTHS`, `lineWidthText()` and the filling removed; `m_lineWidth` is a `LineWidthBox`, `setLineWidth()` at the start and in `refreshBorderPage()`, `lineWidthChanged` read | 1138 -> about 1125 |
| `include/kalahari/gui/dialogs/image_properties_dialog.h` | `m_lineWidth` of type `LineWidthBox*` | 210 -> 210 |
| `src/gui/dialogs/table_dialogs.cpp` | the same | 1077 -> about 1060 |
| `include/kalahari/gui/dialogs/table_dialogs.h` | the same | 181 -> 181 |
| `src/CMakeLists.txt`, `tests/CMakeLists.txt` | the new source and header next to `length_spin_box`, and its test | +2, +3 |
| `translations/kalahari_pl.ts` | "%1 pt" of the two windows becomes one text of `LineWidthBox`, with the same translation | -1 message |
| `docs/ARCHITECTURE.md` | a row "The width of a border's line" in the table of ready parts | +1 |

No file goes over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not change.

## 6. Connections

The Border page of the Image Properties window and the Borders tab of the Table Properties
window create a `LineWidthBox`, give it the width of the image or the table
(`setLineWidth()`), and on `lineWidthChanged` write the width to their data as their
`currentIndexChanged` handlers do now (the image's window still ignores it while it refreshes
its pages, `m_updating`). The widget calls nothing of the program.

## 7. Settings, colours and the gear button

None: no setting, no theme colour, no gear button.

## 8. Keyboard

As today: a list reached by its label's access key ("&Width" in the image's window, "W&idth"
in the table's) and by Tab, chosen with the arrow keys.

## 9. Tests

`tests/gui/test_line_width_box.cpp`: the nine widths and their texts; a width of the list
chosen exactly and within 0.005 pt; a width of its own put in its place between its
neighbours ("2 pt" between "1.5 pt" and "2.25 pt"), below the first and above the last;
`lineWidthChanged` when the writer chooses another width - every line of the new source. The
existing tests of the two windows (`test_image_properties_dialog.cpp:858` and `:910`,
`test_table_dialogs.cpp:686-736`) keep checking their lists; the whole suite runs once, in
step 3 of the plan.

## 10. Rejected alternatives

- A function that fills a `QComboBox` (in `gui/utils/`): the windows would still read the width
  from the item data and find their width in the list each by itself; the widget keeps the list
  and its reading in one place.
- The widths in `editor` beside `TableBorders`: they are what the windows offer, not a rule of
  the book's data; an image's or a table's width may be any other.
- The image window's exact match for both: a width read from a file is a `double`, and the
  table's window already takes a width within 0.005 pt as the same; an exact match would make
  a width such as 0.7500001 an entry of its own.
- Keeping the copies: the same list written twice, which the user asked to remove.

## Files

- `include/kalahari/gui/widgets/line_width_box.h`
- `src/gui/widgets/line_width_box.cpp`
