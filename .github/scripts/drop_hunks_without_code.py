#!/usr/bin/env python3
"""Drop the hunks of a unified diff that add only comments, blank lines or header includes.

Reads a diff made with -U0 on stdin and writes it to stdout without such hunks, for the
clang-tidy step of .github/workflows/ci-linux.yml: none of the checks in .clang-tidy
reports on a // comment or on the #include of a header, but every changed file would
still be analysed whole. A pull request that adds a licence header to every file, or that
puts the includes of every file in order, would otherwise run clang-tidy on the whole code.

Kept are block comments (a line starting with "*" may also be a dereference) and the
#include of anything but a header (bugprone-suspicious-include reports "foo.cpp").
"""
import re
import sys

COMMENT_OR_BLANK = re.compile(r"^\s*(//.*)?$")
HEADER_INCLUDE = re.compile(r'^\s*#\s*include\s*(<[^>]+>|"[^"]+")\s*(//.*)?$')
HEADER_SUFFIXES = (".h", ".hh", ".hpp", ".hxx")
FILE_LINES = ("diff --git", "--- ", "+++ ", "index ", "new file", "deleted file",
              "similarity", "rename ", "old mode", "new mode")


def without_code(line: str) -> bool:
    """Whether no check of .clang-tidy can report on this added line."""
    if COMMENT_OR_BLANK.match(line):
        return True
    match = HEADER_INCLUDE.match(line)
    if not match:
        return False
    name = match.group(1)[1:-1]
    # <vector>, <QString>: the standard library's and Qt's headers have no suffix
    return name.endswith(HEADER_SUFFIXES) or "." not in name.rsplit("/", 1)[-1]


def main() -> None:
    output = []
    hunk = []

    def flush() -> None:
        added = [line[1:].rstrip("\n") for line in hunk[1:] if line.startswith("+")]
        if any(not without_code(line) for line in added):
            output.extend(hunk)
        hunk.clear()

    for line in sys.stdin:
        if line.startswith("@@"):
            flush()
            hunk.append(line)
        elif line.startswith(FILE_LINES):
            flush()
            output.append(line)
        elif hunk:
            hunk.append(line)
        else:
            output.append(line)
    flush()
    sys.stdout.write("".join(output))


if __name__ == "__main__":
    main()
