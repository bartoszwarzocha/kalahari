#!/usr/bin/env python3
"""
sonar_new_issues.py - SonarQube issues in the lines a branch changes.

SonarQube Community Build analyses one branch per project. The branch of a piece of
work is analysed into a project of its own (sonar_analysis.py --project), where the
first analysis counts every line as new; this script keeps the issues, security
hotspots and coverage of the lines the branch adds or changes since a commit (its
merge base with main), which is what the quality gate checks after the merge.

Usage (in the repository, with the branch checked out and analysed):
    python scripts/sonar_new_issues.py --project kalahari-check --base origin/main
    python scripts/sonar_new_issues.py --project kalahari-check --base origin/main \\
        --coverage-report build-windows/sonar/coverage/coverage-report/sonarqube.xml

Options:
    --project KEY       SonarQube project of the analysis of the branch
    --base COMMIT       the lines changed since this commit count (default: origin/main;
                        the merge base of HEAD and COMMIT is taken)
    --coverage-report F SonarQube generic coverage report (CI artifact "coverage-report")
                        for the coverage of the changed lines
    --host URL          SonarQube server (default: $SONAR_HOST_URL or http://localhost:9000)
    --json FILE         also write the result as JSON

The SONAR_TOKEN environment variable holds the SonarQube user token.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ElementTree
from collections import Counter, defaultdict
from pathlib import Path
from typing import Dict, List, Optional, Set

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_HOST = "http://localhost:9000"
SEVERITY_ORDER = ["BLOCKER", "CRITICAL", "MAJOR", "MINOR", "INFO"]
PAGE_SIZE = 500
FILES_PER_REQUEST = 40      # files of one request (the list goes into the URL)


def fail(message: str) -> None:
    print(f"[ERROR] {message}", file=sys.stderr)
    sys.exit(1)


def git(*args: str) -> str:
    result = subprocess.run(["git", *args], cwd=REPO_ROOT, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", check=False)
    if result.returncode != 0:
        fail(f"git {' '.join(args)}: {result.stderr.strip()}")
    return result.stdout


def changed_lines(base: str) -> Dict[str, Set[int]]:
    """{repository-relative path: numbers of the lines HEAD adds or changes since base}."""
    merge_base = git("merge-base", "HEAD", base).strip()
    lines: Dict[str, Set[int]] = defaultdict(set)
    current: Optional[str] = None
    # The histogram algorithm: on a file most of which went to other files, git's default
    # one gives up on the shortest difference and shows lines that stayed as added
    for line in git("diff", "-U0", "--no-color", "--no-renames", "--diff-algorithm=histogram",
                    merge_base, "HEAD").splitlines():
        if line.startswith("+++ "):
            name = line[4:]
            current = name[2:] if name.startswith("b/") else None
        elif line.startswith("@@") and current:
            match = re.search(r"\+(\d+)(?:,(\d+))?", line)
            first, count = int(match.group(1)), int(match.group(2) or "1")
            lines[current].update(range(first, first + count))
    return {path: numbers for path, numbers in lines.items() if numbers}


class SonarQube:
    def __init__(self, host: str, token: str):
        self.host = host.rstrip("/")
        self.token = token

    def get(self, path: str, **params) -> dict:
        url = f"{self.host}{path}?{urllib.parse.urlencode(params)}"
        request = urllib.request.Request(url)
        request.add_header("Authorization", f"Bearer {self.token}")
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        try:
            with opener.open(request, timeout=120) as response:
                return json.loads(response.read().decode("utf-8"))
        except urllib.error.HTTPError as error:
            fail(f"GET {path}: HTTP {error.code} {error.read().decode('utf-8', 'replace')[:300]}")
        except urllib.error.URLError as error:
            fail(f"GET {path}: {error.reason} - is SonarQube running at {self.host}?")
        return {}

    def pages(self, path: str, key: str, **params) -> List[dict]:
        items: List[dict] = []
        page = 1
        while True:
            data = self.get(path, ps=PAGE_SIZE, p=page, **params)
            items.extend(data.get(key, []))
            total = data.get("paging", {}).get("total", data.get("total", 0))
            if page * PAGE_SIZE >= total or not data.get(key):
                return items
            page += 1


def severity_of(issue: dict) -> str:
    """The severity SonarQube shows: the highest of the issue's impacts, else the old one."""
    impacts = [impact.get("severity", "") for impact in issue.get("impacts", [])]
    named = {"HIGH": "CRITICAL", "MEDIUM": "MAJOR", "LOW": "MINOR"}
    candidates = [named.get(value, value) for value in impacts] or [issue.get("severity", "INFO")]
    return min(candidates, key=lambda value: SEVERITY_ORDER.index(value)
               if value in SEVERITY_ORDER else len(SEVERITY_ORDER))


def coverage_of_lines(report: Path, lines: Dict[str, Set[int]]) -> Optional[tuple]:
    """(covered, to cover) among the changed lines, from a generic coverage report."""
    if not report.exists():
        fail(f"{report} not found")
    covered = to_cover = 0
    for file in ElementTree.parse(report).getroot().iter("file"):
        path = file.get("path", "").replace("\\", "/")
        relative = path[len(str(REPO_ROOT).replace("\\", "/")) + 1:] \
            if os.path.isabs(path) else path
        wanted = lines.get(relative)
        if not wanted:
            continue
        for line in file.iter("lineToCover"):
            if int(line.get("lineNumber", "0")) in wanted:
                to_cover += 1
                covered += line.get("covered") == "true"
    return (covered, to_cover) if to_cover else None


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="SonarQube issues in the changed lines")
    parser.add_argument("--project", required=True)
    parser.add_argument("--base", default="origin/main")
    parser.add_argument("--coverage-report", type=Path)
    parser.add_argument("--host")
    parser.add_argument("--json", type=Path)
    return parser.parse_args()


