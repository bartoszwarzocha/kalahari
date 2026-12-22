## Summary

<!-- What the change does for the writer, in plain words. -->

## Design

<!-- The approved design document(s) of docs/design/ this change follows, or why none is
     needed (no new file under src/ or include/, no change of the book's file formats). -->

## Code review

<!-- The verdict of the review against the design, docs/ARCHITECTURE.md and
     .claude/skills/quality-checklist/SKILL.md: APPROVE / REQUEST_CHANGES / BLOCK, who and when,
     and what was fixed after it. -->

## Tests

<!-- The new and changed tests; what was checked by hand. -->

## Quality gate

- [ ] `python scripts/quality_gate.py` passes (docs/QUALITY_GATE.md)
- [ ] `tools/quality/baseline.json` is lowered where the code got better (`--update-baseline`)
- [ ] No new entry in `tools/quality/exceptions.txt` without the user's consent
