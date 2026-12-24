#!/usr/bin/env python3
"""
Tests of scripts/quality_gate.py (the quality gate, docs/QUALITY_GATE.md), of the part of
.github/scripts/clang_tidy_changed.py that the gate adds (--ignore, --shard) and of the findings
of clang-tidy that the project does not count (scripts/clang_tidy_exceptions.py). Plain
unittest, run by CTest (scripts.quality_gate) and by the quality job of the CI. The tests that
measure code need lizard (pip install lizard==1.26.2) and are skipped without it; the ones that
build a repository need git.
"""

import contextlib
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Dict, Iterator
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / ".github" / "scripts"))

import clang_tidy_changed  # noqa: E402  (the paths are set just above)
import clang_tidy_exceptions  # noqa: E402
import quality_gate as gate  # noqa: E402
import sonar_analysis  # noqa: E402

needs_lizard = unittest.skipUnless(importlib.util.find_spec("lizard"), "lizard is not installed")
needs_git = unittest.skipUnless(shutil.which("git"), "git is not installed")

HEADER = "\n".join(gate.FILE_HEADER) + "\n"
GUI_HEADER = "kalahari/gui/main_window.h"
BUSY = "busy( int value)"    # lizard's long name of branches("busy", ...)


def branches(name: str, count: int) -> str:
    """A C++ function with count if statements: cyclomatic complexity count + 1."""
    body = "".join(f"    if (value == {index}) {{\n        return {index};\n    }}\n"
                   for index in range(count))
    return f"int {name}(int value)\n{{\n{body}    return -1;\n}}\n"


class FakeSources(gate.Sources):
    """Sources whose files are given as {path: text}."""

    def __init__(self, texts: Dict[str, str]):
        super().__init__(staged=False)
        self._texts = texts

    def _read(self, path: str):
        return self._texts.get(path)

    def files(self):
        return sorted(self._texts)


def changed(added=(), lines=None, deleted=()) -> gate.Change:
    return gate.Change(added=set(added), deleted=set(deleted), lines=dict(lines or {}))


def rules(findings) -> list:
    return sorted(finding.rule for finding in findings)


@contextlib.contextmanager
def outside_github() -> Iterator[None]:
    """No annotations or step summary of GitHub from the gates the tests run."""
    saved = {key: os.environ.pop(key) for key in ("GITHUB_ACTIONS", "GITHUB_STEP_SUMMARY", "CI")
             if key in os.environ}
    try:
        yield
    finally:
        os.environ.update(saved)


class DiffTests(unittest.TestCase):
    def test_lines_added_or_changed(self):
        diff = ("diff --git a/src/core/a.cpp b/src/core/a.cpp\n"
                "--- a/src/core/a.cpp\n+++ b/src/core/a.cpp\n"
                "@@ -3,0 +4,2 @@\n+x\n+y\n"
                "@@ -10 +12 @@\n-a\n+b\n"
                "@@ -20,2 +21,0 @@\n-c\n-d\n"
                "diff --git a/src/core/gone.cpp b/src/core/gone.cpp\n"
                "--- a/src/core/gone.cpp\n+++ /dev/null\n@@ -1,3 +0,0 @@\n-a\n-b\n-c\n")
        self.assertEqual(gate.parse_diff(diff), {"src/core/a.cpp": {4, 5, 12}})


