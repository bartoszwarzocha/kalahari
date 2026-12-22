#!/usr/bin/env python3
"""
quality_gate.py - the quality gate of Kalahari for every change (docs/QUALITY_GATE.md).

Checks the code a branch adds or changes since its merge base with a base commit:

- the sizes and complexities of files and functions (lizard), with a ratchet: code over a
  limit that is in tools/quality/baseline.json may only shrink, new code keeps the limits;
- the rules of SonarQube's sonar-cxx that clang-tidy does not cover (long lines, tabs,
  TODO/FIXME, NOSONAR, the licence header and the name of a new file);
- the architecture (docs/ARCHITECTURE.md): the modules include only the modules below
  them, no new singleton, no QSettings, the main window does not grow, every module and
  coordinator is on the map;
- an approved design document (docs/design/) for every new file of src/ and include/;
- duplicated code in the changed lines (jscpd, Node.js), at most 1 %;
- with --coverage-xml, the test coverage of the changed lines (diff-cover), at least 90 %.

The checks of clang-tidy with the rules of the SonarQube profile run in the CI on the changed
lines (.github/scripts/clang_tidy_changed.py); --clang-tidy-checks prints those rules.

Usage:
    python scripts/quality_gate.py                     # the changes since origin/main
    python scripts/quality_gate.py --base COMMIT       # since another commit
    python scripts/quality_gate.py --staged            # what `git commit` would record
    python scripts/quality_gate.py --coverage-xml build/coverage/cobertura.xml --coverage-only
    python scripts/quality_gate.py --update-baseline   # lower the ratchet to the code
    python scripts/quality_gate.py --clang-tidy-checks # the --checks of the profile

Options:
    --base COMMIT        compare with the merge base of HEAD and COMMIT (default: origin/main)
    --staged             the files as staged (the index), not as in the working tree
    --coverage-xml FILE  Cobertura report of gcovr: coverage of the changed lines
    --coverage-only      with --coverage-xml: only the coverage (the CI checks the rest in
                         a job of its own, before the build)
    --no-duplication     skip jscpd (the CI always runs it)
    --update-baseline    rewrite tools/quality/baseline.json: entries only go down or away
    --init-baseline      write the baseline from the code as it is (only with the user's
                         consent: it accepts every limit the code exceeds now)
    --clang-tidy-checks  print the clang-tidy checks of the SonarQube profile and stop

Needs Python 3.9+ and lizard (pip install lizard==1.26.2); diff-cover for --coverage-xml;
npx (Node.js) for the duplication check. Exit status: 0 passed, 1 failed, 2 not run.
"""

import argparse
import fnmatch
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, Iterable, Iterator, List, Optional, Set, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
# The files of the gate, relative to the root of the repository
BASELINE_FILE = "tools/quality/baseline.json"
EXCEPTIONS_FILE = "tools/quality/exceptions.txt"
PROFILE_FILE = "tools/quality/clang-tidy-profile.txt"
ARCHITECTURE_FILE = "docs/ARCHITECTURE.md"
DESIGN_DIR = "docs/design"
ENCODING = "utf-8"
DECODING_ERRORS = "replace"        # a byte that is not UTF-8 does not stop the gate

# The keys of the baseline
KEY_FILES = "files"
KEY_FUNCTIONS = "functions"
KEY_INCLUDES = "module_includes"
KEY_SINGLETONS = "singletons"
KEY_MAIN_WINDOW = "main_window_nloc"
KEY_BEFORE_DESIGNS = "files_before_designs"

# Rules of the report that several checks give
RULE_BASELINE = "baseline"
RULE_DESIGN = "design"
RULE_COVERAGE = "coverage"

LIZARD_VERSION = "1.26.2"
JSCPD = "jscpd@4.3.0"

# The limits. The SonarQube profile "Kalahari comprehensive" (sonar-cxx) holds them for
# src/ and include/ (its cxx: rules do not report the tests); the cyclomatic complexity of a
# function is the project's own limit (docs/QUALITY_GATE.md).
LIMITS = {
    "file-nloc": 2000,            # cxx:TooManyLinesOfCodeInFile
    "file-ccn": 200,              # cxx:FileComplexity
    "function-nloc": 200,         # cxx:TooManyLinesOfCodeInFunction
    "function-ccn": 10,           # the project's limit
    "function-cognitive": 15,     # cxx:FunctionCognitiveComplexity
    "function-parameters": 7,     # cxx:TooManyParameters
}
MAX_LINE_LENGTH = 160             # cxx:TooLongLine (tab width 8)
TAB_WIDTH = 8
MAX_DUPLICATION_PERCENT = 1.0     # the project's quality gate
MIN_COVERAGE_PERCENT = 90         # the project's quality gate
# SonarQube judges coverage and duplication only from this many new lines on
MIN_NEW_LINES_FOR_RATIOS = 20
JSCPD_MIN_TOKENS = 100

