# Quality gate

Every change to `main` passes the same checks, so that no pull request adds a SonarQube
issue, untested lines, duplicated code, or code that breaks the architecture of
[`ARCHITECTURE.md`](ARCHITECTURE.md). The checks run on the lines and files a branch adds or
changes since its merge base with `main`; old code is held by a ratchet that only goes down.
The changed lines are those of `git diff --diff-algorithm=histogram`, the same for the gate,
its coverage, clang-tidy in the CI and `scripts/sonar_new_issues.py`: git's default algorithm
shows lines that stayed as added in a file most of which went to other files.

## Where it runs

| Where | When | What |
|-------|------|------|
| Pre-commit hook (`.claude/hooks/pre_commit_check.py`) | every `git commit` of Claude Code | `scripts/quality_gate.py --staged --no-duplication` (the working tree when the command stages files itself: `git add … && git commit`, `git commit -a`); a failure denies the commit with the report |
| CI job **Quality gate** (`ci-linux.yml`) | every pull request, in minutes, before any build | the tests of the script, then `scripts/quality_gate.py` with the duplication check |
| CI job **Sanitizers & Coverage** | every pull request | coverage of the changed lines (`--coverage-only`), the analysis of SonarQube Cloud |
| CI jobs **clang-tidy (1/4)** to **(4/4)** | every pull request, in parallel | clang-tidy with the checks of the SonarQube profile on the changed lines, a quarter of the translation units each |
| SonarQube Cloud | every pull request and `main` | its own analysis and quality gate (below) |
| Local SonarQube (Windows) | at the end of a stage, until the clean-up of the old issues ends | `.claude/rules/workflow.md` |

The hook needs lizard in the Python that runs it; in a cloud session the SessionStart hook
(`.claude/hooks/session_start.py`) installs it. Without lizard the hook only warns.

By hand (Python 3.9+):

```bash
pip install lizard==1.26.2 diff-cover==12.0.0
python scripts/quality_gate.py              # since origin/main: the working tree, new files too
python scripts/quality_gate.py --staged     # what `git commit` would record
python scripts/quality_gate.py --coverage-xml build/coverage/cobertura.xml --coverage-only
```

The duplication check needs Node.js (`npx`): without it the script warns and goes on; in the
CI it is required. Exit status: 0 passed, 1 failed, 2 could not run.

## The rules

The sizes, complexities and text rules apply to `src/` and `include/`: the sonar-cxx rules
of the profile "Kalahari comprehensive" report nothing in `tests/` (checked on the analysis of
848ed8cf). The tests are held by clang-tidy and by their own coverage.

| Rule | Limit | Source |
|------|-------|--------|
| `file-nloc` | 2000 lines of code in a file | cxx:TooManyLinesOfCodeInFile |
| `file-ccn` | 200, the sum of the functions' cyclomatic complexity | cxx:FileComplexity (sonar-cxx counts 1-3 more: stay under 195) |
| `function-nloc` | 200 lines of code in a function | cxx:TooManyLinesOfCodeInFunction |
| `function-ccn` | 10, cyclomatic complexity of a function | the project's own limit (not a rule of the profile) |
| `function-cognitive` | 15, cognitive complexity of a function | cxx:FunctionCognitiveComplexity |
| `function-parameters` | 7 parameters | cxx:TooManyParameters |
| `line-length` | 160 characters, a tab counted as 8 | cxx:TooLongLine |
| `tab` | no tab characters | cxx:TabCharacter |
| `todo` | no TODO or FIXME in comments | cxx:TodoTagPresence, cxx:FixmeTagPresence |
| `nosonar` | no NOSONAR | cxx:NoSonar |
| `eof-newline` | a new line at the end of the file | cxx:MissingNewLineAtEndOfFile |
| `file-header` | a new file starts with the three licence lines | cxx:FileHeader |
| `file-name` | a new file is named in snake_case | CLAUDE.md (cxx:FileName also allows PascalCase) |
| `duplication` | at most 1 % of the changed lines of code duplicated, from 20 changed lines on | the project's quality gate |
| `coverage` | at least 90 % of the changed lines covered by tests | the project's quality gate |
| clang-tidy | no finding on the changed lines (`src/`, `include/`, `tests/`) | every check of the profile: `--clang-tidy-checks` |

Sizes and complexities come from lizard with its cognitive extension, duplication from jscpd
with blocks of at least 100 tokens (on 848ed8cf it found 0.19 % of the code duplicated,
SonarQube 0.2 %), coverage from gcovr's Cobertura report and diff-cover.