class LineRuleTests(unittest.TestCase):
    def test_line_length_counts_tabs_as_eight(self):
        self.assertEqual(gate.line_findings("a.cpp", 1, "x" * 160), [])
        self.assertEqual(rules(gate.line_findings("a.cpp", 1, "x" * 161)), ["line-length"])
        self.assertEqual(rules(gate.line_findings("a.cpp", 1, "\t" * 20 + "x")),
                         ["line-length", "tab"])

    def test_tags_only_in_comments(self):
        self.assertEqual(rules(gate.line_findings("a.cpp", 1, "int a = 0; // TODO: later")),
                         ["todo"])
        self.assertEqual(rules(gate.line_findings("a.cpp", 1, " * FIXME: broken")), ["todo"])
        self.assertEqual(gate.line_findings("a.cpp", 1, 'const char* tag = "TODO";'), [])
        self.assertEqual(gate.line_findings("a.cpp", 1, "int TODO_count = 0;"), [])

    def test_nosonar(self):
        self.assertEqual(rules(gate.line_findings("a.cpp", 1, "f(); // NOSONAR")), ["nosonar"])

    def test_new_file_header_and_name(self):
        good = (HEADER + "\nint a;\n").splitlines()
        self.assertEqual(gate.new_file_findings("src/core/word_count.cpp", good), [])
        self.assertEqual(rules(gate.new_file_findings("src/core/WordCount.cpp", good)),
                         ["file-name"])
        self.assertEqual(rules(gate.new_file_findings("src/core/word_count.cpp", ["int a;"])),
                         ["file-header"])

    def test_only_changed_lines_and_new_files(self):
        text = HEADER + "x" * 170 + "\n" + "y" * 170 + "\n"
        sources = FakeSources({"src/core/a.cpp": text})
        findings = gate.check_text(changed(lines={"src/core/a.cpp": {5}}), sources)
        self.assertEqual([(f.rule, f.line) for f in findings], [("line-length", 5)])

    def test_end_of_file_only_when_the_last_line_changes(self):
        sources = FakeSources({"src/core/a.cpp": HEADER + "int a;\nint b;"})
        self.assertEqual(gate.check_text(changed(lines={"src/core/a.cpp": {4}}), sources), [])
        self.assertEqual(rules(gate.check_text(changed(lines={"src/core/a.cpp": {5}}), sources)),
                         ["eof-newline"])


class ArchitectureTests(unittest.TestCase):
    def test_module_of(self):
        self.assertEqual(gate.module_of("src/core/a.cpp"), "core")
        self.assertEqual(gate.module_of("include/kalahari/gui/panels/a.h"), "gui")
        self.assertIsNone(gate.module_of("src/main.cpp"))
        self.assertIsNone(gate.module_of("tests/core/test_a.cpp"))

    def test_includes_of_a_lower_module(self):
        text = (f'#include "{GUI_HEADER}"\n#include <kalahari/core/logger.h>\n'
                '#include "kalahari/resources/icons.h"\n#include "kalahari/editor/kml.h"\n')
        self.assertEqual(gate.forbidden_includes("src/core/a.cpp", text),
                         [(1, GUI_HEADER), (4, "kalahari/editor/kml.h")])
        self.assertEqual(gate.forbidden_includes("include/kalahari/editor/a.h", text),
                         [(1, GUI_HEADER)])
        self.assertEqual(gate.forbidden_includes("src/gui/a.cpp", text), [])
        self.assertEqual(gate.forbidden_includes("tests/core/test_a.cpp", text), [])

    def test_known_includes_stay_until_fixed(self):
        path = "src/core/a.cpp"
        sources = FakeSources({path: f'#include "{GUI_HEADER}"\n'})
        change = changed(lines={path: {1}})
        self.assertEqual(rules(gate.check_boundaries(change, sources, {})), ["module-boundary"])
        known = {"module_includes": {path: [GUI_HEADER]}}
        self.assertEqual(gate.check_boundaries(change, sources, known), [])
        sources = FakeSources({path: "int a;\n"})
        self.assertEqual(rules(gate.check_boundaries(change, sources, known)), ["baseline"])

    def test_singletons_and_qsettings(self):
        path = "include/kalahari/core/cache.h"
        text = ("static Cache& getInstance();\n// static Cache& getInstance();\n"
                "QSettings settings;\n// not QSettings\n")
        sources = FakeSources({path: text})
        change = changed(lines={path: {1, 2, 3, 4}})
        found = gate.check_forbidden(change, sources, {})
        self.assertEqual([(f.rule, f.line) for f in found], [("singleton", 1), ("qsettings", 3)])
        found = gate.check_forbidden(change, sources, {"singletons": [path]})
        self.assertEqual(rules(found), ["qsettings"])

    def test_architecture_map(self):
        sources = FakeSources({
            gate.ARCHITECTURE_FILE: "`src/core/` ... `found_coordinator.h`",
            "src/core/a.cpp": "", "src/gui/b.cpp": "",
            "include/kalahari/gui/found_coordinator.h": "",
            "include/kalahari/gui/missing_coordinator.h": "",
        })
        messages = [f.message for f in gate.check_architecture_map(sources)]
        self.assertEqual(messages, ["module src/gui/ is not on the map",
                                    "coordinator missing_coordinator.h is not on the map"])


