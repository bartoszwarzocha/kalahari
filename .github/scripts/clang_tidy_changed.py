#!/usr/bin/env python3
"""Run clang-tidy on the changed lines of a pull request.

Reads a diff made with -U0 on stdin (after drop_hunks_without_code.py) and runs
clang-tidy only where the diff can get a finding, reporting only the changed lines
(-line-filter):

- every changed source file of the compilation database;
- every changed header in one translation unit that includes it (Ninja's dependency log
  of the build): the first changed source that includes it, else the unit that includes
  the most of the headers left. clang-tidy-diff analyses a header on its own, with the
  compile command of a file it guesses from the name, which can lack the header's include
  folders (tests/include/kalahari_tests/gui/document_window.h got the command of
  src/gui/document_windows.cpp); and it analyses a header included by many changed files
  once more for each of them.

Usage (.github/workflows/ci-linux.yml):
    git diff -U0 origin/main...HEAD -- '*.cpp' '*.h' \\
        | python3 .github/scripts/drop_hunks_without_code.py \\
        | python3 .github/scripts/clang_tidy_changed.py -p build -j 4 \\
            --checks "$(python3 scripts/quality_gate.py --clang-tidy-checks)" \\
            --ignore 'tests/*:readability-magic-numbers' --shard 1/4

With --shard I/N it checks only every N-th of those units, from the I-th on (in the order
of their paths), so that N jobs share the work; every changed header still gets exactly one
unit, in the shard of that unit.

--checks gives clang-tidy's --checks (the rules of the SonarQube profile); the options of the
checks stay those of .clang-tidy. --ignore GLOB:CHECK does not count a finding of the check in
the files the glob matches (the exclusions of sonar-project.properties); a finding that names
several checks (aliases) is not counted when every one of them is ignored.

A finding counts when it is located in the project's code (src/, include/, tests/), and
every compiler error does (a unit that does not compile is not checked). clang-tidy also
shows a finding located in a library's header when one of its notes points into a changed
line: the static analyzer's path through Qt's QWeakPointer (every QPointer) ends in a "use
of memory after it is freed" inside qsharedpointer_impl.h, which the reference counting rules
out, and NOLINT cannot reach a line in Qt's header. Such findings are listed as not counted,
and so are the findings that scripts/clang_tidy_exceptions.py excuses (the same ones that the
SonarQube analysis leaves out, docs/QUALITY_GATE.md).

Exit status: 1 when a unit has a finding that counts in a changed line (.clang-tidy makes
every warning an error) or clang-tidy fails on it; 0 otherwise.
"""
import argparse
import concurrent.futures
import fnmatch
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from clang_tidy_exceptions import exception_of  # noqa: E402  (the path is set just above)

SOURCE_SUFFIXES = (".cpp", ".cc", ".cxx", ".c")
HEADER_SUFFIXES = (".h", ".hpp", ".hxx")
SUMMARY = re.compile(r"^\d+ warnings? (and \d+ errors? )?generated\.$")
DIAGNOSTIC = re.compile(r"^(?P<path>.+?):(?P<line>\d+):(?P<column>\d+): "
                        r"(?P<level>warning|error): (?P<message>.*?)"
                        r"(?: \[(?P<checks>[^\]]+)\])?$")
PROJECT_FOLDERS = ("src", "include", "tests")


def changed_lines(diff: str) -> Dict[str, List[Tuple[int, int]]]:
    """{repository-relative path: [(first, last) line ranges the diff adds or changes]}."""
    ranges: Dict[str, List[Tuple[int, int]]] = {}
    current = None
    for line in diff.splitlines():
        if line.startswith("+++ "):
            name = line[4:].strip()
            current = name[2:] if name.startswith("b/") else None
        elif line.startswith("@@") and current:
            match = re.search(r"\+(\d+)(?:,(\d+))?", line)
            first, count = int(match.group(1)), int(match.group(2) or "1")
            if count > 0:
                ranges.setdefault(current, []).append((first, first + count - 1))
    return ranges


def key(path: Path) -> str:
    return os.path.normcase(os.path.normpath(str(path)))


def names(path: str) -> List[str]:
    """The names clang-tidy may give a file: it keeps a finding whose file name ends with a
    name of the filter. On Windows the folder of an #include has backslashes and the
    included name slashes, so every split of the path is given."""
    if os.name != "nt":
        return [path]
    parts = path.split("/")
    variants = {path, "\\".join(parts)}
    for split in range(1, len(parts)):
        variants.add("\\".join(parts[:split]) + "\\" + "/".join(parts[split:]))
    return sorted(variants)


