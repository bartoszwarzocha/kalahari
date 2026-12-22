---
paths:
  - "src/**"
  - "include/**"
  - "tests/**"
---

# Writing code SonarQube accepts

Lessons of the SonarQube clean-up of 2026 (profile "Kalahari comprehensive": sonar-cxx rules
and clang-tidy with every check but `tools/quality/clang-tidy-profile.txt`). Write new code so
that the analysis has nothing to report: the quality gate allows **0 new issues**, at least
**90 % coverage** of new lines and at most **1 % duplication** (`docs/QUALITY_GATE.md`).
Moved or re-indented lines are new lines: their old issues come back, so fix them while moving.

## Includes and headers

1. **Include what you use, nothing else** (misc-include-cleaner). Each file includes the
   headers of every name it uses; never rely on indirect includes. Blocks separated by a blank
   line, sorted: own header | project | Catch2 | libraries | Qt | std | system.
2. **Header guards from the path**, no `#pragma once` (llvm-header-guard):
   `include/kalahari/gui/list_sets.h` -> `KALAHARI_GUI_LIST_SETS_H`, closed with
   `#endif  // KALAHARI_GUI_LIST_SETS_H`. Every file starts with the three licence lines.
3. **Shared headers only under `include/`**: a module's internal header goes to
   `include/kalahari/<module>/detail/` (its own namespace, every name documented), a test helper
   header to `tests/include/kalahari_tests/`. A header in `src/` gets an unusable guard name.
4. **An include used on one system only** stays in that system's `#ifdef` block (the analysis
   runs on Windows and does not see the other branches).
5. **A header needed for a complete type only** (destructor of `std::unique_ptr`, a derived
   pointer converted in `connect`) stays with `// IWYU pragma: keep (reason)`.
6. **pybind11 before Qt**: Qt's `slots` macro breaks Python's headers, so `<pybind11/...>`
   is a block of its own at the very top, with a comment.
7. **`<cmath>`, `<cstdlib>` only when a function of theirs is called**; after a split, review
   the include list copied from the original file (Linux does not report these, Windows does).
8. **Check includes without the precompiled header**: PCH hides missing and unused includes.

## Expressions and declarations

9. **Designated initializers** for aggregates: `PageMargins{.top = 20, .bottom = 25}`
   (modernize-use-designated-initializers). Give the fields of such structs a default (`{}`):
   GCC's `-Wmissing-field-initializers` rejects skipped fields without one.
10. **Named constants** (readability-magic-numbers): `constexpr int ROW_SPACING = 6;` in the
    file's anonymous namespace or the class; colours only in theme files. Halves: `x / 2`
    for a floating `x`, `QRectF(rect()).center()` for a middle; an integer half going into a
    `double` is cast or named (bugprone-integer-division).
11. **Parentheses in mixed arithmetic**: `left + ((width * scale) / 2)`
    (readability-math-missing-parentheses).
12. **`const` for every variable not changed** (misc-const-correctness), also in tests.
13. **`std::ranges` algorithms**: `std::ranges::find(list, id)`; on a member `QList` in a
    non-const method `std::ranges::find_if(std::as_const(m_list), ...)` (no detach).
14. **Explicit casts and conditions**: `static_cast<int>(v)`, `if (count != 0)`,
    `ptr != nullptr`, `flags.testFlag(X)`, `return {x, y};`
    (google-readability-casting, readability-implicit-bool-conversion,
    modernize-return-braced-init-list).
15. **No nested `?:`** - a function with `if`/`return`, or a `switch`.
16. **Readable conditions**: a negated compound condition becomes a named `const bool`.
17. **Namespace-scope constants that cannot throw** (cert-err58-cpp):
    `constexpr QLatin1StringView KEY{"..."}`, not `const QString KEY = QStringLiteral(...)`;
    in a header `inline constexpr const char* NAME = "..."`; no C arrays, `std::array`.
18. **Qt flags without signed bitwise operators** (hicpp-signed-bitwise; Qt enums are `int` on
    Windows): `utils::modifiersWithoutKeypad()`, `utils::textFlags()`, `utils::takesTabFocus()`,
    `QFlags::setFlag()`; a flag as a condition: `x.testFlag(...)` or `x.toInt() != 0`.