class RatchetTests(unittest.TestCase):
    def test_new_code_keeps_the_limits(self):
        found = gate.ratchet("a.cpp", "f", 3, {"function-ccn": 12}, {})
        self.assertEqual([(f.rule, f.message) for f in found],
                         [("function-ccn", "f: 12 (limit 10)")])

    def test_known_code_may_only_shrink(self):
        self.assertEqual(gate.ratchet("a.cpp", "f", 3, {"function-ccn": 12},
                                      {"function-ccn": 12}), [])
        grew = gate.ratchet("a.cpp", "f", 3, {"function-ccn": 13}, {"function-ccn": 12})
        self.assertEqual([f.message for f in grew], ["f: 13 (grew from 12)"])
        shrank = gate.ratchet("a.cpp", "f", 3, {}, {"function-ccn": 12})
        self.assertEqual(rules(shrank), ["baseline"])
        self.assertIn("went down from 12 to 10", shrank[0].message)

    def test_gone_functions(self):
        found = gate.gone_functions("a.cpp", {"g( )": {}}, {"f( int a )": {}, "g( )": {}})
        self.assertEqual([f.detail for f in found], ["f( int a )"])

    def test_tightened_only_lowers(self):
        old = {"files": {"a.cpp": {"file-nloc": 2500}},
               "functions": {"a.cpp": {"f": {"function-ccn": 14}, "g": {"function-ccn": 12}}},
               "module_includes": {"a.cpp": ["kalahari/gui/x.h", "kalahari/gui/y.h"]},
               "singletons": ["s.h", "t.h"], "main_window_nloc": 100,
               "files_before_designs": ["a.cpp", "b.cpp"]}
        state = {"files": {"a.cpp": {"file-nloc": 2400}, "n.cpp": {"file-nloc": 2100}},
                 "functions": {"a.cpp": {"f": {"function-ccn": 16}, "h": {"function-ccn": 11}}},
                 "module_includes": {"a.cpp": ["kalahari/gui/x.h", "kalahari/gui/z.h"]},
                 "singletons": ["s.h", "u.h"], "main_window_nloc": 120,
                 "files_before_designs": ["a.cpp", "c.cpp"]}
        self.assertEqual(gate.tightened(old, state), {
            "files": {"a.cpp": {"file-nloc": 2400}},
            "functions": {"a.cpp": {"f": {"function-ccn": 14}}},
            "module_includes": {"a.cpp": ["kalahari/gui/x.h"]},
            "singletons": ["s.h"], "main_window_nloc": 100, "files_before_designs": ["a.cpp"]})


@needs_lizard
class MetricTests(unittest.TestCase):
    def test_measure(self):
        analyzer = gate.lizard_analyzer()
        text = branches("simple", 2) + branches("busy", 11) + \
            "void many(int a, int b, int c, int d, int e, int f, int g, int h)\n{\n}\n"
        file_metrics, functions = gate.measure(analyzer, "a.cpp", text)
        self.assertEqual(file_metrics["file-ccn"], 3 + 12 + 1)
        over = {name.split("(")[0].strip(): gate.over_limits(metrics)
                for name, metrics in functions.items()}
        self.assertEqual(over, {"simple": {}, "busy": {"function-ccn": 12},
                                "many": {"function-parameters": 8}})

    def test_functions_with_one_name(self):
        analyzer = gate.lizard_analyzer()
        text = "#ifdef A\n" + branches("twin", 1) + "#else\n" + branches("twin", 2) + "#endif\n"
        _, functions = gate.measure(analyzer, "a.cpp", text)
        self.assertEqual(sorted(functions), ["twin( int value)", "twin( int value) #2"])

    def test_check_metrics_with_the_baseline(self):
        path = "src/core/a.cpp"
        sources = FakeSources({path: HEADER + branches("busy", 11)})
        change = changed(lines={path: {5}})
        self.assertEqual(rules(gate.check_metrics(change, sources, {})), ["function-ccn"])
        known = {"functions": {path: {BUSY: {"function-ccn": 12}}}}
        self.assertEqual(gate.check_metrics(change, sources, known), [])
        stale = {"files": {"src/core/old.cpp": {"file-nloc": 2100}}}
        found = gate.check_metrics(changed(deleted=["src/core/old.cpp"]), sources, stale)
        self.assertEqual(rules(found), ["baseline"])

    def test_main_window_may_not_grow(self):
        path = "src/gui/main_window_menus.cpp"
        sources = FakeSources({path: "int a;\nint b;\n"})
        change = changed(lines={path: {2}})
        self.assertEqual(gate.check_main_window(change, sources, {"main_window_nloc": 2}), [])
        self.assertEqual(rules(gate.check_main_window(change, sources, {"main_window_nloc": 1})),
                         ["main-window"])
        self.assertEqual(rules(gate.check_main_window(change, sources, {"main_window_nloc": 3})),
                         ["baseline"])
        self.assertEqual(gate.check_main_window(changed(lines={"src/gui/a.cpp": {1}}), sources,
                                                {"main_window_nloc": 1}), [])