def read_dependencies(build: Path, objects: Dict[str, str]) -> Dict[str, Set[str]]:
    """{source key: keys of the headers it includes}, from Ninja's dependency log."""
    ninja = shutil.which("ninja")
    if not ninja:
        return {}
    deps = subprocess.run([ninja, "-C", str(build), "-t", "deps"], capture_output=True,
                          text=True, check=False).stdout
    headers_of: Dict[str, Set[str]] = {}
    current = None
    for line in deps.splitlines():
        if ": #deps" in line and not line[:1].isspace():
            output, _, state = line.partition(": #deps")
            current = objects.get(key(build / output)) if "(VALID)" in state else None
            if current is not None:
                headers_of.setdefault(current, set())
        elif current is not None and line.strip():
            headers_of[current].add(key(build / line.strip()))   # an absolute path stays
    return headers_of


def preprocessor_arguments(entry: Dict) -> List[str]:
    """The compiler's arguments of a compilation database entry without its output (-o, -c),
    with -M: the make rule of the files the unit includes, on stdout (GCC and Clang)."""
    arguments = iter(entry.get("arguments") or shlex.split(entry["command"]))
    kept: List[str] = []
    for argument in arguments:
        if argument == "-o":
            next(arguments, None)
        elif argument != "-c":
            kept.append(argument)
    return kept + ["-M"]


def rule_prerequisites(rule: str) -> List[str]:
    """The prerequisites of a make rule written by -M (lines joined by backslashes)."""
    return shlex.split(rule.replace("\\\n", " ").partition(":")[2])


def included_files(entry: Dict) -> Set[str]:
    """Keys of the files a unit includes, from the compiler; none when the compiler cannot read
    the unit (a source that the build generates and has not made)."""
    directory = Path(entry["directory"])
    result = subprocess.run(preprocessor_arguments(entry), cwd=directory, capture_output=True,
                            text=True, check=False)
    if result.returncode != 0:
        return set()
    return {key(directory / name) for name in rule_prerequisites(result.stdout)}


def scan_dependencies(entries: Dict[str, Dict], jobs: int) -> Dict[str, Set[str]]:
    """{source key: keys of the files it includes} of the given units, from the compiler."""
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        return dict(zip(entries, pool.map(included_files, entries.values())))


def in_project(path: str, root: Path) -> bool:
    """Whether a file named in clang-tidy's output is the project's code."""
    try:
        parts = Path(path).resolve().relative_to(root.resolve()).parts
    except (OSError, ValueError):
        return False
    return bool(parts) and parts[0] in PROJECT_FOLDERS


def ignored(path: str, checks: str, root: Path, ignores: List[Tuple[str, str]]) -> bool:
    """Whether every check of a finding is ignored in its file (--ignore GLOB:CHECK)."""
    names = [name for name in checks.split(",") if name and name != "-warnings-as-errors"]
    try:
        relative = Path(path).resolve().relative_to(root.resolve()).as_posix()
    except (OSError, ValueError):
        return False
    return bool(names) and all(any(fnmatch.fnmatch(relative, glob) and name == check
                                   for glob, check in ignores) for name in names)


def reason_not_counted(finding: re.Match, root: Path,
                       ignores: List[Tuple[str, str]]) -> Optional[str]:
    """Why a finding (a match of DIAGNOSTIC) does not count, or None when it counts."""
    path, checks = finding.group("path"), finding.group("checks") or ""
    if not in_project(path, root) and "clang-diagnostic-error" not in checks:
        return "outside the project's code"
    if ignored(path, checks, root, ignores):
        return "ignored in its files"
    return exception_of(path, int(finding.group("line")), int(finding.group("column")),
                        finding.group("message"), checks)


def counted(output: str, root: Path, ignores: Optional[List[Tuple[str, str]]] = None
            ) -> Tuple[List[str], List[Tuple[str, str]]]:
    """(the blocks of findings that count, (the reason, the first line) of each one that does
    not) of a unit's clang-tidy output: a block is a finding with its notes and source lines."""
    blocks: List[Tuple[Optional[str], List[str]]] = []
    lead: List[str] = []
    for line in output.splitlines():
        if SUMMARY.match(line):
            continue
        match = DIAGNOSTIC.match(line)
        if match:
            blocks.append((reason_not_counted(match, root, ignores or []), [line]))
        elif blocks:
            blocks[-1][1].append(line)
        elif line.strip():
            lead.append(line)
    kept = ["\n".join(lines) for reason, lines in blocks if reason is None]
    dropped = [(reason, lines[0]) for reason, lines in blocks if reason is not None]
    if kept and lead:
        kept.insert(0, "\n".join(lead))
    return kept, dropped


