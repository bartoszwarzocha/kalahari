# The spell check's suggestions in a file of their own

**Status:** Approved
**Author:** thread "Uprościć zawiłe funkcje (stary dług SQ)", 2026-12-22
**Mockup:** none
**Review:** approved by the thread of the quality gates (not the author), 2026-12-22,
[thread](https://claude.ai/code/project/chan_01DwhKYSCXto9UcW9aFD3UW4?thread=cmsg_01DwhKYSCXto9UcW9aFD3UW4WJNzx6WaY3gXkAdwtSDSz9).
Every point of the list in `README.md` holds for the design and for the code of 4cce62dc:
one owner (`SpellCheckService`), module `editor` with `core` only, the existing split and
`detail/` header reused, the files under the limits (lizard: 348 lines of code and
complexity 84 in the new file, 330 and 108 left in `spell_check_service.cpp`), no function
over a limit, no finding of clang-tidy 22.1.8 with the whole SonarQube profile on the changed
lines, and the new file's lines 93 % covered by `test_spell_check_service.cpp` alone (gcov).
Written after the code, before the gate reached its branch. Two moved lines (167 and 186 of
the new file) are longer than the 100 columns of `.clang-format`, as they were before.

## 1. Goal

Nothing changes for the writer. `src/editor/spell_check_service.cpp` reached a cyclomatic
complexity of 201 (SonarQube `cxx:FileComplexity`, limit 200) when the recursion between
`findSuggestions()` and `onSuggestionsFound()` was removed (`answerWaiting()`, commit
732ba1bf). The file held two subjects: checking the words of a text, and finding the
suggestions for a wrong word. The suggestions move to a file of their own.

## 2. Place in the architecture

Module `editor`, class `SpellCheckService` (unchanged API; the owner of the dictionaries and
of the suggestions kept for the words asked). Nothing is saved in the book's files or the
settings.

## 3. Reused parts

- The split of `SpellCheckService` into files of one subject that already exists:
  `spell_check_dictionaries.cpp` (the dictionary files, the one in use) and
  `spell_check_user_dictionary.cpp` (the user dictionary, the ignored words), sharing
  `include/kalahari/editor/detail/spell_check_internal.h`.
- `spell_check::folderOf()`, `hunspellPath()`, `hunspellMutex()` of that header.
- `SpellCheckService::askedWord()` (the word as the dictionary is asked) now also in place of
  three copies of its replacement of the apostrophe in `stems()`, `relatedForms()`,
  `isWordCorrect()`.
- `core/typographic_characters.h`: gets `TYPOGRAPHIC_APOSTROPHE`, used by the spell check and
  `search_forms.cpp` in place of their two constants and one literal.

## 4. New classes

| Class | File | Single responsibility | Expected size (lines of code) |
|---|---|---|---|
| none (members of `SpellCheckService` and its private `SuggestionWorker`) | `src/editor/spell_check_suggestions.cpp` | the suggestions for a wrong word: found on a thread of their own with a copy of the dictionary, kept for the next question, the closest to the word typed first, the writer's own words among them | ~350 |

## 5. Changed files

| File | What changes | Lines of code now -> after |
|---|---|---|
| `src/editor/spell_check_service.cpp` | the suggestions leave; checking the words stays | 657 -> 331 |
| `include/kalahari/editor/detail/spell_check_internal.h` | `spell_check::encodedFor()`, `decodedFrom()` (a word as a dictionary in UTF-8 or ISO 8859-1 takes it), shared by both files | 19 -> 22 |
| `src/editor/spell_check_dictionaries.cpp` | defines them, next to the other shared parts | 274 -> 281 |
| `include/kalahari/core/typographic_characters.h` | `TYPOGRAPHIC_APOSTROPHE` | +2 |
| `src/editor/search_forms.cpp` | uses it | 45 -> 45 |

Cyclomatic complexity (lizard): `spell_check_service.cpp` 196 -> 108, the new file 84.

## 6. Connections

Unchanged: `SpellCheckService` asks `SuggestionWorker` on its thread and gets the answer back
queued on the window's thread (`onSuggestionsFound()`), as before; only the file of these
members changes.

## 7. Settings, colours and the gear button

none

## 8. Keyboard

none (no change of the interface)

## 9. Tests

`tests/editor/test_spell_check_service.cpp`: the existing tests of the suggestions, and new
checks in "the suggestions found on a thread of their own, and those kept": the answer given at
once from those kept, for an empty word and without a dictionary, and the question asked again
with the dictionary in use when the dictionary changed while the thread looked. Coverage of
the changed lines of the commit: 91.7 % (gcov).

## 10. Rejected alternatives

- Moving a few small functions out of `spell_check_service.cpp` only to get under 200: a file
  of no subject of its own, made for the counter.
- Keeping the recursion between `findSuggestions()` and `onSuggestionsFound()`: the old
  SonarQube issue (`misc-no-recursion`) the work removes.

## Files

- `src/editor/spell_check_suggestions.cpp`
