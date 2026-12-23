#!/usr/bin/env python3
"""
Tests of the kalahari_api module (the pybind11 bindings of the program for Python scripts):
the module loads and its logger writes at every level. Plain unittest, run by CTest
(python.test_python_bindings), which puts the folder of the module on PYTHONPATH:

    PYTHONPATH=build-linux/bin python3 tests/test_python_bindings.py
"""

import unittest

import kalahari_api


class LoggerBindingTest(unittest.TestCase):
    """The logger of the program, through the module."""

    def test_module_has_the_logger(self):
        self.assertTrue(hasattr(kalahari_api, "Logger"))

    def test_every_level_writes(self):
        messages = {
            "info": "Hello from Python (info level)",
            "debug": "This is a debug message from Python",
            "warn": "This is a warning from Python",
            "error": "This is an error message from Python (test only)",
        }
        for level, message in messages.items():
            with self.subTest(level=level):
                getattr(kalahari_api.Logger, level)(message)   # raises nothing


if __name__ == "__main__":
    unittest.main()