class DesignTests(unittest.TestCase):
    TEMPLATE = (ROOT / gate.DESIGN_DIR / "TEMPLATE.md").read_text(encoding="utf-8")

    def design(self, status: str, review: bool = True) -> str:
        text = self.TEMPLATE.replace("**Status:** Draft", f"**Status:** {status}")
        if not review:
            text = "\n".join(row for row in text.splitlines() if not row.startswith("**Review:**"))
        return text + "\n- `src/core/word_count.cpp`\n"

    def test_the_template_has_every_section(self):
        self.assertEqual(gate.check_design_document("docs/design/x.md", self.TEMPLATE), [])

    def test_document_rules(self):
        self.assertEqual(rules(gate.check_design_document("x.md", self.design("Done"))), ["design"])
        self.assertEqual(rules(gate.check_design_document("x.md", self.design("Approved", False))),
                         ["design"])
        missing = self.TEMPLATE.replace("## 9. Tests", "## 9. Checks")
        self.assertIn('"Tests"', gate.check_design_document("x.md", missing)[0].message)

    def test_new_files_need_an_approved_design(self):
        new = "src/core/word_count.cpp"
        change = changed(added=[new], lines={new: {1}})
        for status, expected in (("Approved", []), ("Draft", ["design"])):
            sources = FakeSources({"docs/design/word_count.md": self.design(status), new: ""})
            self.assertEqual(rules(gate.check_designs(change, sources, {})), expected, status)
        sources = FakeSources({new: ""})
        self.assertEqual(gate.check_designs(change, sources, {"files_before_designs": [new]}), [])


class ExceptionTests(unittest.TestCase):
    def test_exceptions_file(self):
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / gate.EXCEPTIONS_FILE
            file.parent.mkdir(parents=True)
            file.write_text("# rule path detail  # reason\n\n"
                            "function-ccn src/core/*.cpp parse(  # parser table, 2026-12-22\n"
                            "tab src/gui/a.cpp\n", encoding="utf-8")
            with mock.patch.object(gate, "REPO_ROOT", Path(folder)):
                exceptions = gate.load_exceptions()
        self.assertEqual([(e.rule, e.path, e.detail) for e in exceptions],
                         [("function-ccn", "src/core/*.cpp", "parse("), ("tab", "src/gui/a.cpp", "")])
        self.assertTrue(gate.excepted(gate.Finding("function-ccn", "src/core/b.cpp", "", 1,
                                                   "parse( int a )"), exceptions))
        self.assertFalse(gate.excepted(gate.Finding("function-ccn", "src/core/b.cpp", "", 1,
                                                    "read( )"), exceptions))
        self.assertFalse(gate.excepted(gate.Finding("tab", "src/gui/b.cpp", ""), exceptions))


