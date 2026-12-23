#!/usr/bin/env python3
"""
Tests of the event bus of the kalahari_api module (the pybind11 bindings of core::EventBus)
used from Python: events, subscriptions, publishing (also asynchronous), the questions about
subscribers, and the logger beside the bus. Plain unittest, run by CTest
(python.test_event_bus), which puts the folder of the module on PYTHONPATH:

    PYTHONPATH=build-linux/bin python3 tests/test_event_bus.py
"""

import unittest

import kalahari_api


class EventBusTest(unittest.TestCase):
    """The bus is one object for the whole program: every test starts and ends with no
    subscriber left."""

    def setUp(self):
        self.bus = kalahari_api.EventBus.get_instance()
        self.bus.clear_all()

    def tearDown(self):
        self.bus.clear_all()

    def test_event_keeps_its_type(self):
        self.assertEqual(kalahari_api.Event("test:event1").type, "test:event1")

    def test_bus_is_one_object(self):
        self.assertIs(kalahari_api.EventBus.get_instance(), self.bus)

    def test_publish_calls_python_callback(self):
        received = []
        self.bus.subscribe("test:python", lambda event: received.append(event.type))

        self.bus.publish(kalahari_api.Event("test:python"))

        self.assertEqual(received, ["test:python"])

    def test_every_subscriber_gets_the_event(self):
        first = []
        second = []
        self.bus.subscribe("multi:event", lambda event: first.append(event.type))
        self.bus.subscribe("multi:event", lambda event: second.append(event.type))

        self.bus.publish(kalahari_api.Event("multi:event"))

        self.assertEqual(first, ["multi:event"])
        self.assertEqual(second, ["multi:event"])

    def test_unsubscribe_removes_only_the_given_callback(self):
        first = []
        second = []
        subscription = self.bus.subscribe("multi:unsub", lambda event: first.append(event.type))
        self.bus.subscribe("multi:unsub", lambda event: second.append(event.type))

        self.assertTrue(self.bus.unsubscribe(subscription))
        self.assertFalse(self.bus.unsubscribe(subscription))
        self.bus.publish(kalahari_api.Event("multi:unsub"))

        self.assertEqual(first, [])
        self.assertEqual(second, ["multi:unsub"])

    def test_publish_async_takes_the_event(self):
        self.bus.subscribe("async:test", lambda event: None)

        self.bus.publish_async(kalahari_api.Event("async:test"))   # raises nothing

    def test_questions_about_subscribers(self):
        self.assertEqual(self.bus.get_subscriber_count("nonexistent:event"), 0)
        self.assertFalse(self.bus.has_subscribers("nonexistent:event"))

        self.bus.subscribe("query:test", lambda event: None)

        self.assertEqual(self.bus.get_subscriber_count("query:test"), 1)
        self.assertTrue(self.bus.has_subscribers("query:test"))

    def test_logger_works_beside_the_bus(self):
        logger = kalahari_api.Logger
        for log in (logger.info, logger.debug, logger.warn, logger.error):
            with self.subTest(level=log.__name__):
                log(f"Test {log.__name__} message")   # raises nothing


if __name__ == "__main__":
    unittest.main()