CODE_FOLDERS = ("src/", "include/")
CPP_SUFFIXES = (".cpp", ".h")
FILE_HEADER = (
    "// SPDX-License-Identifier: GPL-3.0-only",
    "// Copyright (c) 2025 Bartosz W. Warzocha",
    "// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md",
)
# The name of a new file: snake_case (CLAUDE.md), stricter than cxx:FileName (also PascalCase)
FILE_NAME = re.compile(r"[a-z][a-z0-9_]*")

# The modules each module may include (docs/ARCHITECTURE.md, "Modules"); "resources" holds
# generated data that every module may use
_BOOK = {"core"}
_TEXT = _BOOK | {"editor"}
_WINDOW = _TEXT | {"gui"}
ALLOWED_INCLUDES = {
    "core": _BOOK,
    "editor": _TEXT,
    "gui": _WINDOW,
    "mindmap": _WINDOW | {"mindmap"},
    "timeline": _WINDOW | {"timeline"},
    "bindings": _BOOK,
}
KALAHARI_INCLUDE = re.compile(
    r'^\s*#\s*include\s*[<"]kalahari/(?P<module>\w+)/(?P<rest>[^>"]+)[>"]')
SINGLETON = re.compile(
    r"\bstatic\s+[\w:<>]+\s*[&*]\s*(getInstance|instance)\s*\(|\bQ_GLOBAL_STATIC\b")
QSETTINGS = re.compile(r"\bQSettings\b")
TAGS = re.compile(r"\b(TODO|FIXME)\b")
NOSONAR = re.compile(r"NOSONAR")
MAIN_WINDOW_FILES = ("src/gui/main_window*.cpp", "include/kalahari/gui/main_window*.h")
COORDINATOR_HEADERS = "include/kalahari/gui/*_coordinator.h"

DESIGN_STATUS = re.compile(r"^\*\*Status:\*\*\s*(?P<status>\w+)", re.MULTILINE)
DESIGN_REVIEW = re.compile(r"^\*\*Review:\*\*\s*\S", re.MULTILINE)
STATUS_APPROVED = "Approved"
DESIGN_STATUSES = ("Draft", STATUS_APPROVED, "Rejected", "Superseded")
DESIGN_SECTIONS = (
    "Goal", "Place in the architecture", "Reused parts", "New classes", "Changed files",
    "Connections", "Settings, colours and the gear button", "Keyboard", "Tests",
    "Rejected alternatives", "Files",
)
DESIGN_PATH = re.compile(r"`((?:src|include)/[^`\s]+\.(?:cpp|h))`")


@dataclass
class Finding:
    """One violation of the gate: the rule, the place and what is wrong."""
    rule: str
    path: str
    message: str
    line: int = 0
    detail: str = ""


@dataclass
class Change:
    """The changed files of the branch and the lines it adds or changes in each."""
    added: Set[str] = field(default_factory=set)
    modified: Set[str] = field(default_factory=set)
    deleted: Set[str] = field(default_factory=set)
    lines: Dict[str, Set[int]] = field(default_factory=dict)

    def changed_files(self) -> Set[str]:
        """The added and modified files, also those the branch only removes lines from."""
        return set(self.lines) | self.added | self.modified


# --- git ------------------------------------------------------------------------------------

def git(*args: str) -> str:
    result = subprocess.run(["git", *args], cwd=REPO_ROOT, capture_output=True, text=True,
                            encoding=ENCODING, errors=DECODING_ERRORS, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)}: {result.stderr.strip()}")
    return result.stdout


def merge_base(base: str) -> str:
    return git("merge-base", "HEAD", base).strip()


# The changed lines: one way of comparing for the gate, its coverage (diff-cover), clang-tidy in
# the CI (.github/workflows/ci-linux.yml) and the list of new SonarQube issues
# (scripts/sonar_new_issues.py). The histogram algorithm: on a file most of which went to other
# files, git's default one gives up on the shortest difference and shows lines that stayed as
# added (tests/scripts/test_quality_gate.py keeps the others to it)
DIFF_ALGORITHM = "--diff-algorithm=histogram"


def changed_lines_diff(base_commit: str, staged: bool) -> str:
    """The diff (-U0) of what the branch changes since base_commit: in the index (staged) or
    the working tree."""
    where = ["--cached"] if staged else []
    return git("diff", *where, "-U0", "--no-renames", "--no-color", "--no-ext-diff",
               DIFF_ALGORITHM, base_commit)


def parse_diff(diff: str) -> Dict[str, Set[int]]:
    """{path: numbers of the lines the diff adds or changes} of a diff made with -U0."""
    lines: Dict[str, Set[int]] = {}
    current: Optional[str] = None
    for text in diff.splitlines():
        if text.startswith("+++ "):
            name = text[4:].strip()
            current = name[2:] if name.startswith("b/") else None
        elif text.startswith("@@") and current:
            match = re.search(r"\+(\d+)(?:,(\d+))?", text)
            first, count = int(match.group(1)), int(match.group(2) or "1")
            lines.setdefault(current, set()).update(range(first, first + count))
    return {path: numbers for path, numbers in lines.items() if numbers}