The clang-tidy checks are `*` without the checks `scripts/sonar_analysis.py` leaves out and
the inactive rules of the profile (`tools/quality/clang-tidy-profile.txt`, read from the
local SonarQube on 2026-12-22; the profile last changed on 2026-11-30). The options of the
checks stay in `.clang-tidy`. In `tests/` the CI does not count `readability-magic-numbers`,
`bugprone-unchecked-optional-access` (excluded in `sonar-project.properties`) and
`bugprone-chained-comparison` (every Catch2 `CHECK(a == b)` on Linux; not reported by the
analysis on Windows). clang-tidy 22.1.8 from PyPI is the LLVM release of the local analysis.

The four clang-tidy jobs do not compile the program: they configure it, generate Qt's sources
(the `*_autogen` targets, with `CMAKE_AUTOGEN_ORIGIN_DEPENDS=OFF`) and read the includes of
each translation unit from the compiler (`-M`). On 2026-12-22 this gave the same 831 units
for the changes of the clean-up branch as a full build (Ninja's dependency log), the same
includes for all 1137 units of the project, and the same 58 findings on seven whole files.
Each job takes every fourth unit (`--shard I/4` of `.github/scripts/clang_tidy_changed.py`),
after every changed header has its unit, so the four share the units without overlap.

## The ratchet

`tools/quality/baseline.json` holds what the code already breaks, measured on 848ed8cf (the
end of the clean-up of complex functions):

- 452 functions in 272 files over a limit of functions (435 cyclomatic complexity,
  12 parameters, 4 cognitive complexity, 4 lines of code); no file over a file limit;
- 11 files that include a module above their own (`module_includes`);
- the 14 headers that declare a singleton (`singletons`);
- the size of the main window: 3667 lines of code (`main_window_nloc`);
- the 1373 files that existed before design documents (`files_before_designs`).

The rules:

- New code keeps the limits. A function or file in the baseline may not grow over its entry.
- When an entry goes down (a function got simpler, an include was removed), the gate fails
  until `python scripts/quality_gate.py --update-baseline` lowers it, so the next change
  cannot grow back. Commit the baseline with the change that lowered it.
- A function is known by its signature: when the signature changes or the function moves to
  another file, it is new code and keeps the limits. This is stricter than SonarQube, which
  tracks its issues across such edits.
- `--update-baseline` only lowers or removes entries. `--init-baseline` writes the baseline
  from the code as it is and accepts every breach there is: only with the user's consent.

## Exceptions

`tools/quality/exceptions.txt` lists findings the user agreed to keep, one per line:

```text
<rule> <path glob> [<detail>]  # reason, date, link to the user's consent
```

`<detail>` is a part of the function's signature (or of the included header). An exception
is added only with the user's consent, like accepting an issue in SonarQube.

### Findings of clang-tidy that are not counted

A finding of clang-tidy stays where the change that its check asks for would make the code
worse or change what the program does. The user agreed (2026-12-24) that such findings be
marked, so that they do not come back in later analyses: each place on its own, never a whole
check or file.

`scripts/clang_tidy_exceptions.py` excuses one form of code that a check reports wherever it
occurs. The clang-tidy jobs of the CI (`.github/scripts/clang_tidy_changed.py`) and
`scripts/sonar_analysis.py` both use it, so the two count the same findings; the analysis
writes the excused ones to `clang-tidy-not-counted.txt` beside its report, each with its
reason. Every other finding of the check counts (`ClangTidyExceptionTests` in
`tests/scripts/test_quality_gate.py`). The list has one entry:

- `cppcoreguidelines-prefer-member-initializer` when the constructor gives the field a new
  object in its body (`m_label = new QLabel(this);`). A window or a panel builds its parts in
  the order of its layout: Qt moves the focus with the Tab key in the order in which the
  widgets were created, and a part often needs its parent or the parts made before it. On the
  list of member initializers the objects would be created in the order of the class's
  fields instead.

A finding kept in one place has `// NOLINTNEXTLINE(<check>)` on the line above it, and the
reason in the comment above that: for example a part that a function of the window makes
(`m_note = noteLabel(this);`), which its form does not tell from a value, or a value that comes
from the constructor's earlier work. A row of a list has `// NOLINT(<check>)` at its end and the
reason once for the list (the defaults of `src/core/settings_schema.cpp`); lines that share one
reason stand between `// NOLINTBEGIN(<check>)` and `// NOLINTEND(<check>)` (the stand-in values
of `RenderContext::Computed`, the memory leak test of the diagnostic mode). A header that
misc-include-cleaner takes for unused while the code needs its complete type has
`// IWYU pragma: keep (<what for>)`. In a header, where the documentation comment stays right
before the declaration, the mark stands at the end of the declaration's line and the reason in
that comment. The parentheses name every check that the finding names, because clang-tidy keeps
reporting an alias that is not named, or a glob such as `*-magic-numbers`. Never a whole check
or file.

## Architecture

- **Modules**: a file includes only the modules its row of
  [`ARCHITECTURE.md`](ARCHITECTURE.md) allows (`module-boundary`).
- **No new singleton** (`static X& getInstance()`, `instance()`, `Q_GLOBAL_STATIC`) outside
  the headers of the baseline: give the object to its users through their constructors.
- **No `QSettings`**: settings go through `core::SettingsManager`.
- **The main window does not grow** (`src/gui/main_window*.cpp`,
  `include/kalahari/gui/main_window*.h`): new work goes to a coordinator.
- **The map is complete**: every `src/<module>/` and every `*_coordinator.h` is named in
  `ARCHITECTURE.md` (`architecture-map`).

## Design documents

Every new file of `src/` or `include/` is listed, as a path in backticks, in an approved
design of `docs/design/` (process: [`design/README.md`](design/README.md)). A design
document the branch changes follows `design/TEMPLATE.md`: a known **Status:**, every
section, and a **Review:** line when approved.

## What is not checked automatically

- **cxx:ClassComplexity** (at most 60): lizard does not measure classes. Four classes were
  over it on 848ed8cf (in `pdf_writer`, `docx_reader`, `book_import_kml`, `markdown_reader`).
- **cxx:UndocumentedApi**: the code review and the SonarQube analysis.
- **Findings of Windows only** (MSVC, `#ifdef` branches the Linux build does not compile):
  the local SonarQube analysis on Windows.
- **Differences of lizard and sonar-cxx**: lizard counts the `#ifdef` branches of a function
  together (`PythonInterpreter::detectPythonHome` has a cognitive complexity of 24 in lizard
  and no issue in SonarQube); 4 functions of the baseline are such cases.
- **The quality of the design**: the review of the design and of the code
  (`.claude/agents/code-reviewer.md`, `.claude/skills/quality-checklist/SKILL.md`).

## SonarQube Cloud

The repository is public, so SonarQube Cloud analyses it free of charge. The CI step
"SonarQube Cloud analysis" runs `SonarSource/sonarqube-scan-action` v9.0.0 (pinned to its
commit) after the coverage, with the compilation database of the build; it is skipped until
the repository has the secret `SONAR_TOKEN`. The organization and project keys of the step
(`bartoszwarzocha`, `bartoszwarzocha_kalahari`) are the defaults of a repository imported
from GitHub and are checked after the import.

- **Plan**: the OSS plan (for public projects) allows a quality gate of its own; the Free
  plan has only "Sonar way" (80 % coverage, 3 % duplication, rating A on new code). With
  "Sonar way" the script still holds the limits of this project.
- **Quality gate "Kalahari"** (OSS plan, the default gate of the organization): 0 new
  issues, at least 90 % coverage and at most 1 % duplication on new code, every new security
  hotspot reviewed.
- **clang-tidy is not imported**: SonarQube Cloud analyses C++ with its own rules; the
  checks of the local profile run in the CI instead. Its findings are reviewed after its
  first analysis: the findings that the local analysis keeps
  ([above](#findings-of-clang-tidy-that-are-not-counted)) are not marked for its rules.

One-time setup (the owner of the repository): sign in to SonarQube Cloud with GitHub, import
the account as an organization (choosing the OSS plan where it is offered), import the
repository, switch off Automatic Analysis (C++ is analysed by the CI), create the quality
gate "Kalahari" and make it the default, then save a token as the repository secret
`SONAR_TOKEN`.

## Required checks of `main`

The rule set of `main` requires these checks to pass before a pull request can be merged:
**Quality gate**, **Sanitizers & Coverage**, **clang-tidy (1/4)**, **clang-tidy (2/4)**,
**clang-tidy (3/4)**, **clang-tidy (4/4)**, **Linux Build & Test (Release)**,
**PDFium archives (SHA-512 and attestation)**, **Windows Build & Test (Debug)**,
**Windows Build & Test (Release)**, **macOS Build & Test (Debug)**,
**macOS Build & Test (Release)**, and the check of SonarQube Cloud (once it reports).

## Tool versions

lizard 1.26.2, jscpd 4.3.0, diff-cover 12.0.0, clang-tidy 22.1.8 (PyPI),
`SonarSource/sonarqube-scan-action` v9.0.0. A new version is a change of its own: measure
the baseline again with it and compare.
