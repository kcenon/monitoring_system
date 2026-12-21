// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.


#pragma once

/**
 * @file event_bus.h
 * @brief Lightweight event bus implementation for monitoring system
 *
 * This file implements a thread-safe, high-performance event bus
 * that enables decoupled communication between monitoring components
 * using the publish-subscribe pattern.
 */

#include <algorithm>
#include <any>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <typeindex>
#include <unordered_map>
#include <vector>
#include "../interfaces/event_bus_interface.h"
#include "result_types.h"
#include "error_codes.h"

namespace kcenon { namespace monitoring {

/**
 * @class event_envelope
 * @brief Container for events with metadata
 */
struct event_envelope {
    std::type_index type;
    std::any payload;
    event_priority priority;
    std::chrono::steady_clock::time_point timestamp;
    uint64_t id;

    event_envelope(std::type_index t, std::any p, event_priority pr)
        : type(t), payload(std::move(p)), priority(pr),
          timestamp(std::chrono::steady_clock::now()),
          id(generate_id()) {}

    bool operator<(const event_envelope& other) const {
        // Higher priority events come first
        if (priority != other.priority) {
            return static_cast<int>(priority) < static_cast<int>(other.priority);
        }
        // For same priority, older events come first
        return timestamp > other.timestamp;
    }

private:
    static uint64_t generate_id() {
        static std::atomic<uint64_t> counter{0};
        return counter.fetch_add(1, std::memory_order_relaxed);
    }
};

/**
 * @class event_handler_wrapper
 * @brief Wrapper for event handlers with metadata
 */
struct event_handler_wrapper {
    struct execution_state {
        std::mutex mutex;
        std::condition_variable cv;
        size_t active_calls{0};
        bool unsubscribed{false};
    };

    std::function<void(const std::any&)> handler;
    event_priority priority;
    uint64_t id;
    std::shared_ptr<execution_state> state;

    event_handler_wrapper(std::function<void(const std::any&)> h,
                         event_priority p, uint64_t i)
        : handler(std::move(h)), priority(p), id(i),
          state(std::make_shared<execution_state>()) {}
};

/**
 * @struct event_bus_config
 * @brief Configuration for event bus
 */
struct event_bus_config {
    size_t max_queue_size = 10000;
    size_t worker_thread_count = 2;
    std::chrono::milliseconds processing_interval{10};
    bool auto_start = false;
    bool enable_back_pressure = true;
    size_t back_pressure_threshold = 8000;
};

/**
 * @class event_bus
 * @brief Thread-safe event bus implementation
 *
 * Provides high-performance event distribution with:
 * - Priority-based event processing
 * - Back-pressure management
 * - Async and sync processing modes
 * - Type-safe publish/subscribe
 *
 * @thread_safety All public methods are thread-safe. The event bus uses
 *                multiple mutexes for fine-grained locking:
 *                - bus_mutex_ for start/stop operations
 *                - queue_mutex_ for event queue access
 *                - handlers_mutex_ for subscriber management
 *
 * @example
 * @code
 * // Create and configure event bus
 * event_bus_config config;
 * config.max_queue_size = 10000;
 * config.worker_thread_count = 4;
 *
 * auto bus = std::make_shared<event_bus>(config);
 * bus->start();
 *
 * // Subscribe to events
 * struct alert_event { std::string message; };
 * auto token = bus->subscribe_event<alert_event>(
 *     [](const alert_event& e) {
 *         std::cout << "Alert: " << e.message << std::endl;
 *     },
 *     event_priority::high
 * );
 *
 * // Publish events
 * bus->publish_event(alert_event{"System overload"});
 *
 * // Check statistics
 * auto stats = bus->get_stats();
 * std::cout << "Events processed: " << stats.total_processed << std::endl;
 *
 * // Cleanup
 * bus->unsubscribe_event(token.value());
 * bus->stop();
 * @endcode
 *
 * @see event_bus_config for configuration options
 * @see interface_event_bus for the base interface
 */
class event_bus : public interface_event_bus {
public:
    using config = event_bus_config;

