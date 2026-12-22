---
name: quality-checklist
description: Code review quality checklist. Use before commits and during code review.
---

# Quality Checklist

## 0. Design and Architecture

Read the approved design of the change (`docs/design/`) and `docs/ARCHITECTURE.md` first.

- [ ] The code follows the approved design; every new file is in its "Files" section?
- [ ] Ready parts are reused (the table in `docs/ARCHITECTURE.md`); nothing is written twice?
- [ ] Logic is in a model or a coordinator, not in `MainWindow`, a panel or a dialog?
- [ ] One owner for each piece of data; no second source of truth?
- [ ] No patches: no special cases in someone else's code, no true/false parameters that make
      a function do something else, no workarounds?
- [ ] Every new class and function is connected and used?
- [ ] Own dialogs only (`KalahariDialog`, `MessageDialog`), content in `FittingScrollArea`?
- [ ] Colours and looks in Settings and both themes, the gear button, keyboard access?
- [ ] `python scripts/quality_gate.py` passes (`docs/QUALITY_GATE.md`); no new exception
      without the user's consent; the code follows `.claude/rules/sonarqube.md`?

## 1. Project Patterns

### Icons
- [ ] Icons via `core::ArtProvider::getInstance().getIcon()`?
- [ ] QActions via `core::ArtProvider::getInstance().createAction()`?
- [ ] NO hardcoded paths `QIcon("path/...")`?

### UI Strings
- [ ] All user-visible strings via `tr()`?
- [ ] NO hardcoded strings in UI?

### Configuration
- [ ] Config via `core::SettingsManager::getInstance().get<T>()` / `set<T>()`?
- [ ] User-tunable values in settings, invariants as named `constexpr` constants?

### Colors
- [ ] Colors via `core::ArtProvider::getInstance().getPrimaryColor()`?
- [ ] Or via `core::ThemeManager::getInstance().getCurrentTheme()`?
- [ ] NO hardcoded `QColor(r, g, b)` outside theme defaults (`theme.cpp`, `theme_manager.cpp`, theme JSON)?

### Logging
- [ ] Using `core::Logger::getInstance().info/debug/error()`?
- [ ] Appropriate log levels?

## 2. Code Quality

### Naming
- [ ] Files: snake_case.cpp?
- [ ] Classes: PascalCase?
- [ ] Methods: camelCase?
- [ ] Members: m_camelCase?
- [ ] Constants: UPPER_SNAKE_CASE?

### Comments
- [ ] Doxygen for public methods (`///`)?
- [ ] No commented-out code?
- [ ] No new TODO/FIXME without a reference to a tracked issue or plan?

### Code style
- [ ] No unused imports/includes?
- [ ] No unused variables?
- [ ] Consistent indentation?

## 3. Documentation

### CHANGELOG.md
- [ ] Entry in [Unreleased] for user-visible changes (not needed for pure refactors/tests)?
- [ ] Correct category (Added/Changed/Fixed)?

### ROADMAP.md
- [ ] Only when a roadmap item is completed: checkbox marked [x]?
- [ ] NO task numbers added?

### Task Management
- [ ] Plan/spec updated?
- [ ] Status updated (if task complete)?

## 4. Build & Tests

### Build
- [ ] Build passes? (`scripts/build_windows.bat Debug`)
- [ ] No new warnings?

### Tests
- [ ] Existing tests still pass?
- [ ] New tests added (if new feature)?

## 5. Review Decision

### Approve if
- All checkboxes above are checked
- No critical issues found

### Request changes if
- Missing tr() for UI strings
- Hardcoded icons/colors
- Missing CHANGELOG entry
- Build fails
- Tests fail

### Block if
- The code departs from the approved design, or adds files without one
- A duplicate of a ready part, a second source of truth, logic in the window, a patch
- The quality gate fails
- Security issues
- Breaking changes without discussion
- Major architectural violations

## 6. Output

Report in concise prose: decision (approve / request changes / block), then each issue with
`file:line` and severity (critical / major / minor) and a concrete fix. The verdict goes into
the "Code review" section of the pull request's description.
