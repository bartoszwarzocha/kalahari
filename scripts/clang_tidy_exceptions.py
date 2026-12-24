#!/usr/bin/env python3
"""
clang_tidy_exceptions.py - findings of clang-tidy that the project does not count.

One list for the two places that judge clang-tidy's findings, so that both count the same:
scripts/sonar_analysis.py leaves these findings out of the report that SonarQube imports, and
.github/scripts/clang_tidy_changed.py (the clang-tidy check of a pull request) does not count
them. Each exception is one check and one form of code, with its reason; every other finding
of the check counts (docs/QUALITY_GATE.md, "Findings that are not counted").

- cppcoreguidelines-prefer-member-initializer, when the constructor gives the field a new
  object in its body (`m_name = new QLabel(this);`). A window or a panel builds its parts in
  its constructor in the order of its layout: Qt moves the focus with the Tab key in the order
  in which the widgets were created, and a part often needs its parent or the parts made before
  it. On the list of member initializers the objects would be created in the order of the
  class's fields instead. The check keeps counting every other value given in the body.
"""
import functools
import re
from pathlib import Path
from typing import Optional, Tuple

MEMBER_INITIALIZER_CHECK = "cppcoreguidelines-prefer-member-initializer"
# "'m_name' should be initialized in a member initializer of the constructor"
FIELD_OF_MESSAGE = re.compile(r"^'(?P<field>[^']+)' should be initialized in ")
# A statement split by clang-format ends within a few lines
STATEMENT_LINES = 4
NEW_OBJECT_REASON = ("the constructor creates the object in its body, in the order of the "
                     "window's layout (docs/QUALITY_GATE.md)")


@functools.lru_cache(maxsize=None)
def source_lines(path: str) -> Tuple[bytes, ...]:
    """The lines of a source file as bytes (clang-tidy counts columns in bytes)."""
    try:
        return tuple(Path(path).read_bytes().splitlines())
    except OSError:
        return ()


def statement_at(path: str, line: int, column: int) -> str:
    """The text of the statement that starts at line:column of a file (1-based), its lines
    joined by spaces, up to its semicolon."""
    rows = source_lines(path)[line - 1:line - 1 + STATEMENT_LINES]
    parts = []
    for index, row in enumerate(rows):
        text = (row[column - 1:] if index == 0 else row).decode("utf-8", "replace").strip()
        parts.append(text)
        if ";" in text:
            break
    return " ".join(parts)


def gets_new_object(path: str, line: int, column: int, field: str) -> bool:
    """Whether the statement at line:column gives the field a new object: `field = new ...`."""
    assignment = re.compile(rf"(?:this->)?{re.escape(field)}\s*=\s*new\b")
    return bool(assignment.match(statement_at(path, line, column)))


def exception_of(path: str, line: int, column: int, message: str,
                 checks: str) -> Optional[str]:
    """The reason why a finding of clang-tidy does not count, or None when it counts.
    checks: the names in the brackets of the finding ("check,-warnings-as-errors")."""
    names = {name for name in checks.split(",") if name and not name.startswith("-")}
    field = FIELD_OF_MESSAGE.match(message)
    if (names == {MEMBER_INITIALIZER_CHECK} and field
            and gets_new_object(path, line, column, field.group("field"))):
        return NEW_OBJECT_REASON
    return None
