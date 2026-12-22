# Agent Dispatch & Workflow

Dispatch an agent when a task benefits from specialization or parallelism. Do NOT force
dispatch on every message — trivial edits and questions are handled inline.

## Agents (5)

| Agent | Role | Effort |
|-------|------|--------|
| `architect` | Analyzes code, designs solutions (no production code) | xhigh |
| `coder` | Implements C++/Qt6 — new files AND edits AND UI components | high |
| `code-reviewer` | Quality & pattern review before commit (no fixes) | xhigh |
| `tester` | Runs build + test suite, reports pass/fail | medium |
| `devops` | CI/CD, GitHub Actions (standalone) | medium |

The main loop picks the right agent from these descriptions — there is no trigger-word table.
For several independent pieces of work, dispatch multiple agents in one message (they run
concurrently), or use the native `Workflow` tool to orchestrate fan-out deterministically.

## Workflow — native tools as the backbone, Superpowers where it helps

The Superpowers plugin is enabled in `.claude/settings.json` (`enabledPlugins`). If its skills are
not available in a session, follow the same steps without them — do not block on the plugin.

```
NEW FEATURE / CHANGE:
  1. Design      → mockup first when the look changes (the user approves it)
                   design document docs/design/<feature>.md from TEMPLATE.md, Status Draft,
                   checked against docs/ARCHITECTURE.md (ready parts, data owners, modules)
                   plan mode (+ superpowers:brainstorming, superpowers:writing-plans)
                   architect  → analysis & design docs
  2. Design      → a separate review (not the author, not the user) sets Status Approved
     review        and the Review line (docs/design/README.md); no code before it
  3. Implement   → coder      (one worker: creates, edits, UI), by the design
                   Workflow    → fan out when tasks are independent
  4. Gate        → the pre-commit hook runs scripts/quality_gate.py on every commit;
                   run it on the whole branch before pushing (docs/QUALITY_GATE.md)
  5. Review      → code-reviewer  AND/OR  /code-review: against the design and the checklist,
                   by a session that did not write the code; verdict in the PR description
  6. Verify      → tester  +  /run   (launch the real app, not just tests)
  7. SonarQube   → scripts\sonar_analysis.bat (Windows) / python scripts/sonar_analysis.py
                   quality gate passed, no issues in the code the stage adds or changes
  8. Finish      → superpowers:finishing-a-development-branch  (merge / PR / cleanup)

BUG FIX (no new files: no design needed):
  superpowers:systematic-debugging → superpowers:test-driven-development
  → coder (fix) → gate → tester + /run → SonarQube
```

Where no subagents are used (the threads of the Kalahari project), the session does each
step itself, and the reviews of steps 2 and 5 are done by a separate session.

### SonarQube (user rule, 2026-11-13)
Every stage ends with a SonarQube analysis; results: http://localhost:9000/dashboard?id=kalahari.
All SonarQube rules are binding. The quality gate must pass and a stage may not leave issues in
the code it adds or changes. Issues that existed before are removed by the cleanup plan; an issue
is never marked as accepted or false positive without the user's consent. The analysis needs a
finished build (compile_commands.json and Qt's generated files); `sonar-project.properties`
defines what is analysed, and C++ goes through the sonar-cxx plugin and clang-tidy.

SonarQube Community Build analyses one branch per project, so the project `kalahari` holds
main. A branch of a piece of work is checked in a project of its own, after a build of the
branch: `python scripts/sonar_analysis.py --project kalahari-check --changed-since origin/main`
(clang-tidy only on the files the branch touches), then
`python scripts/sonar_new_issues.py --project kalahari-check --base origin/main` lists the
issues, security hotspots and coverage of the lines the branch adds or changes.

### When to reach for what
- **plan mode** — any non-trivial change; approve scope before touching files.
- **`Workflow` tool** — comprehensive/parallel work (audits, migrations, multi-file sweeps,
  find→verify pipelines). Deterministic orchestration of many agents.
- **`superpowers:brainstorming`** — before creative work when intent/requirements are fuzzy.
- **`superpowers:writing-plans`** — turn a spec into a step-by-step plan under `docs/superpowers/plans/`.
- **`superpowers:systematic-debugging`** — any bug/test failure, before proposing a fix.
- **`superpowers:test-driven-development`** — write the failing test first.
- **`/code-review`, `/simplify`, `/run`** — bundled native skills, complementary to the agents.

**CRITICAL:** Never skip review + verification. Work is NOT complete until the design is
approved (new files), `code-reviewer` (or `/code-review`) passes AND the quality gate passes
(`python scripts/quality_gate.py`) AND the build/tests are green (`tester`, plus `/run` for UI
changes) AND the SonarQube analysis of the stage passes (see above).
