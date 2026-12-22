# <Feature name>

**Status:** Draft
**Author:** <thread or person>, <date>
**Mockup:** <link to the approved mockup, or "none" for a feature without a new look>
**Review:** <filled in by the review: verdict, who reviewed, date, link>

Copy this file to `docs/design/<feature_name>.md` and fill in every section; write "none" where
a section does not apply, never leave it out (`scripts/quality_gate.py` checks the headings).
Keep it short: a design is read in a few minutes. Check every name against the code and
`docs/ARCHITECTURE.md` before writing it down.

## 1. Goal

What the writer gains, in two or three sentences; the user's request or the plan item it comes
from.

## 2. Place in the architecture

The module (`core`, `editor`, `gui`, `mindmap`, `timeline`), the owner of the data
(`docs/ARCHITECTURE.md`, "One owner for each piece of data"), and what is saved in the book's
files (`.klh`, `.kchapter`) or the settings. A change of a file format says how older books are
read.

## 3. Reused parts

The ready parts of `docs/ARCHITECTURE.md` this feature uses, and what it does not write again
because it exists (name the class or function you checked).

## 4. New classes

| Class | File | Single responsibility | Expected size (lines of code) |
|---|---|---|---|

No new singleton; dependencies come through constructors.

## 5. Changed files

| File | What changes | Lines of code now -> after |
|---|---|---|

No file goes over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not grow.

## 6. Connections

Who creates whom and who calls whom: the coordinator, the panel or dialog, the model; signals
between them. A short list or a small table, no code.

## 7. Settings, colours and the gear button

New settings (key, default, page of the Settings dialog), new theme colours (both themes), the
gear button of the panel or dialog.

## 8. Keyboard

How every action of the feature is done from the keyboard while writing: keys, access keys,
Tab order. Keys that Qt sets differently on different systems are set explicitly.

## 9. Tests

What the tests check (model and window), and how the new and changed lines reach at least
90 % coverage.

## 10. Rejected alternatives

Other ways considered, and why not.

## Files

Every file the feature adds under `src/` and `include/`, one path per line in backticks; the
quality gate accepts a new file only when an approved design lists it.

- `include/kalahari/<module>/<file>.h`
- `src/<module>/<file>.cpp`
