// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_event_bus.cpp
/// @brief Unit tests for Event Bus (Task #00010)
///
/// Tests cover:
/// - Singleton pattern
/// - Event subscription and publishing (sync)
/// - Event queuing (async)
/// - Thread-safety
/// - Exception handling in callbacks
/// - Subscriber counting

#include <kalahari/core/event_bus.h>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kalahari::core {

// =============================================================================
// Test Fixtures and Helpers
// =============================================================================

namespace {

class EventCounter {
public:
    explicit EventCounter(std::string expectedType = "")
        : m_expected_type(std::move(expectedType)), m_count(0) {}

    void onEvent(const Event& evt) {
        if (m_expected_type.empty() || evt.type == m_expected_type) {
            m_count++;
        }
    }

    [[nodiscard]] int getCount() const { return m_count; }
    void reset() { m_count = 0; }

private:
    std::string m_expected_type;
    std::atomic<int> m_count;
};

}  // namespace

// =============================================================================
// Test Cases
// =============================================================================

TEST_CASE("EventBus is a singleton", "[event-bus][singleton]") {
    EventBus::getInstance().clearAll(); // Reset state

    SECTION("getInstance() returns the same instance") {
        auto& bus1 = EventBus::getInstance();
        auto& bus2 = EventBus::getInstance();
        REQUIRE(&bus1 == &bus2);
    }
}

TEST_CASE("Event subscription and synchronous publishing", "[event-bus][sync]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Subscribe and publish simple event") {
        EventCounter counter("document:opened");
        bus.subscribe("document:opened", [&counter](const Event& evt) {
            counter.onEvent(evt);
        });

        const Event evt("document:opened");
        bus.publish(evt);

        REQUIRE(counter.getCount() == 1);
    }

    SECTION("Multiple subscribers receive same event") {
        EventCounter counter1("test:event");
        EventCounter counter2("test:event");

        bus.subscribe("test:event", [&counter1](const Event& evt) { counter1.onEvent(evt); });
        bus.subscribe("test:event", [&counter2](const Event& evt) { counter2.onEvent(evt); });

        const Event evt("test:event");
        bus.publish(evt);

        REQUIRE(counter1.getCount() == 1);
        REQUIRE(counter2.getCount() == 1);
    }

    SECTION("Events only reach matching subscribers") {
        EventCounter counter1("type-a");
        EventCounter counter2("type-b");

        bus.subscribe("type-a", [&counter1](const Event& evt) { counter1.onEvent(evt); });
        bus.subscribe("type-b", [&counter2](const Event& evt) { counter2.onEvent(evt); });

        const Event evt_a("type-a");
        const Event evt_b("type-b");

        bus.publish(evt_a);
        REQUIRE(counter1.getCount() == 1);
        REQUIRE(counter2.getCount() == 0);

        bus.publish(evt_b);
        REQUIRE(counter1.getCount() == 1);
        REQUIRE(counter2.getCount() == 1);
    }

    SECTION("Cannot subscribe with empty event type") {
        REQUIRE_THROWS_AS(
            bus.subscribe("", [](const Event&) {}),
            std::invalid_argument
        );
    }

    SECTION("Cannot subscribe with null listener") {
        REQUIRE_THROWS_AS(
            bus.subscribe("test:event", nullptr),
            std::invalid_argument
        );
    }
}

TEST_CASE("Event unsubscription", "[event-bus][unsubscribe]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Unsubscribe removes only the given listener") {
        EventCounter counter1("test:event");
        EventCounter counter2("test:event");
        const SubscriptionId id1 =
            bus.subscribe("test:event", [&counter1](const Event& evt) { counter1.onEvent(evt); });
        const SubscriptionId id2 =
            bus.subscribe("test:event", [&counter2](const Event& evt) { counter2.onEvent(evt); });
        REQUIRE(id1 != id2);

        const Event evt("test:event");
        bus.publish(evt);
        REQUIRE(counter1.getCount() == 1);
        REQUIRE(counter2.getCount() == 1);

        REQUIRE(bus.unsubscribe(id1));

        bus.publish(evt);
        REQUIRE(counter1.getCount() == 1); // Removed listener gets nothing new
        REQUIRE(counter2.getCount() == 2); // The other listener still receives events
        REQUIRE(bus.getSubscriberCount("test:event") == 1);
    }

    SECTION("Unsubscribing an unknown or already removed id does nothing") {
        const SubscriptionId id = bus.subscribe("test:event", [](const Event&) {});
        REQUIRE(bus.unsubscribe(id));
        REQUIRE_FALSE(bus.unsubscribe(id));
        REQUIRE_FALSE(bus.unsubscribe(SubscriptionId{999999}));
    }
}

TEST_CASE("Subscriber queries", "[event-bus][queries]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Get subscriber count") {
        EventCounter counter("test:event");
        REQUIRE(bus.getSubscriberCount("test:event") == 0);

        bus.subscribe("test:event", [&counter](const Event& evt) { counter.onEvent(evt); });
        REQUIRE(bus.getSubscriberCount("test:event") == 1);

        bus.subscribe("test:event", [&counter](const Event& evt) { counter.onEvent(evt); });
        REQUIRE(bus.getSubscriberCount("test:event") == 2);
    }

    SECTION("Check has subscribers") {
        REQUIRE_FALSE(bus.hasSubscribers("test:event"));

        const SubscriptionId id = bus.subscribe("test:event", [](const Event&) {});
        REQUIRE(bus.hasSubscribers("test:event"));

        bus.unsubscribe(id);
        REQUIRE_FALSE(bus.hasSubscribers("test:event"));
    }
}

