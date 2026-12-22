# Design documents

A feature is designed here before it is coded, so that its place in the architecture is chosen
once, on purpose, and not by each session on its own.

## When a design is required

- the change adds a file under `src/` or `include/` (a class, a panel, a dialog, a
  coordinator, the parts of a split file), or
- it changes the format of a book's files (`.klh`, `.kchapter`, packages).

Bug fixes and changes without new files need none. `scripts/quality_gate.py` fails a pull
request that adds a file of `src/` or `include/` which no approved design lists in its
"Files" section.

## How it goes

1. **Mockup** (large features with a new look only): the user approves how it looks.
2. **Design**: the coding thread copies `TEMPLATE.md` to `docs/design/<feature_name>.md`
   (snake_case, English), fills it in with **Status:** Draft and pushes it.
3. **Review**: a separate, new review thread - not the author, and not the user - checks it
   against the list below and `docs/ARCHITECTURE.md`. It writes its verdict in the
   **Review:** line (who, date, link) and sets **Status:** Approved, or lists what to change.
   The user takes no part in approving designs.
4. **Code**: only after the approval, by the design. A deviation found while coding goes
   back into the document (and its review) before the pull request: the gate compares the
   new files with the "Files" section.
5. **Code review** (`.claude/agents/code-reviewer.md`) compares the code with the approved
   design; its verdict goes into the pull request's description.

Statuses: `Draft`, `Approved`, `Rejected`, `Superseded` (by a newer design, linked).

## Review checklist

- [ ] The data have one owner, the one named in `docs/ARCHITECTURE.md`; no second copy without
      a reason.
- [ ] The module is right and includes only what its row allows.
- [ ] Every need is met by a ready part where one exists (table in `docs/ARCHITECTURE.md`),
      named by its class; nothing is written twice.
- [ ] Each new class has one responsibility and a size well under the limits; no file grows
      over the limits of `docs/QUALITY_GATE.md`; `MainWindow` does not grow.
- [ ] No new singleton, no `QSettings`, no ready dialogs of Qt, no new bar in the window.
- [ ] Logic is in a model or a coordinator, not in the window or a panel.
- [ ] No "patches": no special cases added inside someone else's code, no true/false
      parameters added to existing functions to make them do something else.
- [ ] Settings, colours (both themes) and the gear button are covered where the feature has
      them; everything is doable from the keyboard.
- [ ] The tests can reach 90 % of the new lines.
- [ ] The "Files" section lists every new file.