class DuplicationTests(unittest.TestCase):
    PATH = "src/core/a.cpp"

    def run_check(self, report, required=False, lines=30):
        sources = FakeSources({self.PATH: "int a;\n" * lines})
        change = changed(lines={self.PATH: set(range(1, lines + 1))})
        with mock.patch.object(gate, "run_jscpd", return_value=report) as jscpd, \
                contextlib.redirect_stdout(io.StringIO()):
            return gate.check_duplication(change, sources, required), jscpd.called

    def clones(self, first: int, last: int) -> dict:
        side = {"name": self.PATH, "start": first, "end": last}
        return {"duplicates": [{"firstFile": side, "secondFile": dict(side, name="src/core/b.cpp")}]}

    def test_duplicated_lines(self):
        self.assertEqual(gate.duplicated_lines(self.clones(3, 5)),
                         {self.PATH: {3, 4, 5}, "src/core/b.cpp": {3, 4, 5}})

    def test_limit(self):
        self.assertEqual(self.run_check({"duplicates": []})[0], [])
        found, _ = self.run_check(self.clones(1, 2))
        self.assertEqual([(f.rule, f.line) for f in found], [("duplication", 1)])

    def test_small_changes_and_a_missing_tool(self):
        self.assertEqual(self.run_check(None, required=True, lines=10), ([], False))
        self.assertEqual(self.run_check(None, required=False)[0], [])
        self.assertEqual(rules(self.run_check(None, required=True)[0]), ["duplication"])


class ProfileTests(unittest.TestCase):
    def test_checks_of_the_profile(self):
        checks = gate.profile_checks().split(",")
        self.assertEqual(checks[0], "*")
        rows = (ROOT / gate.PROFILE_FILE).read_text(encoding="utf-8").splitlines()
        inactive = {row.strip() for row in rows if row.strip() and not row.startswith("#")}
        self.assertTrue(inactive)
        self.assertTrue({f"-{check}" for check in inactive} <= set(checks[1:]))
        self.assertTrue(all(check.startswith("-") for check in checks[1:]))


class ClangTidyIgnoreTests(unittest.TestCase):
    def test_ignored_findings(self):
        root = Path(tempfile.gettempdir()) / "kalahari"
        output = (f"{root}/tests/core/test_a.cpp:10:5: warning: 42 is a magic number "
                  "[readability-magic-numbers]\n   10 | x = 42;\n"
                  f"{root}/tests/core/test_a.cpp:11:5: warning: 7 is a magic number "
                  "[cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers]\n"
                  f"{root}/src/core/a.cpp:3:1: warning: 42 is a magic number "
                  "[readability-magic-numbers,-warnings-as-errors]\n")
        ignores = [("tests/*", "readability-magic-numbers")]
        kept, dropped = clang_tidy_changed.counted(output, root, ignores)
        lines = [re.search(r":(\d+):\d+: ", block).group(1) for block in kept]   # C:\ on Windows
        self.assertEqual(lines, ["11", "3"])
        self.assertEqual(len(dropped), 1)
        self.assertEqual(len(clang_tidy_changed.counted(output, root)[0]), 3)

    def test_shards_share_the_units(self):
        units = [f"src/unit_{index:02}.cpp" for index in range(10)]
        shards = [clang_tidy_changed.shard_of(list(reversed(units)), (index, 4))
                  for index in range(1, 5)]
        self.assertEqual([len(shard) for shard in shards], [3, 3, 2, 2])
        self.assertEqual(sorted(unit for shard in shards for unit in shard), units)
        self.assertEqual(clang_tidy_changed.shard_of(units, (1, 1)), units)

    def test_the_preprocessor_reads_a_unit_without_compiling_it(self):
        # as CMake writes it in compile_commands.json
        command = {"command": '/usr/bin/c++ -DBUILD=\\"Debug\\" -I"/a b" -o a.cpp.o -c src/a.cpp'}
        self.assertEqual(clang_tidy_changed.preprocessor_arguments(command),
                         ["/usr/bin/c++", '-DBUILD="Debug"', "-I/a b", "src/a.cpp", "-M"])
        arguments = {"arguments": ["cc", "-c", "a.cpp", "-o", "a.o"], "command": "unused"}
        self.assertEqual(clang_tidy_changed.preprocessor_arguments(arguments),
                         ["cc", "a.cpp", "-M"])
        rule = "a.o: /src/a.cpp /include/a\\ b.h \\\n /include/c.h\n"
        self.assertEqual(clang_tidy_changed.rule_prerequisites(rule),
                         ["/src/a.cpp", "/include/a b.h", "/include/c.h"])

    def test_each_changed_header_is_checked_in_one_unit(self):
        key = clang_tidy_changed.key
        units = {key(Path(name)): Path(name) for name in ("/r/a.cpp", "/r/b.cpp", "/r/c.cpp")}
        a, b, c = sorted(units)
        h1, h2, h3 = (key(Path(name)) for name in ("/r/h1.h", "/r/h2.h", "/r/h3.h"))
        headers_of = {a: {h1}, b: {h2, h3}, c: {h1, h2}}
        changed = {c: "c.cpp", h1: "h1.h", h2: "h2.h", h3: "h3.h"}
        chosen, owner = clang_tidy_changed.choose_units(units, headers_of, changed)
        # the changed source checks its headers; the unit with the most of the rest the others
        self.assertEqual(chosen, [c, b])
        self.assertEqual(owner, {h1: c, h2: c, h3: b})

    def test_every_list_of_changed_lines_compares_as_the_gate(self):
        for path in (".github/workflows/ci-linux.yml", "scripts/sonar_new_issues.py"):
            text = (gate.REPO_ROOT / path).read_text(encoding="utf-8")
            diffs = [line for line in text.splitlines() if "diff" in line and "-U0" in line]
            self.assertTrue(diffs, path)
            for line in diffs:
                self.assertIn(gate.DIFF_ALGORITHM, line, path)

    def test_shard_argument(self):
        self.assertEqual(clang_tidy_changed.shard_argument("2/4"), (2, 4))
        for wrong in ("0/4", "5/4", "1", "a/b", "1/0"):
            with self.assertRaises(clang_tidy_changed.argparse.ArgumentTypeError, msg=wrong):
                clang_tidy_changed.shard_argument(wrong)


