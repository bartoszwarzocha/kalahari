"""SessionStart hook - restores working context on startup, resume, clear and compact.

Reads the local (git-ignored) .claude/session-state.json written by /save-session.
After compaction it reminds Claude to re-read the active plan, since that context is lost.
In a cloud session (CLAUDE_CODE_REMOTE) it also installs lizard, which the quality gate of
the pre-commit hook needs (docs/QUALITY_GATE.md), when the container does not have it.
"""

import importlib.util
import json
import os
import subprocess
import sys
from typing import List

from _common import emit_context, project_dir, read_input

PIP_TIMEOUT = 50    # seconds; the hook's timeout in .claude/settings.json is 60


def session_lines(source: str) -> List[str]:
    state_file = project_dir() / ".claude" / "session-state.json"

    if not state_file.is_file():
        return ["[SESSION] No saved session state (.claude/session-state.json)."] \
            if source == "startup" else []

    try:
        state = json.loads(state_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return ["[SESSION] .claude/session-state.json is unreadable - ignore it."]

    lines = [f"[SESSION] Saved state from {state.get('saved_at', '?')} (may be stale - verify against git)."]
    if state.get("working_on"):
        lines.append(f"Working on: {state['working_on']}")
    if state.get("active_plan"):
        lines.append(f"Active plan: {state['active_plan']}")
    if state.get("blocker"):
        lines.append(f"BLOCKER: {json.dumps(state['blocker'], ensure_ascii=False)}")

    if source == "compact":
        lines.insert(0, "[POST-COMPACTION] Context was compacted.")
        if state.get("active_plan"):
            lines.append("Re-read the active plan before continuing.")
    elif source == "startup":
        lines.append("Run /load-session for a full restore.")
    return lines


def install_gate_tools() -> List[str]:
    """lizard for the quality gate, in a cloud session that lacks it; a note when it fails."""
    if os.environ.get("CLAUDE_CODE_REMOTE") != "true" or importlib.util.find_spec("lizard"):
        return []
    sys.path.insert(0, str(project_dir() / "scripts"))
    from quality_gate import LIZARD_VERSION  # pylint: disable=import-outside-toplevel
    command = [sys.executable, "-m", "pip", "install", "--quiet", "--disable-pip-version-check",
               f"lizard=={LIZARD_VERSION}"]
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=PIP_TIMEOUT,
                                check=False)
    except subprocess.TimeoutExpired:
        return [f"[QUALITY GATE] Installing lizard {LIZARD_VERSION} took over {PIP_TIMEOUT} s: "
                "the pre-commit hook cannot run the gate until it is installed."]
    if result.returncode != 0:
        return [f"[QUALITY GATE] lizard {LIZARD_VERSION} could not be installed "
                f"({result.stderr.strip()[-300:]}): the pre-commit hook cannot run the gate."]
    return []


def main() -> None:
    lines = session_lines(read_input().get("source", "startup")) + install_gate_tools()
    if lines:
        emit_context("SessionStart", "\n".join(lines))


if __name__ == "__main__":
    main()