    explicit event_bus(const config& cfg = config())
        : config_(cfg), is_running_(false), stop_requested_(false),
          total_events_published_(0), total_events_processed_(0),
          total_events_dropped_(0) {

        if (config_.auto_start) {
            start();
        }
    }

    ~event_bus() {
        stop();
    }

    static std::shared_ptr<interface_event_bus> instance() {
        static std::shared_ptr<event_bus> singleton = [] {
            auto bus = std::make_shared<event_bus>();
            (void)bus->start();
            return bus;
        }();
        return singleton;
    }

    // Start the event bus
    common::VoidResult start() override {
        std::lock_guard<std::mutex> lock(bus_mutex_);

        if (is_running_) {
            return common::VoidResult::err(error_info(monitoring_error_code::already_started, "Event bus is already running").to_common_error());
        }

        stop_requested_ = false;
        is_running_ = true;

        // Start worker threads
        for (size_t i = 0; i < config_.worker_thread_count; ++i) {
            workers_.emplace_back(&event_bus::process_events_worker, this);
        }

        return common::ok();
    }

    // Stop the event bus
    common::VoidResult stop() override {
        {
            std::lock_guard<std::mutex> lock(bus_mutex_);
            if (!is_running_) {
                return common::ok();
            }

            stop_requested_ = true;
            is_running_ = false;
        }

        // Wake up all worker threads (synchronize with queue_mutex_ to avoid missed wakeup)
        {
            std::lock_guard<std::mutex> qlock(queue_mutex_);
        }
        queue_cv_.notify_all();

        // Wait for all workers to finish
        for (auto& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        workers_.clear();

        // Process any remaining events
        process_all_pending();

        return common::ok();
    }

    // Check if event bus is active
    bool is_active() const override {
        std::lock_guard<std::mutex> lock(bus_mutex_);
        return is_running_;
    }

    // Get pending event count
    size_t get_pending_event_count() const override {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        return event_queue_.size();
    }

    // Process all pending events synchronously
    common::VoidResult process_pending_events() override {
        process_all_pending();
        return common::ok();
    }

    // Unsubscribe from events
    common::VoidResult unsubscribe_event(const subscription_token& token) override {
        std::shared_ptr<event_handler_wrapper::execution_state> removed_state;
        {
            std::lock_guard<std::mutex> lock(handlers_mutex_);

            auto it = handlers_.find(token.get_event_type());
            if (it != handlers_.end() && it->second) {
                auto updated = std::make_shared<std::vector<event_handler_wrapper>>();
                updated->reserve(it->second->size());
                for (const auto& wrapper : *it->second) {
                    if (wrapper.id != token.get_handler_id()) {
                        updated->push_back(wrapper);
                    } else {
                        removed_state = wrapper.state;
                    }
                }

                if (updated->empty()) {
                    handlers_.erase(it);
                } else {
                    it->second = std::move(updated);
                }
            }
        }

        // Wait outside handlers_mutex_ for any in-flight invocations to finish
        // so callers can safely destroy resources captured by callbacks.
        drain_handler_state(removed_state);

        return common::ok();
    }

    // Get statistics
    struct stats {
        uint64_t total_published;
        uint64_t total_processed;
        uint64_t total_dropped;
        size_t current_queue_size;
        size_t subscriber_count;
        bool is_back_pressure_active;
    };

    stats get_stats() const {
        // Use scoped_lock to acquire both mutexes atomically with consistent ordering
        // This prevents deadlock by acquiring locks in a deterministic order
        // Lock ordering: queue_mutex before handlers_mutex (alphabetical for consistency)
        std::scoped_lock lock(queue_mutex_, handlers_mutex_);

        size_t queue_size = event_queue_.size();
        bool back_pressure_active = queue_size >= config_.back_pressure_threshold;

        size_t total_subscribers = 0;
        for (const auto& [type, handler_list] : handlers_) {
            if (handler_list) {
                total_subscribers += handler_list->size();
            }
        }

        return {
            total_events_published_.load(),
            total_events_processed_.load(),
            total_events_dropped_.load(),
            queue_size,
            total_subscribers,
            back_pressure_active
        };
    }

protected:
    // Publish event implementation
    common::VoidResult publish_event_impl(std::type_index event_type,
                                  std::any event) override {
        bool should_sleep = false;

        {
            std::lock_guard<std::mutex> lock(queue_mutex_);

            if (config_.enable_back_pressure) {
                const auto current_size = event_queue_.size();
                if (current_size >= config_.max_queue_size) {
                    total_events_dropped_.fetch_add(1);
                    return common::VoidResult::err(error_info(monitoring_error_code::resource_exhausted, "Event queue is full").to_common_error());
                }
                should_sleep = current_size >= config_.back_pressure_threshold;
            }

            event_queue_.emplace_back(event_type, std::move(event), event_priority::normal);
            total_events_published_.fetch_add(1);
        }

        if (should_sleep) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        queue_cv_.notify_one();
        return common::ok();
    }

    // Subscribe event implementation
    common::Result<subscription_token> subscribe_event_impl(
        std::type_index event_type,
        std::function<void(const std::any&)> handler,
        uint64_t handler_id,
        event_priority priority) override {

        std::lock_guard<std::mutex> lock(handlers_mutex_);

        auto updated = std::make_shared<std::vector<event_handler_wrapper>>();
        auto it = handlers_.find(event_type);
        if (it != handlers_.end() && it->second) {
            updated->reserve(it->second->size() + 1);
            *updated = *it->second;
        }
        updated->emplace_back(std::move(handler), priority, handler_id);

        // Sort handlers by priority
        std::sort(updated->begin(), updated->end(),
                 [](const event_handler_wrapper& a, const event_handler_wrapper& b) {
                     return static_cast<int>(a.priority) > static_cast<int>(b.priority);
                 });

        handlers_[event_type] = std::move(updated);

        return subscription_token(event_type, handler_id);
    }

    // Clear subscriptions implementation
    common::VoidResult clear_subscriptions_impl(std::type_index event_type) override {
        std::shared_ptr<const std::vector<event_handler_wrapper>> removed;
        {
            std::lock_guard<std::mutex> lock(handlers_mutex_);
            auto it = handlers_.find(event_type);
            if (it != handlers_.end()) {
                removed = std::move(it->second);
                handlers_.erase(it);
            }
        }

        if (removed) {
            for (const auto& wrapper : *removed) {
                drain_handler_state(wrapper.state);
            }
        }
        return common::ok();
    }

    // Get subscriber count implementation
    size_t get_subscriber_count_impl(std::type_index event_type) const override {
        std::lock_guard<std::mutex> lock(handlers_mutex_);
        auto it = handlers_.find(event_type);
        return (it != handlers_.end() && it->second) ? it->second->size() : 0;
    }

private:
    // Process events worker thread
    void process_events_worker() {
        std::vector<event_envelope> batch;
        batch.reserve(10);

        while (!stop_requested_) {
            batch.clear();
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);

                // Wait for events or stop signal
                queue_cv_.wait_for(lock, config_.processing_interval,
                                  [this] { return !event_queue_.empty() || stop_requested_; });

                if (stop_requested_ && event_queue_.empty()) {
                    break;
                }

                // Extract a batch of events using move semantics
                const size_t batch_size = (std::min)(size_t(10), event_queue_.size());
                for (size_t i = 0; i < batch_size && !event_queue_.empty(); ++i) {
                    batch.push_back(std::move(event_queue_.front()));
                    event_queue_.pop_front();
                }
            }

            // Process the batch outside queue_mutex_
            for (auto& envelope : batch) {
                dispatch_event(envelope);
                total_events_processed_.fetch_add(1);
            }
        }
    }

