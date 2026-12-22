"""PreToolUse hook (Bash git commit) - the quality gate before every commit.

Runs scripts/quality_gate.py (docs/QUALITY_GATE.md) on what the commit records: the staged
files, or the working tree when the command stages files itself (`git add ... && git commit`,
`git commit -a`). The duplication check is left to the CI. A failed gate denies the commit
with the gate's report; a gate that cannot run (lizard missing, no origin/main) only adds a
note. Also reminds of CHANGELOG.md and of TODO/FIXME lines added to tests/ (the gate itself
rejects them in src/ and include/).
"""

import json
import re
import shlex
import subprocess
import sys
from typing import List

from _common import emit_context, project_dir, read_input

SOURCE_RE = re.compile(r"^(src|include)/.*\.(cpp|h|hpp)$")
TODO_RE = re.compile(r"^\+(?!\+\+).*\b(TODO|FIXME)\b")
STAGING_COMMANDS = re.compile(r"\bgit\s+(add|rm|mv)\b")
# Short options of git commit whose value follows them (in the same word or the next one)
VALUE_OPTIONS = set("mFCct")
SEPARATORS = ("&&", "||", ";", "|")
GATE_TIMEOUT = 110          # seconds; the hook's timeout in .claude/settings.json is 120
MAX_REPORT = 6000           # characters of the gate's report shown with a denied commit


def git(*args: str) -> str:
    result = subprocess.run(
        ["git", *args], cwd=project_dir(), capture_output=True, text=True, encoding="utf-8"
    )
    return result.stdout if result.returncode == 0 else ""


def short_options(word: str) -> tuple:
    """(whether a cluster of short options such as -am holds -a, whether the next word is
    the value of its last option)."""
    for position, letter in enumerate(word[1:], start=1):
        if letter == "a":
            return True, False
        if letter in VALUE_OPTIONS:
            return False, position == len(word) - 1
    return False, False


def commits_all(words: List[str]) -> bool:
    """Whether the words after `git commit` hold -a or --all (up to the end of the command)."""
    value_next = False
    for word in words:
        if value_next:
            value_next = False
        elif word in SEPARATORS:
            return False
        elif word == "--all":
            return True
        elif word.startswith("-") and not word.startswith("--"):
            stages, value_next = short_options(word)
            if stages:
                return True
    return False


def stages_itself(command: str) -> bool:
    """Whether the command changes the index before it commits."""
    if STAGING_COMMANDS.search(command):
        return True
    try:
        words = shlex.split(command)
    except ValueError:
        return False
    return "commit" in words and commits_all(words[words.index("commit") + 1:])


def run_gate(staged: bool) -> subprocess.CompletedProcess:
    command = [sys.executable, str(project_dir() / "scripts" / "quality_gate.py"),
               "--no-duplication"] + (["--staged"] if staged else [])
    return subprocess.run(command, cwd=project_dir(), capture_output=True, text=True,
                          encoding="utf-8", errors="replace", timeout=GATE_TIMEOUT, check=False)


def reminders(staged_files: List[str]) -> List[str]:
    notes = []
    if any(SOURCE_RE.match(p) for p in staged_files) and "CHANGELOG.md" not in staged_files:
        notes.append("C++ sources are staged but CHANGELOG.md is not - add an [Unreleased] "
                     "entry for user-visible changes (skip for pure refactors/tests).")
    diff = git("diff", "--cached", "-U0", "--", "tests").splitlines()
    added_todos = [line for line in diff if TODO_RE.match(line)]
    if added_todos:
        notes.append(f"The staged diff adds {len(added_todos)} TODO/FIXME line(s) to tests/ - "
                     "resolve them or reference a tracked issue.")
    return notes


def deny(reason: str) -> None:
    print(json.dumps({"hookSpecificOutput": {"hookEventName": "PreToolUse",
                                             "permissionDecision": "deny",
                                             "permissionDecisionReason": reason}}))


def main() -> None:
    command = read_input().get("tool_input", {}).get("command", "")
    notes = reminders(git("diff", "--cached", "--name-only").splitlines())
    try:
        gate = run_gate(staged=not stages_itself(command))
    except subprocess.TimeoutExpired:
        notes.append(f"The quality gate did not finish in {GATE_TIMEOUT} s - run "
                     "python scripts/quality_gate.py before pushing.")
        gate = None
    if gate is not None and gate.returncode == 1:
        report = gate.stdout.strip()[-MAX_REPORT:]
        deny("[QUALITY GATE] The commit breaks the quality gate (docs/QUALITY_GATE.md). Fix the "
             "findings below, or lower the ratchet with python scripts/quality_gate.py "
             f"--update-baseline when code got better.\n{report}\n" + " ".join(notes))
        return
    if gate is not None and gate.returncode != 0:
        notes.append("The quality gate could not run: " + (gate.stderr or gate.stdout).strip())
    if notes:
        emit_context("PreToolUse", "[PRE-COMMIT] " + " ".join(notes))


if __name__ == "__main__":
    main()
