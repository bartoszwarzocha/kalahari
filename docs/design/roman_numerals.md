# Roman numerals in one place

**Status:** Draft
**Author:** thread "Poprawić 12 160 uwag SonarQube" (step 2 of the plan of 2026-12-23), 2026-12-24
**Mockup:** none
**Review:** changes requested - review thread "Sprawdzić projekt wspólnej funkcji kolorów", 2026-12-24, [project thread](https://claude.ai/code/project/chan_01DwhKYSCXto9UcW9aFD3UW4?thread=cmsg_01DwhKYSCXto9UcW9aFD3UW4Ec7gUori3TRvCs1oMCNSyC). Checked on 0b89431a:
- Confirmed: both copies have the same 13 numerals and the same loop and differ only in the
  letter case (`book_type_package.cpp:63`, `text_lists.cpp:36-55/325-339`); the titles write
  1 to 3999 in numerals and other numbers in digits (`book_type_package.cpp:332`); the lists
  write up to `MAX_LIST_NUMBER` (32767, `text_lists.h:65`), so `romanNumeral()` must not stop
  at 3999 - the design keeps that (4000 as "MMMM"); the reading of the lists takes a text that
  `listNumberFromText()` has already put in small letters, gives none for an empty text, for 0
  and for a text not written back the same, and stops adding above the bound - the same in the
  design. `core` is the right module, the name and the form fit `core/`.
- To change 1: a third copy of the same rule is not named. `romanValue()` in
  `src/editor/rtf_reader_paragraphs.cpp:38` reads a Roman number (its own table of the seven
  numerals, from the right) for the first number of an RTF list (`numberFrom()`, line 84). It
  is more lenient than the lists: it takes "iiii" or "ic" and has no bound (the caller clamps to
  `MAX_LIST_NUMBER`, line 91). Name it in section 3 and either use
  `core::romanNumberOf(number, MAX_LIST_NUMBER)` there - and say what changes: a number not
  written the usual way, or above 32767, then counts as letters, and add that to the tests of
  the RTF reader - or say in section 10 why it keeps its own reading.
- To change 2: section 5 should say that `listNumberText()` keeps its branch for numbers below
  1 (it writes them in digits, `text_lists.cpp:327-329`), because `romanNumeral()` gives an
  empty text for them; otherwise "0" and "-3" in a Roman list would become empty.
- Name also, in the places left as they are: the pattern of a Roman number of the titles of
  imported texts (`text_reader.cpp:148`, I to MMMCMXCIX), the page pattern of the PDF preview
  (`pdf_preview_panel.cpp:278`) and the Roman months of the timelines
  (`story_time_parse.cpp:57-69`, a table of words, not numbers); none of them writes or reads
  a number with the numerals, so they stay.

## 1. Goal

The program writes numbers in Roman numerals in two places, each with its own table of the
numerals and its own loop: the titles of the elements of a book ("Chapter XIV") and the numbers
of lists, footnotes and fields ("xiv."). The lists also read them back. The user asked for
consistent code without repetitions (2026-12-23); the coordinator chose to remove this
repetition in step 2 (2026-12-24). The writer sees no change: every number is written and
read as it is today.

## 2. Place in the architecture

Module `core`: the book types (`core/book_type_package.cpp`) need it, and `core` may include
only `core`; `editor` (the lists) may include `core`. No data and no owner: pure functions of a
number and of a text. Nothing is saved in the book's files or the settings.

## 3. Reused parts

- The two copies it replaces, checked in the code of 448fbadb:
  - `toRoman(int)` in the anonymous namespace of `src/core/book_type_package.cpp:63`, a table
    `std::pair<int, const char*>` of the 13 numerals in capitals, used by
    `ElementKind::defaultTitle()` (`book_type_package.cpp:332`) for numbers 1 to 3999;
  - the table `RomanNumeral`/`ROMAN_NUMERALS` of the same 13 numerals in small letters
    (`src/editor/text_lists.cpp:36-55`), with the writing in `listNumberText()`
    (`text_lists.cpp:325-339`, capitals by `toUpper()` for `UpperRoman`) and the reading
    `romanNumberOf()` (`text_lists.cpp:365-383`, used by `listNumberFromText()`, numbers up to
    `MAX_LIST_NUMBER`, only a text that is written back the same).
  Both write the same numerals from the largest down; they differ only in the letter case.
- Footnotes (`text_footnotes.cpp:56-59`) and fields (`text_fields.cpp:68`) already write their
  Roman numbers through `listNumberText()`, so they need no change.
- A third reading, with a rule of its own: `romanValue()` of the RTF reader
  (`src/editor/rtf_reader_paragraphs.cpp:38`, used by `numberFrom()` at line 84) gives the start
  of a list of another program from the mark of its first item ("iv."). It adds and subtracts
  the values of the letters in any order, so it also takes marks the program never writes
  ("iiii" is 4, "ic" is 99), and a start above `MAX_LIST_NUMBER` is cut to it (line 91). It
  stays as it is: section 10.
- Left as they are, because they only recognise a Roman number in a text and do not write it or
  read its value: the pattern in the titles of the plot board (`plot_board_titles.cpp:37`,
  `[IVXLCDM]+`), the pattern of the titles of chapters in an imported plain text
  (`text_reader.cpp:148`, I to MMMCMXCIX), the pattern of the first page of a range in the
  preview of a PDF (`pdf_preview_panel.cpp:278`, `[ivxlcdm]+`), the months written as Roman
  numbers i to xii among the names of the months of the timeline (`story_time_parse.cpp:57-69`),
  and the names of the formats in DOCX, EPUB, RTF, Markdown and the clipboard.
- The form of the existing helpers of `core/`, e.g. `core/access_keys.h`: free functions in
  `kalahari::core`, a header and a source, a test of their own (`tests/core/test_access_keys.cpp`);
  a named constant beside them, as in `core/typographic_characters.h`.

## 4. New classes

| Class | File | Single responsibility | Expected size (lines of code) |
|---|---|---|---|
| none: two free functions `core::romanNumeral(int)` and `core::romanNumberOf(QStringView, int largest)`, and the constant `core::LARGEST_ROMAN_NUMBER` (3999, the largest number written without a bar over the numerals) | `include/kalahari/core/roman_numerals.h`, `src/core/roman_numerals.cpp` | Numbers written in Roman numerals and read back | about 12 and 35 |

`romanNumeral()` writes in capitals and gives an empty text for 0 and below.
`romanNumberOf()` reads capitals or small letters from the largest numerals down, and gives
none for a text that is not a number as `romanNumeral()` writes it, or that is above
`largest` - the bound the lists already have, which also keeps a very long text from being
written back. No new singleton; no dependencies.

## 5. Changed files

| File | What changes | Lines of code now -> after |
|---|---|---|
| `src/core/book_type_package.cpp` | `toRoman()` removed; `defaultTitle()` calls `romanNumeral()` and names its bound `LARGEST_ROMAN_NUMBER` | 390 -> about 379 |
| `src/editor/text_lists.cpp` | `RomanNumeral`, `ROMAN_NUMERALS`, the loop of `listNumberText()` and `romanNumberOf()` removed; `listNumberText()` takes `romanNumeral()` (small letters by `toLower()`) and keeps its branch for numbers below 1, which it writes in digits (`text_lists.cpp:327-329`; `romanNumeral()` gives an empty text there); `listNumberFromText()` takes `core::romanNumberOf(written, MAX_LIST_NUMBER)` | 632 -> about 590 |
| `src/CMakeLists.txt`, `tests/CMakeLists.txt` | the new source (in `kalahari_core`, next to `book_type_package.cpp`) and its test | +1, +1 |
| `docs/ARCHITECTURE.md` | a row "Roman numerals" in the table of ready parts | +1 |

No file goes over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not change.

## 6. Connections

`ElementKind::defaultTitle()` calls `core::romanNumeral()`; `editor::listNumberText()` calls
`core::romanNumeral()`, and `editor::listNumberFromText()` calls `core::romanNumberOf()`. The
functions call nothing of the program. No signals.

## 7. Settings, colours and the gear button

None: no setting, no theme colour, no gear button.

## 8. Keyboard

None: nothing is done by the user.

## 9. Tests

`tests/core/test_roman_numerals.cpp`: writing (1, 4, 9, 14, 1990, 3999, 4000 as "MMMM", 0 and
below empty), reading in both letter cases, a text that is not written back the same ("iiii",
"vx"), an empty text, a number above `largest`, and a very long text of "M" - every line of the
new source. The existing tests of the lists (`tests/editor/test_text_lists.cpp`, Roman numbers
written and read) and of the titles of the book types keep checking both callers; the whole
suite runs once, in step 3 of the plan.

## 10. Rejected alternatives

- A function in an existing header of `core/`: none is about numbers written in words or
  numerals (`typographic_characters.h` holds characters, `localized_text.h` texts in several
  languages), and `book_type_package.h` is the model of the book types, which the lists have no
  reason to include.
- Only the writing in `core`, the reading left in `text_lists.cpp`: the reading needs the table
  of the numerals, which would then stay written twice.
- One function with a parameter for the letter case: the capitals are the form of the numerals;
  the lists' small letters are one `toLower()` where the lists choose their format.
- Keeping the copies: the same table and loop written twice, which the user asked to remove.
- `core::romanNumberOf()` also in the RTF reader (`romanValue()`): the program's reading takes
  only a number as the program writes it, so a mark of another file such as "iiii." would become
  a list of letters from "a." instead of a list from "iv.", and a start above 32767 would no
  longer be cut to 32767. The step 2 of the plan does not change what the program does; the RTF
  reader's rule is a different one (any letters, in any order, of a file the program did not
  write), not a copy of the table, so it stays and its tests (`tests/editor/test_rtf_reader.cpp`,
  a list from "IV") stay as they are.

## Files

- `include/kalahari/core/roman_numerals.h`
- `src/core/roman_numerals.cpp`