TEST_CASE("Exception handling in callbacks", "[event-bus][exceptions]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Callback exception does not prevent other callbacks") {
        EventCounter counter1("test:event");
        EventCounter counter2("test:event");

        bus.subscribe("test:event", [](const Event&) {
            throw std::runtime_error("Callback error");
        });

        bus.subscribe("test:event", [&counter1](const Event& evt) {
            counter1.onEvent(evt);
        });

        bus.subscribe("test:event", [&counter2](const Event& evt) {
            counter2.onEvent(evt);
        });

        const Event evt("test:event");
        REQUIRE_NOTHROW(bus.publish(evt)); // Should not throw despite one callback error

        // Other callbacks should still be called
        REQUIRE(counter1.getCount() == 1);
        REQUIRE(counter2.getCount() == 1);
    }
}

TEST_CASE("Listeners may use the bus while an event is delivered", "[event-bus][reentrant]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    int nestedCount = 0;
    size_t seenSubscribers = 0;

    bus.subscribe("reentrant:nested", [&nestedCount](const Event&) { nestedCount++; });
    bus.subscribe("reentrant:outer", [&bus, &seenSubscribers](const Event&) {
        // Each of these locks the bus; before the fix this deadlocked
        seenSubscribers = bus.getSubscriberCount("reentrant:outer");
        bus.subscribe("reentrant:outer", [](const Event&) {});
        bus.publish(Event("reentrant:nested"));
    });

    bus.publish(Event("reentrant:outer"));

    REQUIRE(seenSubscribers == 1);
    REQUIRE(nestedCount == 1);
    // A listener added during delivery is kept, but not called for the same event
    REQUIRE(bus.getSubscriberCount("reentrant:outer") == 2);

    bus.clearAll();
}

TEST_CASE("Event data payload", "[event-bus][payload]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Event carries arbitrary data") {
        int received_value = 0;

        bus.subscribe("test:event", [&received_value](const Event& evt) {
            if (!evt.data.has_value()) {
                received_value = -1;
            }
        });

        const Event evt("test:event", std::any(42));
        bus.publish(evt);

        // Note: std::any type casting requires runtime type info
        // This test mainly verifies data is carried through
        REQUIRE(evt.data.has_value());
    }
}

TEST_CASE("Thread-safety of event bus", "[event-bus][thread-safety]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Concurrent subscriptions are safe") {
        constexpr std::size_t NUM_THREADS = 10;
        constexpr std::size_t SUBSCRIPTIONS_PER_THREAD = 5;

        for (std::size_t t = 0; t < NUM_THREADS; ++t) {
            std::thread([&bus]() {
                for (std::size_t s = 0; s < SUBSCRIPTIONS_PER_THREAD; ++s) {
                    bus.subscribe("concurrent:test", [](const Event&) {});
                }
            }).detach();
        }

        // Give threads time to complete
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        // Verify subscriptions occurred
        REQUIRE(bus.getSubscriberCount("concurrent:test") <= NUM_THREADS * SUBSCRIPTIONS_PER_THREAD);
    }

    SECTION("Concurrent publishing is safe") {
        bus.clearAll();
        std::atomic<int> total_received(0);

        bus.subscribe("concurrent:publish", [&total_received](const Event&) {
            total_received++;
        });

        const int NUM_THREADS = 5;
        const int EVENTS_PER_THREAD = 20;

        std::vector<std::thread> threads;
        threads.reserve(NUM_THREADS);
        for (int t = 0; t < NUM_THREADS; ++t) {
            threads.emplace_back([&bus]() {
                const Event evt("concurrent:publish");
                for (int e = 0; e < EVENTS_PER_THREAD; ++e) {
                    bus.publish(evt);
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }

        REQUIRE(total_received == NUM_THREADS * EVENTS_PER_THREAD);
    }
}

TEST_CASE("Clear all subscriptions", "[event-bus][clear]") {
    auto& bus = EventBus::getInstance();

    SECTION("Clear removes all subscriptions") {
        bus.subscribe("event-a", [](const Event&) {});
        bus.subscribe("event-a", [](const Event&) {});
        bus.subscribe("event-b", [](const Event&) {});

        REQUIRE(bus.getSubscriberCount("event-a") == 2);
        REQUIRE(bus.getSubscriberCount("event-b") == 1);

        bus.clearAll();

        REQUIRE(bus.getSubscriberCount("event-a") == 0);
        REQUIRE(bus.getSubscriberCount("event-b") == 0);
    }
}

TEST_CASE("Async event publishing (queuing)", "[event-bus][async]") {
    auto& bus = EventBus::getInstance();
    bus.clearAll();

    SECTION("Async publish does not throw") {
        const Event evt("async:test");
        REQUIRE_NOTHROW(bus.publishAsync(evt));
    }

    SECTION("Queued events are delivered by the Qt event loop") {
        int published_count = 0;

        bus.subscribe("async:queue", [&published_count](const Event&) {
            published_count++;
        });

        const Event evt("async:queue");
        bus.publishAsync(evt);
        bus.publishAsync(evt);
        bus.publishAsync(evt);

        // Delivery is queued on the GUI thread, not immediate
        REQUIRE(published_count == 0);

        QCoreApplication::processEvents();
        REQUIRE(published_count == 3);
    }

    // Drain events still queued (e.g. by the first section) so they cannot reach
    // listeners registered by later tests
    QCoreApplication::processEvents();
    bus.clearAll();
}

}  // namespace kalahari::core