    // Process all pending events
    void process_all_pending() {
        std::vector<event_envelope> pending;
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            pending.reserve(event_queue_.size());
            while (!event_queue_.empty()) {
                pending.push_back(std::move(event_queue_.front()));
                event_queue_.pop_front();
            }
        }

        for (auto& envelope : pending) {
            dispatch_event(envelope);
            total_events_processed_.fetch_add(1);
        }
    }

    static std::vector<const event_handler_wrapper::execution_state*>& active_thread_handlers() {
        thread_local std::vector<const event_handler_wrapper::execution_state*> stack;
        return stack;
    }

    static void drain_handler_state(
        const std::shared_ptr<event_handler_wrapper::execution_state>& state) {
        if (!state) {
            return;
        }
        const auto& stack = active_thread_handlers();
        const bool is_reentrant =
            std::find(stack.begin(), stack.end(), state.get()) != stack.end();

        std::unique_lock<std::mutex> state_lock(state->mutex);
        state->unsubscribed = true;
        if (!is_reentrant) {
            state->cv.wait(state_lock, [&state] { return state->active_calls == 0; });
        }
    }

    struct active_call_guard {
        std::shared_ptr<event_handler_wrapper::execution_state> state;

        explicit active_call_guard(
            std::shared_ptr<event_handler_wrapper::execution_state> st)
            : state(std::move(st)) {
            if (state) {
                active_thread_handlers().push_back(state.get());
            }
        }