def server_of(host: Optional[str]) -> SonarQube:
    """The server of the options or the environment, with the user token of SONAR_TOKEN."""
    token = os.environ.get("SONAR_TOKEN")
    if not token:
        fail("SONAR_TOKEN is not set - the SonarQube API needs a user token")
    return SonarQube(host or os.environ.get("SONAR_HOST_URL") or DEFAULT_HOST, token)


def analysed_files(server: SonarQube, project: str) -> Dict[str, str]:
    """{path: qualifier} of the files SonarQube analysed (sonar-project.properties).

    Only they can be asked about; FIL is a source file, UTS a test file.
    """
    analysed = {component.get("path"): component.get("qualifier") for component in server.pages(
        "/api/components/tree", "components", component=project, qualifiers="FIL,UTS")}
    if not analysed:
        fail(f"project {project} has no analysed files - run sonar_analysis.py "
             f"--project {project} first")
    return analysed


def request_chunks(paths: List[str], analysed: Dict[str, str]) -> List[List[str]]:
    """The paths in groups of one request: one kind of file, at most FILES_PER_REQUEST."""
    chunks = []
    for qualifier in sorted({analysed[path] for path in paths}):
        same = [path for path in paths if analysed[path] == qualifier]
        chunks += [same[i:i + FILES_PER_REQUEST] for i in range(0, len(same), FILES_PER_REQUEST)]
    return chunks


def in_changed_lines(lines: Dict[str, Set[int]], path: str, line: Optional[int]) -> bool:
    """Whether a finding is in a changed line; one of a whole file counts in a changed file."""
    return path in lines and (line is None or line in lines[path])


def issues_in(server: SonarQube, prefix: str, chunk: List[str],
              lines: Dict[str, Set[int]]) -> List[dict]:
    """The open issues of the changed lines of the files of one request."""
    found = []
    for issue in server.pages("/api/issues/search", "issues", resolved="false",
                              components=",".join(prefix + path for path in chunk)):
        path = issue.get("component", "")[len(prefix):]
        line = issue.get("line")
        if in_changed_lines(lines, path, line):
            found.append({"file": path, "line": line, "rule": issue["rule"],
                          "severity": severity_of(issue), "type": issue.get("type", ""),
                          "message": issue.get("message", "")})
    return found


def hotspots_in(server: SonarQube, project: str, chunk: List[str],
                lines: Dict[str, Set[int]]) -> List[dict]:
    """The security hotspots of the changed lines of the files of one request."""
    prefix = f"{project}:"
    found = []
    for hotspot in server.pages("/api/hotspots/search", "hotspots", project=project,
                                files=",".join(chunk)):
        path = hotspot.get("component", "")[len(prefix):]
        line = hotspot.get("line")
        if in_changed_lines(lines, path, line):
            found.append({"file": path, "line": line, "rule": hotspot.get("ruleKey", ""),
                          "message": hotspot.get("message", "")})
    return found


def print_findings(issues: List[dict], hotspots: List[dict]) -> None:
    """The issues, most severe first, and the hotspots."""
    counts = Counter(item["severity"] for item in issues)
    print(f"[RESULT] {len(issues)} issues in the changed lines: " +
          ", ".join(f"{name} {counts[name]}" for name in SEVERITY_ORDER if counts[name]))
    for item in issues:
        where = f"{item['file']}:{item['line']}" if item["line"] else f"{item['file']} (file)"
        print(f"  {item['severity']:<8} {item['rule']:<55} {where}  {item['message']}")
    print(f"[RESULT] {len(hotspots)} security hotspots in the changed lines")
    for item in hotspots:
        print(f"  {item['rule']:<55} {item['file']}:{item['line']}  {item['message']}")


def print_coverage(report: Path, lines: Dict[str, Set[int]]) -> Optional[tuple]:
    """The coverage of the changed lines from the report; (covered, to cover) or None."""
    coverage = coverage_of_lines(report, lines)
    if coverage:
        print(f"[RESULT] coverage of the changed lines: "
              f"{100.0 * coverage[0] / coverage[1]:.1f}% ({coverage[0]}/{coverage[1]})")
    else:
        print("[RESULT] the coverage report has no line to cover among the changed lines")
    return coverage


def main() -> None:
    sys.stdout.reconfigure(line_buffering=True)
    args = parse_arguments()
    server = server_of(args.host)
    lines = changed_lines(args.base)
    head = git("rev-parse", "--short", "HEAD").strip()
    print(f"[INFO] {len(lines)} files changed since {args.base} (HEAD {head})")

    analysed = analysed_files(server, args.project)
    paths = sorted(path for path in lines if path in analysed)
    print(f"[INFO] {len(paths)} of them analysed by SonarQube")
    issues = []
    hotspots = []
    for chunk in request_chunks(paths, analysed):
        issues += issues_in(server, f"{args.project}:", chunk, lines)
        hotspots += hotspots_in(server, args.project, chunk, lines)

    issues.sort(key=lambda item: (SEVERITY_ORDER.index(item["severity"])
                                  if item["severity"] in SEVERITY_ORDER else 9,
                                  item["file"], item["line"] or 0))
    print_findings(issues, hotspots)
    coverage = print_coverage(args.coverage_report, lines) if args.coverage_report else None

    if args.json:
        args.json.write_text(json.dumps({"head": head, "base": args.base, "issues": issues,
                                         "hotspots": hotspots, "coverage": coverage},
                                        ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