19. **No recursion** (misc-no-recursion): `core::allElementsIn()` for the elements of a book in
    tree order, an explicit stack elsewhere. First check how deep the data really go - a flat
    function is often enough.
20. **Do not return a `const` local** (performance-no-automatic-move): return the expression.
21. **Text with quotes as a raw literal**: `tr(R"(... "%1" ...)")`.
22. **Wait without casts**: `std::this_thread::sleep_for(std::chrono::milliseconds(n))`.

## Functions and classes

23. **Short functions**: cognitive complexity at most 15 (`cxx:FunctionCognitiveComplexity`,
    aim for 12: sonar-cxx counts lambdas and `?:` higher than clang-tidy), cyclomatic at most
    10, at most 7 parameters, 200 lines. Early `return` instead of nesting, a table or `switch`
    instead of a chain of comparisons, a long lambda as a private method bound with
    `std::bind_front(&Class::method, this)`, a multi-exit loop as one step returning an
    `enum class`.
24. **Files**: at most 2000 lines of code and complexity 200 (lizard's sum of CCN is 1-3 under
    SonarQube's: stay under 195). A large class is split by topic into `<class>_<topic>.cpp`
    files, each with one named topic (its `@brief` names one subject); names shared by the
    parts go to `detail/<file>_internal.h` only when two files use them.
25. **Parameters that go together** become a struct with documented fields, passed with a
    designated initializer (`FiguresPanelCoordinator::BookTexts{.open = ..., .showNotice = ...}`).
26. **`static` and `const` methods at once** (readability-convert-member-functions-to-static,
    readability-make-member-function-const) - and before making a method `static`, change
    every call through an object (readability-static-accessed-through-instance).
27. **All special members** of a class with its own destructor (`= delete` or `= default`,
    `Q_DISABLE_COPY_MOVE`); members initialised at their declaration or in the constructor's
    list; widget members created in Tab order or in functions building parts of the window,
    never by clang-tidy's automatic fixes without review.
28. **No reference data members** (cppcoreguidelines-avoid-const-or-ref-data-members): a copy
    of an implicitly shared Qt type, or a method parameter.
29. **Dependencies through the constructor**, not setters: `new X(this)` followed only by
    setters is reported as a leak (clang-analyzer NewDeleteLeaks).
30. **Document every public name in headers** (`cxx:UndocumentedApi`), also in `detail/`:
    `///` above, or `///<` after a field.
31. **`tr()` stays in methods of its class** (a free function gets another translation
    context); a `//:` comment stands right before its `tr()` or before the whole statement,
    never after a member access or before the second branch of `?:`.

## Tests

32. **Tests are code**: no `using namespace` at file scope (`using kalahari::editor::Name;` or
    a namespace alias), `CHECK(list.empty())`, designated initializers in new lines, `const`
    objects, helpers in an anonymous namespace, helper classes with deleted copy and move.
33. **No code after `FAIL()`** (MSVC C4702 stops the build); find with `std::ranges::find_if`
    and `REQUIRE(found != end)`.
34. **Catch2 includes**: `INFO`/`CAPTURE` come from `<catch2/catch_message.hpp>`.
35. **Coverage of every changed line**: no unreachable `return` after a `switch` that returns
    in every case (`break` in the last one, return after the `switch`), no untested fallback
    branch. Measure the coverage of the changed lines (gcov on Linux) before pushing.
36. **Windows differences**: MSVC rejects a local variable that hides another (C4456) -
    check with `-fsyntax-only -Wshadow=local`; widths from `averageCharWidth()` hold less text
    on Windows; grab a part of a widget with `widget->grab(rect)`.
37. **Isolation**: Catch2 runs cases in random order; a case leaves no state behind (files in
    the settings folder, registered modules - `test::RegisteredMindMaps`).

## Not counted in tests

`readability-magic-numbers` and `bugprone-unchecked-optional-access` are ignored in
`tests/` (`sonar-project.properties`); clang-tidy's `bugprone-chained-comparison` on every
`CHECK(a == b)` is not reported by the analysis either.