class ClangTidyExceptionTests(unittest.TestCase):
    """prefer-member-initializer does not count a new object given in the constructor's body,
    in the gate and in the SonarQube analysis alike; any other value counts."""

    SOURCE = ("Panel::Panel(QWidget* parent) : QWidget(parent)\n"
              "{\n"
              "    m_label = new QLabel(this);\n"
              "    m_count = 0;\n"
              "    this->m_timer =\n"
              "        new QTimer(this);\n"
              "    m_editor = createEditor();\n"
              "    m_news = newsOf(m_label);\n"
              "}\n")
    CHECK = "cppcoreguidelines-prefer-member-initializer,-warnings-as-errors"
    MESSAGE = "'{}' should be initialized in a member initializer of the constructor"

    def output(self, path: Path) -> str:
        """clang-tidy's findings in SOURCE: the check on every field, another check on one."""
        fields = {3: "m_label", 4: "m_count", 5: "m_timer", 7: "m_editor", 8: "m_news"}
        findings = [(line, self.MESSAGE.format(field), self.CHECK)
                    for line, field in fields.items()]
        findings.append((3, "initializing non-owner with a newly created 'gsl::owner<>'",
                         "cppcoreguidelines-owning-memory"))
        return "".join(f"{path}:{line}:5: error: {message} [{check}]\n   {line} | ...\n"
                       for line, message, check in findings)

    def test_only_a_new_object_is_not_counted(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            path = root / "src" / "gui" / "panel.cpp"
            path.parent.mkdir(parents=True)
            path.write_text(self.SOURCE, encoding="utf-8")
            kept, dropped = clang_tidy_changed.counted(self.output(path), root)
        lines = [re.search(r":(\d+):\d+: ", block).group(1) for block in kept]   # C:\ on Windows
        self.assertEqual(lines, ["4", "7", "8", "3"])
        self.assertEqual([reason for reason, _ in dropped],
                         [clang_tidy_exceptions.NEW_OBJECT_REASON] * 2)

    def test_the_analysis_leaves_out_the_same_findings(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "panel.cpp"
            path.write_text(self.SOURCE, encoding="utf-8")
            findings = sonar_analysis.Findings()
            findings.add(path, 0, self.output(path), "")
        self.assertEqual(sorted(key[1] for key in findings.unique), [3, 4, 7, 8])
        self.assertEqual(sorted(key[1] for key in findings.not_counted), [3, 5])
        self.assertEqual(findings.checks["cppcoreguidelines-owning-memory"], 1)

    def test_other_checks_and_missing_files_count(self):
        exception_of = clang_tidy_exceptions.exception_of
        message = self.MESSAGE.format("m_label")
        with tempfile.TemporaryDirectory() as folder:
            path = str(Path(folder) / "panel.cpp")
            Path(path).write_text(self.SOURCE, encoding="utf-8")
            self.assertIsNotNone(exception_of(path, 3, 5, message, self.CHECK))
            self.assertIsNone(exception_of(path, 3, 5, message, "readability-x"))
            self.assertIsNone(exception_of(path, 3, 5, "another message", self.CHECK))
            self.assertIsNone(exception_of(path, 4, 5, message, self.CHECK))
            self.assertIsNone(exception_of(str(Path(folder) / "gone.cpp"), 3, 5, message,
                                           self.CHECK))

@needs_lizard
@needs_git
class RepositoryTests(unittest.TestCase):
    """The whole gate on a small repository with a branch."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "gate@example.com")
        self.git("config", "user.name", "Gate")
        self.write(gate.ARCHITECTURE_FILE, "`src/core/`\n")
        self.write(gate.BASELINE_FILE, json.dumps({"functions": {
            "src/core/old.cpp": {BUSY: {"function-ccn": 12}}}}))
        self.write("src/core/old.cpp", HEADER + branches("busy", 11))
        self.git("add", ".")
        self.git("commit", "-q", "-m", "base")
        self.git("checkout", "-q", "-b", "work")
        patcher = mock.patch.object(gate, "REPO_ROOT", self.root)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.addCleanup(self.folder.cleanup)

    def git(self, *args: str) -> None:
        subprocess.run(["git", *args], cwd=self.root, check=True, capture_output=True)

    def write(self, path: str, text: str) -> None:
        file = self.root / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, encoding="utf-8")

    def gate(self, *args: str):
        output = io.StringIO()
        with outside_github(), contextlib.redirect_stdout(output):
            status = gate.main(["--base", "main", "--no-duplication", *args])
        return status, output.getvalue()

    def test_a_clean_branch_passes(self):
        self.write("src/core/old.cpp", HEADER + branches("busy", 11) + "int other()\n{\n"
                   "    return 1;\n}\n")
        self.assertEqual(self.gate(), (0, "Quality gate: passed\n"))

    def test_findings_fail_the_branch(self):
        self.write("src/core/new_part.cpp", f'{HEADER}#include "{GUI_HEADER}"\n'
                   f"int a = {'1' * 160};\n")
        status, output = self.gate()
        self.assertEqual(status, 1)
        for rule in ("module-boundary", "line-length", "design"):
            self.assertIn(f"[FAIL] {rule}: src/core/new_part.cpp", output)
        # Not staged yet: not in what a commit would record
        self.assertEqual(self.gate("--staged")[0], 0)

    def test_staged_sees_the_index(self):
        self.write("src/core/old.cpp", HEADER + branches("busy", 12))
        self.git("add", "src/core/old.cpp")
        self.write("src/core/old.cpp", HEADER + branches("busy", 11))
        self.assertEqual(self.gate()[0], 0)
        status, output = self.gate("--staged")
        self.assertEqual(status, 1)
        self.assertIn("grew from 12", output)

    def test_update_baseline_lowers_the_ratchet(self):
        # The branch only removes lines of the file: the gate still measures it
        self.write("src/core/old.cpp", HEADER + branches("busy", 10))
        status, output = self.gate()
        self.assertEqual(status, 1)
        self.assertIn("[FAIL] baseline:", output)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gate.main(["--update-baseline"]), 0)
        baseline = json.loads((self.root / gate.BASELINE_FILE).read_text(encoding="utf-8"))
        self.assertEqual(baseline["functions"], {
            "src/core/old.cpp": {BUSY: {"function-ccn": 11}}})
        self.assertEqual(baseline["files_before_designs"], [])
        self.assertEqual(self.gate()[0], 0)


if __name__ == "__main__":
    unittest.main()