def shard_argument(text: str) -> Tuple[int, int]:
    """--shard I/N: (I, N) with 1 <= I <= N."""
    index, _, count = text.partition("/")
    if not (index.isdigit() and count.isdigit() and 1 <= int(index) <= int(count)):
        raise argparse.ArgumentTypeError(f"not I/N with 1 <= I <= N: {text}")
    return int(index), int(count)


def shard_of(units: List[str], shard: Tuple[int, int]) -> List[str]:
    """The units of shard (I, N): every N-th unit in the order of their paths, from the I-th on."""
    index, count = shard
    return sorted(units)[index - 1::count]


class Database:
    """The compilation database: its units, their entries and the units of the objects."""

    def __init__(self, build: Path):
        self.units: Dict[str, Path] = {}       # source key -> source path
        self.entries: Dict[str, Dict] = {}     # source key -> its first entry
        self.objects: Dict[str, str] = {}      # object key -> source key
        text = (build / "compile_commands.json").read_text(encoding="utf-8")
        for entry in json.loads(text):
            source = Path(entry["directory"]) / entry["file"]
            self.units.setdefault(key(source), source)
            self.entries.setdefault(key(source), entry)
            if "output" in entry:
                self.objects[key(Path(entry["directory"]) / entry["output"])] = key(source)


def dependencies(build: Path, database: Database, jobs: int) -> Dict[str, Set[str]]:
    """{source key: keys of the files it includes}: Ninja's dependency log of the units the
    build has compiled, the compiler for the others (a build of the generated files only)."""
    headers_of = read_dependencies(build, database.objects)
    unknown = {unit: entry for unit, entry in database.entries.items() if unit not in headers_of}
    if unknown:
        started = time.monotonic()
        headers_of.update(scan_dependencies(unknown, jobs))
        print(f"clang-tidy: the includes of {len(unknown)} translation units the build has not "
              f"compiled, from the compiler ({time.monotonic() - started:.0f} s)", flush=True)
    return headers_of


def choose_units(units: Dict[str, Path], headers_of: Dict[str, Set[str]],
                 changed: Dict[str, str]) -> Tuple[List[str], Dict[str, str]]:
    """The units to check and {header key: the unit that checks it}: every changed source of
    the database; each changed header in the first changed source that includes it, else in
    the unit that includes the most of the headers left."""
    chosen = sorted(unit for unit in units if unit in changed)
    owner: Dict[str, str] = {}
    headers = {path for path in changed if path.endswith(HEADER_SUFFIXES)}
    for unit in chosen:
        for header in sorted((headers_of.get(unit, set()) & headers) - owner.keys()):
            owner[header] = unit
    left = headers - owner.keys()
    for unit in sorted(units, key=lambda unit: (-len(headers_of.get(unit, set()) & left), unit)):
        covered = headers_of.get(unit, set()) & left
        if not covered:
            break
        chosen.append(unit)
        owner.update(dict.fromkeys(covered, unit))
        left -= covered
    return chosen, owner


def report_unchecked(units: Dict[str, Path], changed: Dict[str, str],
                     owner: Dict[str, str]) -> None:
    for path in sorted(path for path in changed
                       if path.endswith(HEADER_SUFFIXES) and path not in owner):
        print(f"clang-tidy: no translation unit includes {changed[path]} - not checked")
    for path in sorted(changed[path] for path in changed
                       if path.endswith(SOURCE_SUFFIXES) and path not in units):
        print(f"clang-tidy: {path} is not in the compilation database - not checked")


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("-p", dest="build", required=True, help="build folder")
    parser.add_argument("-j", dest="jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--clang-tidy", default=None, help="clang-tidy executable")
    parser.add_argument("--extra-arg", action="append", default=[],
                        help="extra compiler argument (as clang-tidy's --extra-arg)")
    parser.add_argument("--checks", default=None, help="clang-tidy's --checks")
    parser.add_argument("--ignore", action="append", default=[], metavar="GLOB:CHECK",
                        help="a check whose findings do not count in the files of the glob")
    parser.add_argument("--shard", type=shard_argument, default=(1, 1), metavar="I/N",
                        help="check only the I-th of N shares of the units")
    return parser.parse_args()