        ~active_call_guard() {
            if (!state) {
                return;
            }
            auto& stack = active_thread_handlers();
            if (!stack.empty() && stack.back() == state.get()) {
                stack.pop_back();
            } else {
                auto pos = std::find(stack.begin(), stack.end(), state.get());
                if (pos != stack.end()) {
                    stack.erase(pos);
                }
            }
            std::lock_guard<std::mutex> state_lock(state->mutex);
            if (state->active_calls > 0) {
                --state->active_calls;
            }
            if (state->active_calls == 0) {
                state->cv.notify_all();
            }
        }
    };

    // Dispatch event to handlers
    void dispatch_event(const event_envelope& envelope) {
        std::shared_ptr<const std::vector<event_handler_wrapper>> handlers_snapshot;
        {
            std::lock_guard<std::mutex> lock(handlers_mutex_);
            auto it = handlers_.find(envelope.type);
            if (it != handlers_.end()) {
                handlers_snapshot = it->second;
            }
        }

        // Invoke handlers outside handlers_mutex_ to allow concurrent workers
        // and safe reentrant subscribe/unsubscribe from callbacks
        if (handlers_snapshot) {
            for (const auto& wrapper : *handlers_snapshot) {
                if (wrapper.state) {
                    std::lock_guard<std::mutex> state_lock(wrapper.state->mutex);
                    if (wrapper.state->unsubscribed) {
                        continue;
                    }
                    ++wrapper.state->active_calls;
                }
                active_call_guard call_guard(wrapper.state);
                try {
                    wrapper.handler(envelope.payload);
                } catch (const std::exception& e) {
                    (void)e;  // Suppress unused variable warning
                    // Log error but continue processing
                }
            }
        }
    }

    config config_;
    mutable std::mutex bus_mutex_;
    mutable std::mutex queue_mutex_;
    mutable std::mutex handlers_mutex_;

    std::deque<event_envelope> event_queue_;
    std::unordered_map<std::type_index, std::shared_ptr<const std::vector<event_handler_wrapper>>> handlers_;

    std::vector<std::thread> workers_;
    std::condition_variable queue_cv_;

    std::atomic<bool> is_running_;
    std::atomic<bool> stop_requested_;

    std::atomic<uint64_t> total_events_published_;
    std::atomic<uint64_t> total_events_processed_;
    std::atomic<uint64_t> total_events_dropped_;
};

} } // namespace kcenon::monitoring