def read_change(base_commit: str, staged: bool) -> Change:
    """What the branch changes since base_commit: in the index (staged) or the working tree
    (with its untracked files)."""
    where = ["--cached"] if staged else []
    status = git("diff", *where, "--name-status", "--no-renames", base_commit)
    change = Change()
    for row in status.splitlines():
        kind, _, path = row.partition("\t")
        if kind == "A":
            change.added.add(path)
        elif kind == "M":
            change.modified.add(path)
        elif kind == "D":
            change.deleted.add(path)
    change.lines = parse_diff(changed_lines_diff(base_commit, staged))
    if not staged:
        add_untracked(change)
    return change


def add_untracked(change: Change) -> None:
    """The new files of the working tree that git does not track yet (and does not ignore):
    added, every line of their code changed."""
    for path in git("ls-files", "--others", "--exclude-standard").splitlines():
        change.added.add(path)
        if is_code(path):
            text = (REPO_ROOT / path).read_text(encoding=ENCODING, errors=DECODING_ERRORS)
            change.lines[path] = set(range(1, len(text.splitlines()) + 1))


class Sources:
    """The text of the files as the gate sees them: staged or in the working tree. Staged
    files are read through one `git cat-file --batch` (close() ends it)."""

    def __init__(self, staged: bool):
        self.staged = staged
        self._cache: Dict[str, Optional[str]] = {}
        self._files: Optional[List[str]] = None
        self._batch: Optional[subprocess.Popen] = None

    def __enter__(self) -> "Sources":
        return self

    def __exit__(self, *_) -> None:
        self.close()

    def close(self) -> None:
        if self._batch is not None:
            self._batch.communicate()
            self._batch = None

    def text(self, path: str) -> Optional[str]:
        if path not in self._cache:
            self._cache[path] = self._read(path)
        return self._cache[path]

    def _read(self, path: str) -> Optional[str]:
        if self.staged:
            return self._read_staged(path)
        file = REPO_ROOT / path
        return file.read_text(encoding=ENCODING, errors=DECODING_ERRORS) if file.is_file() else None

    def _read_staged(self, path: str) -> Optional[str]:
        if self._batch is None:
            self._batch = subprocess.Popen(["git", "cat-file", "--batch"], cwd=REPO_ROOT,
                                           stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self._batch.stdin.write(f":{path}\n".encode(ENCODING))
        self._batch.stdin.flush()
        header = self._batch.stdout.readline().decode(ENCODING, errors=DECODING_ERRORS).split()
        if len(header) != 3:            # "<name> missing": not in the index
            return None
        data = self._batch.stdout.read(int(header[2]) + 1)     # the object and its new line
        return data[:-1].decode(ENCODING, errors=DECODING_ERRORS)

    def files(self) -> List[str]:
        """The files of the repository: the index (staged), or the tracked and new files
        of the working tree that exist."""
        if self._files is None:
            untracked = [] if self.staged else ["--others", "--exclude-standard"]
            listing = git("ls-files", "--cached", *untracked).splitlines()
            if not self.staged:
                listing = [path for path in listing if (REPO_ROOT / path).is_file()]
            self._files = sorted(set(listing))
        return self._files

    def tracked(self, pattern: str) -> List[str]:
        """The files of the repository that match a glob (* also matches /)."""
        return [path for path in self.files() if fnmatch.fnmatch(path, pattern)]


def is_code(path: str) -> bool:
    return path.startswith(CODE_FOLDERS) and path.endswith(CPP_SUFFIXES)


def changed_lines_of_code(change: Change, sources: Sources) -> Iterator[Tuple[str, int, str]]:
    """(path, number, text) of every line the branch adds or changes in the program's code."""
    for path in sorted(p for p in change.lines if is_code(p)):
        lines = (sources.text(path) or "").splitlines()
        for number in sorted(n for n in change.lines[path] if n <= len(lines)):
            yield path, number, lines[number - 1]


# --- baseline and exceptions ---------------------------------------------------------------

def load_baseline() -> dict:
    file = REPO_ROOT / BASELINE_FILE
    return json.loads(file.read_text(encoding=ENCODING)) if file.is_file() else {}


def save_baseline(baseline: dict) -> None:
    text = json.dumps(baseline, indent=1, sort_keys=True, ensure_ascii=False)
    (REPO_ROOT / BASELINE_FILE).write_text(text + "\n", encoding=ENCODING)


@dataclass
class Allowance:
    """An entry of tools/quality/exceptions.txt: a finding the user agreed to keep."""
    rule: str
    path: str
    detail: str


def load_exceptions() -> List[Allowance]:
    """tools/quality/exceptions.txt: "<rule> <path glob> [<detail>]  # reason, consent"."""
    file = REPO_ROOT / EXCEPTIONS_FILE
    if not file.is_file():
        return []
    exceptions = []
    for row in file.read_text(encoding=ENCODING).splitlines():
        text = row.split("#", 1)[0].strip()
        if text:
            rule, path, *detail = text.split(maxsplit=2)
            exceptions.append(Allowance(rule, path, detail[0] if detail else ""))
    return exceptions


def excepted(finding: Finding, exceptions: List[Allowance]) -> bool:
    return any(item.rule == finding.rule and fnmatch.fnmatch(finding.path, item.path)
               and item.detail in finding.detail for item in exceptions)


# --- sizes and complexities (lizard) ------------------------------------------------------

def lizard_analyzer():
    try:
        import lizard  # pylint: disable=import-outside-toplevel
    except ImportError:
        print(f"[ERROR] lizard is missing: pip install lizard=={LIZARD_VERSION}", file=sys.stderr)
        sys.exit(2)
    return lizard.FileAnalyzer(lizard.get_extensions(["cognitive"]))


def measure(analyzer, path: str, text: str) -> Tuple[dict, Dict[str, dict]]:
    """({file metric: value}, {function key: {metric: value, "line": first line}})."""
    info = analyzer.analyze_source_code(path, text)
    complexity = sum(function.cyclomatic_complexity for function in info.function_list)
    file_metrics = {"file-nloc": info.nloc, "file-ccn": complexity}
    functions: Dict[str, dict] = {}
    seen: Counter = Counter()
    for function in info.function_list:
        seen[function.long_name] += 1
        name = function.long_name if seen[function.long_name] == 1 else \
            f"{function.long_name} #{seen[function.long_name]}"
        functions[name] = {"function-nloc": function.nloc,
                           "function-ccn": function.cyclomatic_complexity,
                           "function-cognitive": function.cognitive_complexity,
                           "function-parameters": function.parameter_count,
                           "line": function.start_line, "end": function.end_line}
    return file_metrics, functions


def over_limits(metrics: dict) -> Dict[str, int]:
    return {rule: value for rule, value in metrics.items()
            if rule in LIMITS and value > LIMITS[rule]}


def ratchet(path: str, where: str, line: int, current: Dict[str, int],
            allowed: Dict[str, int]) -> List[Finding]:
    """Findings of one file or function against its entry of the baseline."""
    findings = []
    for rule, value in current.items():
        limit = allowed.get(rule, LIMITS[rule])
        if value > limit:
            grew = f"grew from {limit}" if rule in allowed else f"limit {LIMITS[rule]}"
            findings.append(Finding(rule, path, f"{where}: {value} ({grew})", line, where))
    for rule, value in allowed.items():
        now = current.get(rule, 0)
        if now < value:
            findings.append(Finding(RULE_BASELINE, path, f"{where}: {rule} went down from {value} "
                                    f"to {max(now, LIMITS[rule])} - run --update-baseline",
                                    line, where))
    return findings


def gone_functions(path: str, functions: Dict[str, dict], known: Dict[str, dict]) -> List[Finding]:
    """Baseline entries of functions that the file no longer has under their names."""
    return [Finding(RULE_BASELINE, path, f"{name}: no longer in the file (removed, moved or its "
                    "signature changed; its new form is new code) - run --update-baseline",
                    0, name) for name in sorted(set(known) - set(functions))]


def check_metrics(change: Change, sources: Sources, baseline: dict) -> List[Finding]:
    analyzer = lizard_analyzer()
    files_base = baseline.get(KEY_FILES, {})
    functions_base = baseline.get(KEY_FUNCTIONS, {})
    findings = []
    for path in sorted(p for p in change.changed_files() if is_code(p)):
        text = sources.text(path)
        if text is None:
            continue
        file_metrics, functions = measure(analyzer, path, text)
        findings += ratchet(path, "file", 0, over_limits(file_metrics), files_base.get(path, {}))
        known = functions_base.get(path, {})
        findings += gone_functions(path, functions, known)
        for name, metrics in sorted(functions.items()):
            findings += ratchet(path, name, metrics["line"], over_limits(metrics),
                                known.get(name, {}))
    for path in sorted(change.deleted & (set(files_base) | set(functions_base))):
        findings.append(Finding(RULE_BASELINE, path, "deleted file is in the baseline - run "
                                "--update-baseline"))
    return findings


# --- SonarQube rules on the changed lines ---------------------------------------------------

def comment_part(text: str) -> str:
    """The comment of a line of C++ (after // or inside /* */), roughly: enough for tags."""
    stripped = text.lstrip()
    if stripped.startswith(("*", "/*", "//")):
        return stripped
    index = text.find("//")
    return text[index:] if index >= 0 else ""


def visual_length(text: str) -> int:
    return len(text.expandtabs(TAB_WIDTH))


def line_findings(path: str, number: int, text: str) -> List[Finding]:
    findings = []
    if visual_length(text) > MAX_LINE_LENGTH:
        findings.append(Finding("line-length", path, f"{visual_length(text)} characters "
                                f"(limit {MAX_LINE_LENGTH})", number))
    if "\t" in text:
        findings.append(Finding("tab", path, "tab character (use spaces)", number))
    tag = TAGS.search(comment_part(text))
    if tag:
        findings.append(Finding("todo", path, f"{tag.group(1)} tag: do the work or plan it "
                                "elsewhere", number))
    if NOSONAR.search(text):
        findings.append(Finding("nosonar", path, "NOSONAR hides a finding: fix it", number))
    return findings


def new_file_findings(path: str, lines: List[str]) -> List[Finding]:
    findings = []
    if tuple(lines[:len(FILE_HEADER)]) != FILE_HEADER:
        findings.append(Finding("file-header", path, "the licence header is not the first "
                                "three lines (CLAUDE.md, cxx:FileHeader)", 1))
    if not FILE_NAME.fullmatch(Path(path).stem):
        findings.append(Finding("file-name", path, "file name is not snake_case", 1))
    return findings


def check_text(change: Change, sources: Sources) -> List[Finding]:
    findings = [finding for path, number, text in changed_lines_of_code(change, sources)
                for finding in line_findings(path, number, text)]
    for path in sorted(p for p in change.changed_files() if is_code(p)):
        text = sources.text(path) or ""
        lines = text.splitlines()
        if path in change.added:
            findings += new_file_findings(path, lines)
        if text and not text.endswith("\n") and len(lines) in change.lines.get(path, set()):
            findings.append(Finding("eof-newline", path, "no new line at the end of the file",
                                    len(lines)))
    return findings


# --- architecture -------------------------------------------------------------------------

def module_of(path: str) -> Optional[str]:
    parts = path.split("/")
    if parts[0] == "src" and len(parts) > 2:
        return parts[1]
    if parts[:2] == ["include", "kalahari"] and len(parts) > 3:
        return parts[2]
    return None


def forbidden_includes(path: str, text: str) -> List[Tuple[int, str]]:
    """(line, included header) of the includes the module of the file may not make."""
    module = module_of(path)
    allowed = ALLOWED_INCLUDES.get(module) if module else None
    if allowed is None:
        return []
    found = []
    for number, line in enumerate(text.splitlines(), start=1):
        match = KALAHARI_INCLUDE.match(line)
        if match and match.group("module") not in allowed | {"resources"}:
            found.append((number, f"kalahari/{match.group('module')}/{match.group('rest')}"))
    return found


def check_boundaries(change: Change, sources: Sources, baseline: dict) -> List[Finding]:
    known = baseline.get(KEY_INCLUDES, {})
    findings = []
    for path in sorted(p for p in change.changed_files() if is_code(p)):
        text = sources.text(path)
        if text is None:
            continue
        included = forbidden_includes(path, text)
        for number, header in included:
            if header not in known.get(path, []):
                findings.append(Finding("module-boundary", path, f"{module_of(path)} may not "
                                        f"include {header} (docs/ARCHITECTURE.md)", number, header))
        gone = set(known.get(path, [])) - {header for _, header in included}
        if gone:
            fixed = ", ".join(sorted(gone))
            findings.append(Finding(RULE_BASELINE, path, f"includes fixed ({fixed}) - run "
                                    "--update-baseline"))
    return findings


def code_part(text: str) -> str:
    stripped = text.lstrip()
    if stripped.startswith(("*", "/*", "//")):
        return ""
    return text.split("//", 1)[0]


def check_forbidden(change: Change, sources: Sources, baseline: dict) -> List[Finding]:
    """No new singleton and no QSettings in the changed lines of the program's code."""
    singletons = set(baseline.get(KEY_SINGLETONS, []))
    findings = []
    for path, number, line in changed_lines_of_code(change, sources):
        code = code_part(line)
        if SINGLETON.search(code) and path not in singletons:
            findings.append(Finding("singleton", path, "new singleton: give the object to its "
                                    "users through their constructors", number))
        if QSETTINGS.search(code):
            findings.append(Finding("qsettings", path, "QSettings: use core::SettingsManager",
                                    number))
    return findings


def main_window_size(sources: Sources) -> int:
    """The lines of code of all the files of MainWindow."""
    analyzer = lizard_analyzer()
    paths = sorted({path for pattern in MAIN_WINDOW_FILES for path in sources.tracked(pattern)})
    return sum(analyzer.analyze_source_code(path, sources.text(path)).nloc for path in paths)


def check_main_window(change: Change, sources: Sources, baseline: dict) -> List[Finding]:
    patterns = MAIN_WINDOW_FILES
    if not any(fnmatch.fnmatch(path, pattern) for path in change.changed_files() | change.deleted
               for pattern in patterns):
        return []
    size = main_window_size(sources)
    allowed = baseline.get(KEY_MAIN_WINDOW, size)
    if size > allowed:
        return [Finding("main-window", "src/gui/main_window.cpp", "the main window grew from "
                        f"{allowed} to {size} lines of code: put the work in a coordinator")]
    if size < allowed:
        return [Finding(RULE_BASELINE, "src/gui/main_window.cpp", "main window went down from "
                        f"{allowed} to {size} lines of code - run --update-baseline")]
    return []


def check_architecture_map(sources: Sources) -> List[Finding]:
    """Every module and coordinator of the code is named in docs/ARCHITECTURE.md."""
    text = sources.text(ARCHITECTURE_FILE) or ""
    modules = {module_of(path) for path in sources.tracked("src/*/*")} - {None}
    findings = [Finding("architecture-map", ARCHITECTURE_FILE, f"module src/{module}/ is not on "
                        "the map") for module in sorted(modules) if f"src/{module}/" not in text]
    for header in sources.tracked(COORDINATOR_HEADERS):
        name = Path(header).name
        if name not in text:
            findings.append(Finding("architecture-map", ARCHITECTURE_FILE,
                                    f"coordinator {name} is not on the map"))
    return findings


# --- design documents -------------------------------------------------------------------

def design_documents(sources: Sources) -> Dict[str, str]:
    return {path: sources.text(path) or "" for path in sources.tracked(f"{DESIGN_DIR}/*.md")
            if Path(path).name not in ("README.md", "TEMPLATE.md")}


def design_status(text: str) -> str:
    match = DESIGN_STATUS.search(text)
    return match.group("status") if match else ""


def check_design_document(path: str, text: str) -> List[Finding]:
    findings = []
    status = design_status(text)
    if status not in DESIGN_STATUSES:
        findings.append(Finding(RULE_DESIGN, path, "**Status:** must be one of "
                                f"{', '.join(DESIGN_STATUSES)}"))
    headings = set(re.findall(r"^##\s+(?:\d+\.\s*)?(.+?)\s*$", text, re.MULTILINE))
    for section in DESIGN_SECTIONS:
        if section not in headings:
            findings.append(Finding(RULE_DESIGN, path, f"section \"{section}\" of "
                                    f"{DESIGN_DIR}/TEMPLATE.md is missing"))
    if status == STATUS_APPROVED and not DESIGN_REVIEW.search(text):
        findings.append(Finding(RULE_DESIGN, path, "approved without the **Review:** line of the "
                                "review"))
    return findings


def check_designs(change: Change, sources: Sources, baseline: dict) -> List[Finding]:
    documents = design_documents(sources)
    findings = []
    for path in sorted(p for p in change.changed_files() if p in documents):
        findings += check_design_document(path, documents[path])
    approved = {file for text in documents.values() if design_status(text) == STATUS_APPROVED
                for file in DESIGN_PATH.findall(text)}
    known = set(baseline.get(KEY_BEFORE_DESIGNS, []))
    for path in sorted(p for p in change.added if is_code(p)):
        if path not in known and path not in approved:
            findings.append(Finding(RULE_DESIGN, path, "new file without an approved design "
                                    f"document that lists it ({DESIGN_DIR}/README.md)", 1))
    return findings


# --- duplication (jscpd) ----------------------------------------------------------------

def duplicated_lines(report: dict) -> Dict[str, Set[int]]:
    lines: Dict[str, Set[int]] = {}
    for clone in report.get("duplicates", []):
        for side in (clone["firstFile"], clone["secondFile"]):
            name = Path(side["name"]).as_posix()
            lines.setdefault(name, set()).update(range(side["start"], side["end"] + 1))
    return lines


def run_jscpd() -> Optional[dict]:
    npx = shutil.which("npx")
    if not npx:
        return None
    with tempfile.TemporaryDirectory() as output:
        command = [npx, "--yes", JSCPD, "--min-tokens", str(JSCPD_MIN_TOKENS), "--format", "cpp",
                   "--reporters", "json", "--output", output, "--silent", *CODE_FOLDERS]
        subprocess.run(command, cwd=REPO_ROOT, capture_output=True, check=False)
        report = Path(output) / "jscpd-report.json"
        return json.loads(report.read_text(encoding=ENCODING)) if report.is_file() else None


def new_code_lines(change: Change, sources: Sources) -> Dict[str, Set[int]]:
    """The changed lines of the program's code that hold code (not blank, not comments)."""
    code: Dict[str, Set[int]] = {}
    for path, number, line in changed_lines_of_code(change, sources):
        if code_part(line).strip():
            code.setdefault(path, set()).add(number)
    return code


def check_duplication(change: Change, sources: Sources, required: bool) -> List[Finding]:
    new_lines = new_code_lines(change, sources)
    total = sum(len(numbers) for numbers in new_lines.values())
    if total < MIN_NEW_LINES_FOR_RATIOS:
        return []
    report = run_jscpd()
    if report is None:
        message = "jscpd could not run (Node.js npx missing?) - duplication not checked"
        if required:
            return [Finding("duplication", ".", message)]
        print(f"[WARNING] {message}")
        return []
    duplicated = duplicated_lines(report)
    hit = {path: numbers & duplicated.get(path, set()) for path, numbers in new_lines.items()}
    count = sum(len(numbers) for numbers in hit.values())
    percent = 100.0 * count / total
    if percent <= MAX_DUPLICATION_PERCENT:
        return []
    return [Finding("duplication", path, f"{len(numbers)} changed lines are duplicated "
                    f"({percent:.1f} % of {total} new lines, limit {MAX_DUPLICATION_PERCENT} %)",
                    min(numbers)) for path, numbers in sorted(hit.items()) if numbers]


# --- coverage (diff-cover) ------------------------------------------------------------------

def check_coverage(report: Path, base_commit: str) -> List[Finding]:
    tool = shutil.which("diff-cover")
    if not tool:
        return [Finding(RULE_COVERAGE, str(report), "diff-cover is missing: pip install "
                        "diff-cover")]
    if not report.is_file():
        return [Finding(RULE_COVERAGE, str(report), "coverage report not found")]
    with tempfile.TemporaryDirectory() as folder:
        diff = Path(folder) / "changes.diff"
        diff.write_text(changed_lines_diff(base_commit, staged=False), encoding=ENCODING)
        command = [tool, str(report), f"--diff-file={diff}",
                   f"--fail-under={MIN_COVERAGE_PERCENT}"]
        result = subprocess.run(command, cwd=REPO_ROOT, capture_output=True, text=True,
                                check=False)
    print(result.stdout.strip())
    if result.returncode == 0:
        return []
    return [Finding(RULE_COVERAGE, str(report), "coverage of the changed lines is under "
                    f"{MIN_COVERAGE_PERCENT} % (diff-cover above)")]


# --- clang-tidy checks of the SonarQube profile -------------------------------------------

def profile_checks() -> str:
    """--checks of clang-tidy that give what the SonarQube profile counts: every check but the
    ones scripts/sonar_analysis.py leaves out and the ones the profile does not use."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from sonar_analysis import DISABLED_CHECKS  # pylint: disable=import-outside-toplevel
    rows = (REPO_ROOT / PROFILE_FILE).read_text(encoding=ENCODING).splitlines()
    inactive = [row.strip() for row in rows if row.strip() and not row.startswith("#")]
    return ",".join(["*", *(f"-{check}" for check in [*DISABLED_CHECKS, *inactive])])


# --- baseline updates ---------------------------------------------------------------------

def code_files(sources: Sources) -> List[str]:
    return [path for path in sources.files() if is_code(path)]


def measure_all(sources: Sources) -> Tuple[dict, dict]:
    """({file: metrics over the limits}, {file: {function: metrics over the limits}})."""
    analyzer = lizard_analyzer()
    files: Dict[str, dict] = {}
    functions: Dict[str, dict] = {}
    for path in code_files(sources):
        file_metrics, function_metrics = measure(analyzer, path, sources.text(path))
        if over_limits(file_metrics):
            files[path] = over_limits(file_metrics)
        over = {name: over_limits(metrics) for name, metrics in function_metrics.items()}
        if any(over.values()):
            functions[path] = {name: metrics for name, metrics in over.items() if metrics}
    return files, functions


def current_state(sources: Sources) -> dict:
    """The baseline that the code has now."""
    files, functions = measure_all(sources)
    paths = code_files(sources)
    module_includes = {}
    for path in paths:
        headers = sorted({header for _, header in forbidden_includes(path, sources.text(path))})
        if headers:
            module_includes[path] = headers
    singletons = sorted(path for path in paths
                        if any(SINGLETON.search(code_part(line))
                               for line in sources.text(path).splitlines()))
    size = main_window_size(sources)
    return {KEY_FILES: files, KEY_FUNCTIONS: functions, KEY_INCLUDES: module_includes,
            KEY_SINGLETONS: singletons, KEY_MAIN_WINDOW: size,
            KEY_BEFORE_DESIGNS: sorted(paths)}


def lowered(old: Dict[str, dict], new: Dict[str, dict]) -> Dict[str, dict]:
    """The entries of old still over a limit in new, each metric at most its old value."""
    result = {}
    for key, metrics in old.items():
        current = new.get(key, {})
        kept = {rule: min(value, current[rule]) for rule, value in metrics.items()
                if rule in current}
        if kept:
            result[key] = kept
    return result


def lowered_functions(old: Dict[str, dict], new: Dict[str, dict]) -> Dict[str, dict]:
    result = {}
    for path, entries in old.items():
        kept = lowered(entries, new.get(path, {}))
        if kept:
            result[path] = kept
    return result


def kept_lists(old: Dict[str, list], new: Dict[str, list]) -> Dict[str, list]:
    """The items of old that new still has, per file."""
    result = {}
    for path, items in old.items():
        kept = sorted(set(items) & set(new.get(path, [])))
        if kept:
            result[path] = kept
    return result


def tightened(old: dict, state: dict) -> dict:
    """The old baseline lowered to the code: nothing is added and nothing grows."""
    return {
        KEY_FILES: lowered(old.get(KEY_FILES, {}), state[KEY_FILES]),
        KEY_FUNCTIONS: lowered_functions(old.get(KEY_FUNCTIONS, {}), state[KEY_FUNCTIONS]),
        KEY_INCLUDES: kept_lists(old.get(KEY_INCLUDES, {}), state[KEY_INCLUDES]),
        KEY_SINGLETONS: sorted(set(old.get(KEY_SINGLETONS, [])) & set(state[KEY_SINGLETONS])),
        KEY_MAIN_WINDOW: min(old.get(KEY_MAIN_WINDOW, state[KEY_MAIN_WINDOW]),
                             state[KEY_MAIN_WINDOW]),
        KEY_BEFORE_DESIGNS: sorted(set(old.get(KEY_BEFORE_DESIGNS, []))
                                   & set(state[KEY_BEFORE_DESIGNS])),
    }


def update_baseline(sources: Sources, initial: bool) -> None:
    state = current_state(sources)
    baseline = state if initial else tightened(load_baseline(), state)
    baseline["about"] = ("The ratchet of scripts/quality_gate.py (docs/QUALITY_GATE.md): code "
                         "over the limits, which may only shrink; --update-baseline only lowers it")
    save_baseline(baseline)
    functions = sum(len(entries) for entries in baseline[KEY_FUNCTIONS].values())
    print(f"[OK] {BASELINE_FILE}: {functions} functions and {len(baseline['files'])} files "
          "over the limits")


# --- report -------------------------------------------------------------------------------

def report(findings: List[Finding], allowed: List[Finding]) -> None:
    for finding in allowed:
        print(f"[EXCEPTION] {finding.rule}: {finding.path}:{finding.line}: {finding.message}")
    for finding in findings:
        place = f"{finding.path}:{finding.line}" if finding.line else finding.path
        print(f"[FAIL] {finding.rule}: {place}: {finding.message}")
        if os.environ.get("GITHUB_ACTIONS") == "true":
            line = f",line={finding.line}" if finding.line else ""
            print(f"::error file={finding.path}{line},title=Quality gate ({finding.rule})::"
                  f"{finding.message}")
    counts = Counter(finding.rule for finding in findings)
    summary = ", ".join(f"{rule} {count}" for rule, count in sorted(counts.items()))
    print(f"Quality gate: {'FAILED - ' + summary if findings else 'passed'}")
    write_step_summary(findings)


def write_step_summary(findings: List[Finding]) -> None:
    """The findings on the summary page of the CI run (GitHub Actions)."""
    summary_file = os.environ.get("GITHUB_STEP_SUMMARY")
    if not summary_file:
        return
    with open(summary_file, "a", encoding=ENCODING) as out:
        out.write(f"### Quality gate: {'failed' if findings else 'passed'}\n\n")
        out.writelines(f"- `{f.rule}` {f.path}:{f.line} {f.message}\n" for f in findings)


def run_checks(args: argparse.Namespace) -> List[Finding]:
    base_commit = merge_base(args.base)
    if args.coverage_only:
        return check_coverage(Path(args.coverage_xml), base_commit)
    change = read_change(base_commit, args.staged)
    baseline = load_baseline()
    with Sources(args.staged) as sources:
        findings = check_metrics(change, sources, baseline)
        findings += check_text(change, sources)
        findings += check_boundaries(change, sources, baseline)
        findings += check_forbidden(change, sources, baseline)
        findings += check_main_window(change, sources, baseline)
        findings += check_architecture_map(sources)
        findings += check_designs(change, sources, baseline)
        if not args.no_duplication:
            findings += check_duplication(change, sources,
                                          required=os.environ.get("CI") == "true")
    if args.coverage_xml:
        findings += check_coverage(Path(args.coverage_xml), base_commit)
    return findings


def parse_args(argv: Optional[Iterable[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--base", default="origin/main")
    parser.add_argument("--coverage-xml")
    for flag in ("--staged", "--coverage-only", "--no-duplication", "--update-baseline",
                 "--init-baseline", "--clang-tidy-checks"):
        parser.add_argument(flag, action="store_true")
    return parser.parse_args(argv)


def main(argv: Optional[Iterable[str]] = None) -> int:
    args = parse_args(argv)
    if args.coverage_only and not args.coverage_xml:
        print("[ERROR] --coverage-only needs --coverage-xml", file=sys.stderr)
        return 2
    if args.clang_tidy_checks:
        print(profile_checks())
        return 0
    if args.update_baseline or args.init_baseline:
        with Sources(args.staged) as sources:
            update_baseline(sources, initial=args.init_baseline)
        return 0
    try:
        findings = run_checks(args)
    except RuntimeError as error:
        print(f"[ERROR] {error}", file=sys.stderr)
        return 2
    exceptions = load_exceptions()
    allowed = [finding for finding in findings if excepted(finding, exceptions)]
    failing = [finding for finding in findings if finding not in allowed]
    report(failing, allowed)
    return 1 if failing else 0


if __name__ == "__main__":
    sys.exit(main())