class Checker:
    """Runs clang-tidy on units and judges what it reports."""

    def __init__(self, args: argparse.Namespace, root: Path, build: Path, units: Dict[str, Path]):
        self.args = args
        self.root = root
        self.build = build
        self.units = units
        self.ignores = [tuple(item.rsplit(":", 1)) for item in args.ignore]
        self.clang_tidy = args.clang_tidy or shutil.which("clang-tidy") or "clang-tidy"

    def run(self, unit: str, line_filter: str) -> Tuple[int, str]:
        command = [self.clang_tidy, "-p", str(self.build), "-quiet",
                   f"-line-filter={line_filter}"]
        if self.args.checks:
            command.append(f"--checks={self.args.checks}")
        command += [f"--extra-arg={extra}" for extra in self.args.extra_arg]
        result = subprocess.run(command + [str(self.units[unit])], capture_output=True,
                                text=True, check=False)
        return result.returncode, result.stdout + result.stderr

    def judge(self, returncode: int, output: str) -> bool:
        """Prints what a unit's run reports; whether it fails the check."""
        kept, dropped = counted(output, self.root, self.ignores)
        for reason, line in dropped:
            print(f"clang-tidy: not counted ({reason}): {line}", flush=True)
        if kept:
            print("\n".join(kept), flush=True)
        # 1 with findings: they are judged above; any other failure is clang-tidy's own
        broken = returncode not in (0, 1) or (returncode == 1 and not kept and not dropped)
        if broken:
            print(output.strip(), flush=True)
            print(f"clang-tidy: exit status {returncode}", flush=True)
        return bool(kept) or broken

    def check(self, filters: Dict[str, str]) -> bool:
        """Checks the units of {unit: its line filter}; whether any of them fails."""
        failed = False
        started = time.monotonic()
        with concurrent.futures.ThreadPoolExecutor(max_workers=self.args.jobs) as pool:
            futures = [pool.submit(self.run, unit, filters[unit]) for unit in sorted(filters)]
            for done, future in enumerate(concurrent.futures.as_completed(futures), start=1):
                failed = self.judge(*future.result()) or failed
                if done % 25 == 0 or done == len(futures):
                    minutes = (time.monotonic() - started) / 60
                    print(f"clang-tidy: {done}/{len(futures)} units, {minutes:.0f} min",
                          flush=True)
        return failed


def line_filters(chosen: List[str], owner: Dict[str, str], changed: Dict[str, str],
                 ranges: Dict[str, List[Tuple[int, int]]]) -> Dict[str, str]:
    """{unit: clang-tidy's -line-filter}: the changed lines of the unit and of its headers."""
    filters = {}
    for unit in chosen:
        files = [changed[unit]] if unit in changed else []
        files += sorted(changed[header] for header, checker in owner.items() if checker == unit)
        filters[unit] = json.dumps([{"name": name, "lines": [list(span) for span in ranges[path]]}
                                    for path in files for name in names(path)])
    return filters


def main() -> int:
    args = parse_arguments()
    root = Path.cwd()
    build = (root / args.build).resolve()
    ranges = changed_lines(sys.stdin.read())
    if not ranges:
        print("clang-tidy: no changed C++ line to check")
        return 0

    database = Database(build)
    changed = {key(root / path): path for path in ranges}
    has_headers = any(path.endswith(HEADER_SUFFIXES) for path in changed)
    headers_of = dependencies(build, database, args.jobs) if has_headers else {}
    chosen, owner = choose_units(database.units, headers_of, changed)
    report_unchecked(database.units, changed, owner)
    shard = shard_of(chosen, args.shard)
    if args.shard != (1, 1):
        print(f"clang-tidy: shard {args.shard[0]}/{args.shard[1]}: {len(shard)} of {len(chosen)} "
              "translation units", flush=True)
    if not shard:
        return 0
    print(f"clang-tidy: {len(shard)} translation units for {len(ranges)} changed files",
          flush=True)
    checker = Checker(args, root, build, database.units)
    return 1 if checker.check(line_filters(shard, owner, changed, ranges)) else 0


if __name__ == "__main__":
    sys.exit(main())
