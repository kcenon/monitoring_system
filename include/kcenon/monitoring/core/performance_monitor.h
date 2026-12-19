// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file performance_monitor.h
 * @brief Performance monitoring and profiling implementation
 * @date 2025
 * 
 * Provides performance monitoring capabilities including CPU, memory,
 * and custom performance metrics collection with minimal overhead.
 */

#pragma once

#include <string>
#include <string_view>
#include <memory>
#include <chrono>
#include <vector>
#include <array>
#include <cstdint>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <functional>
#include <thread>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <shared_mutex>

#include "../core/result_types.h"
#include "../core/error_codes.h"
#include "../interfaces/monitoring_core.h"

// Use common_system interfaces (Phase 2.3.4)
#include <kcenon/common/interfaces/monitoring_interface.h>

namespace kcenon { namespace monitoring {

class central_collector;
class thread_local_buffer;

/**
 * @brief Type alias for metric tags/labels
 *
 * Tags are key-value pairs that add dimensions to metrics,
 * enabling filtering and aggregation by service, endpoint, host, etc.
 */
using tag_map = std::unordered_map<std::string, std::string>;

/**
 * @enum recorded_metric_type
 * @brief Types of recorded metrics
 */
enum class recorded_metric_type {
    counter,    ///< Monotonically increasing counter
    gauge,      ///< Instantaneous value that can go up and down
    histogram   ///< Distribution of values with buckets
};

/**
 * @struct tagged_metric
 * @brief Represents a metric value with associated tags
 */
struct tagged_metric {
    std::string name;
    double value;
    recorded_metric_type type;
    tag_map tags;
    std::chrono::system_clock::time_point timestamp;

    tagged_metric(const std::string& n, double v, recorded_metric_type t,
                  const tag_map& tgs = {})
        : name(n)
        , value(v)
        , type(t)
        , tags(tgs)
        , timestamp(std::chrono::system_clock::now()) {}

    /**
     * @brief Generate unique key for aggregation based on name and sorted tags
     */
    std::string key() const {
        if (tags.empty()) {
            return name;
        }
        constexpr std::size_t kInlineTagCap = 16;
        std::array<const tag_map::value_type*, kInlineTagCap> inline_ptrs{};
        std::vector<const tag_map::value_type*> overflow_ptrs;
        const tag_map::value_type** ptrs = nullptr;
        const std::size_t n = tags.size();
        if (n <= kInlineTagCap) {
            ptrs = inline_ptrs.data();
        } else {
            overflow_ptrs.resize(n);
            ptrs = overflow_ptrs.data();
        }
        std::size_t idx = 0;
        std::size_t total_len = name.size();
        for (const auto& entry : tags) {
            ptrs[idx++] = &entry;
            total_len += 2 + entry.first.size() + entry.second.size();
        }
        if (n > 1) {
            std::sort(ptrs, ptrs + n,
                      [](const tag_map::value_type* a, const tag_map::value_type* b) {
                          return a->first < b->first;
                      });
        }
        std::string k;
        k.reserve(total_len);
        k.append(name);
        for (std::size_t i = 0; i < n; ++i) {
            k.push_back(';');
            k.append(ptrs[i]->first);
            k.push_back('=');
            k.append(ptrs[i]->second);
        }
        return k;
    }
};

/**
 * @brief Performance metrics for a specific operation
 */
struct performance_metrics {
    std::string operation_name;
    std::chrono::nanoseconds min_duration{std::chrono::nanoseconds::max()};
    std::chrono::nanoseconds max_duration{std::chrono::nanoseconds::zero()};
    std::chrono::nanoseconds total_duration{std::chrono::nanoseconds::zero()};
    std::chrono::nanoseconds mean_duration{std::chrono::nanoseconds::zero()};
    std::chrono::nanoseconds median_duration{std::chrono::nanoseconds::zero()};
    std::chrono::nanoseconds p95_duration{std::chrono::nanoseconds::zero()};
    std::chrono::nanoseconds p99_duration{std::chrono::nanoseconds::zero()};
    std::uint64_t call_count{0};
    std::uint64_t error_count{0};
    double throughput{0.0};  // Operations per second
    
};

/**
 * @brief System resource metrics
 */
struct system_metrics {
    double cpu_usage_percent{0.0};
    double memory_usage_percent{0.0};
    std::size_t memory_usage_bytes{0};
    std::size_t available_memory_bytes{0};
    std::uint32_t thread_count{0};
    std::uint32_t handle_count{0};
    double disk_io_read_rate{0.0};   // MB/s
    double disk_io_write_rate{0.0};  // MB/s
    double network_io_recv_rate{0.0}; // MB/s
    double network_io_send_rate{0.0}; // MB/s
    
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief Performance profiler for code sections
 *
 * @thread_safety Thread-safe. All public methods can be called concurrently.
 *   - Uses std::shared_mutex for read/write synchronization on profiles
 *   - Uses per-profile std::mutex for sample data protection
 *   - Uses std::atomic for counters and flags
 */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324) // structure was padded due to alignment specifier
#endif

class performance_profiler {
private:
    struct profile_data {
        // Fixed-capacity ring buffer backed by contiguous vector for O(1) overwrite
        // and cache-friendly statistics copying
        std::vector<std::chrono::nanoseconds> samples;
        std::size_t sample_write_idx{0};
        std::atomic<std::uint64_t> call_count{0};
        std::atomic<std::uint64_t> error_count{0};
        // Store time as atomic integer for thread-safe access without locks
        std::atomic<std::chrono::steady_clock::rep> last_access_time{std::chrono::steady_clock::now().time_since_epoch().count()};
        mutable std::mutex mutex;
    };

    struct alignas(64) profile_shard {
        mutable std::shared_mutex mutex;
        std::unordered_map<std::string, std::shared_ptr<profile_data>> profiles;
    };

    static constexpr std::size_t kProfileShards = 32;
    // Heap-allocate aligned shards to keep alignas(64) from propagating onto outer classes on MSVC (/WX C4324).
    std::unique_ptr<profile_shard[]> shards_{std::make_unique<profile_shard[]>(kProfileShards)};
    std::atomic<std::size_t> total_profiles_{0};
    std::atomic<bool> enabled_{true};
    std::atomic<std::size_t> max_samples_per_operation_{10000};
    std::size_t max_profiles_{10000};  // LRU eviction threshold

    static std::size_t shard_index_for(const std::string& name) noexcept {
        // FNV-1a hash keeps sequential suffixes (e.g. thread_0..thread_3) in distinct shards
        std::uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : name) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return static_cast<std::size_t>(h) & (kProfileShards - 1);
    }

    void evict_lru_across_shards(std::size_t held_shard_idx);

    // Lock-free collection path (Sprint 3-4)
    std::atomic<bool> use_lock_free_path_{false};
    std::uint64_t profiler_id_{0};
    std::shared_ptr<std::atomic<bool>> alive_;
    mutable std::once_flag collector_init_once_;
    std::atomic<bool> has_lock_free_collector_{false};
    std::shared_ptr<central_collector> lock_free_collector_;

    std::shared_ptr<central_collector> ensure_lock_free_collector();
    thread_local_buffer& get_thread_local_buffer(
        const std::shared_ptr<central_collector>& collector) const;
    void flush_current_thread_buffer() const;
    void clear_current_thread_buffer() const;
    
public:
    performance_profiler();
    ~performance_profiler();

    performance_profiler(const performance_profiler&) = delete;
    performance_profiler& operator=(const performance_profiler&) = delete;
    performance_profiler(performance_profiler&&) = delete;
    performance_profiler& operator=(performance_profiler&&) = delete;

    /**
     * @brief Record a performance sample
     */
    common::Result<bool> record_sample(
        const std::string& operation_name,
        std::chrono::nanoseconds duration,
        bool success = true
    );

    /**
     * @brief Get performance metrics for an operation
     */
    common::Result<performance_metrics> get_metrics(
        const std::string& operation_name
    ) const;
    
    /**
     * @brief Get all performance metrics
     */
    std::vector<performance_metrics> get_all_metrics() const;
    
    /**
     * @brief Clear samples for an operation
     */
    common::Result<bool> clear_samples(const std::string& operation_name);
    
    /**
     * @brief Clear all samples
     */
    void clear_all_samples();
    
    /**
     * @brief Enable or disable profiling
     * @param enabled True to enable profiling, false to disable
     */
    void set_enabled(bool enabled) { enabled_.store(enabled, std::memory_order_release); }

    /**
     * @brief Check if profiling is enabled
     * @return True if profiling is currently enabled
     */
    bool is_enabled() const { return enabled_.load(std::memory_order_acquire); }

    /**
     * @brief Set maximum samples per operation
     * @param max_samples Maximum number of samples to retain per operation
     */
    void set_max_samples(std::size_t max_samples) {
        max_samples_per_operation_.store(max_samples, std::memory_order_relaxed);
    }

    /**
     * @brief Enable lock-free collection path (Sprint 3-4)
     *
     * When enabled, uses thread-local buffers for lock-free metric collection.
     * This provides significantly better performance under high concurrency.
     *
     * @param enable true to enable lock-free path, false for legacy path
     */
    void set_lock_free_mode(bool enable);

    /**
     * @brief Check if lock-free mode is enabled
     * @return True if lock-free collection path is active
     */
    bool is_lock_free_mode() const {
        return use_lock_free_path_.load(std::memory_order_acquire);
    }
};

/**
 * @brief Scoped performance timer
 */
class scoped_timer {
private:
    performance_profiler* profiler_;
    std::string operation_name_;
    std::chrono::high_resolution_clock::time_point start_time_;
    bool success_{true};
    bool completed_{false};
    
public:
    scoped_timer(performance_profiler* profiler, const std::string& operation_name)
        : profiler_(profiler)
        , operation_name_(operation_name)
        , start_time_(std::chrono::high_resolution_clock::now()) {}
    
    ~scoped_timer() {
        if (!completed_ && profiler_) {
            complete();
        }
    }
    
    /**
     * @brief Mark the operation as failed
     */
    void mark_failed() { success_ = false; }
    
    /**
     * @brief Manually complete the timing
     */
    void complete() {
        if (completed_) return;
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
            end_time - start_time_
        );
        
        if (profiler_) {
            profiler_->record_sample(operation_name_, duration, success_);
        }
        
        completed_ = true;
    }
    
    /**
     * @brief Get elapsed time without completing
     */
    std::chrono::nanoseconds elapsed() const {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            now - start_time_
        );
    }
};

/**
 * @brief System resource monitor
 */
class system_monitor {
private:
    struct monitor_impl;
    std::unique_ptr<monitor_impl> impl_;
    
public:
    system_monitor();
    ~system_monitor();
    
    // Disable copy
    system_monitor(const system_monitor&) = delete;
    system_monitor& operator=(const system_monitor&) = delete;
    
    // Enable move
    system_monitor(system_monitor&&) noexcept;
    system_monitor& operator=(system_monitor&&) noexcept;
    
    /**
     * @brief Get current system metrics
     */
    common::Result<system_metrics> get_current_metrics() const;

    /**
     * @brief Start monitoring system resources
     */
    common::Result<bool> start_monitoring(
        std::chrono::milliseconds interval = std::chrono::milliseconds(1000)
    );

    /**
     * @brief Stop monitoring
     */
    common::Result<bool> stop_monitoring();
    
    /**
     * @brief Check if monitoring is active
     * @return True if system resource monitoring is currently running
     */
    bool is_monitoring() const;
    
    /**
     * @brief Get historical metrics
     */
    std::vector<system_metrics> get_history(
        std::chrono::seconds duration = std::chrono::seconds(60)
    ) const;
};

/**
 * @brief Performance monitor combining profiling and system monitoring
 *
 * Implements kcenon::monitoring::metrics_collector for internal monitoring.
 * For interoperability with common::interfaces::IMonitor, use performance_monitor_adapter.
 *
 * @thread_safety Thread-safe. All public methods can be called concurrently.
 *   - profiler_ is thread-safe (uses internal synchronization)
 *   - system_monitor_ is thread-safe (uses internal synchronization)
 *   - thresholds_ protected by thresholds_mutex_
 *
 * @see performance_monitor_adapter For bridging to common::interfaces::IMonitor
 */
class performance_monitor : public metrics_collector {
private:
    performance_profiler profiler_;
    system_monitor system_monitor_;
    std::string name_;
    std::atomic<bool> enabled_{true};

    // Performance thresholds for alerting
    struct thresholds {
        double cpu_threshold{80.0};
        double memory_threshold{90.0};
        std::chrono::milliseconds latency_threshold{1000};
    } thresholds_;
    mutable std::mutex thresholds_mutex_;  // Protects thresholds_

    // Tagged metrics storage for counters, gauges, and histograms
    struct metric_data {
        std::atomic<double> value{0.0};
        recorded_metric_type type{recorded_metric_type::gauge};
        tag_map tags;
        std::atomic<std::chrono::system_clock::rep> last_update_ns{0};
        std::vector<double> histogram_values;  // Fixed ring buffer for histogram type only
        std::size_t histogram_write_idx{0};
        std::size_t max_histogram_samples{1000};
        mutable std::mutex histogram_mutex;
    };
    std::unordered_map<std::string, std::shared_ptr<metric_data>> tagged_metrics_;
    mutable std::shared_mutex metrics_mutex_;  // Protects tagged_metrics_
    
public:
    explicit performance_monitor(const std::string& name = "performance_monitor")
        : name_(name) {}
    
    // Implement metrics_collector interface

    /**
     * @brief Get the name of this performance monitor
     * @return The monitor name string
     */
    std::string get_name() const override { return name_; }

    /**
     * @brief Check if this performance monitor is enabled
     * @return True if the monitor is currently enabled
     */
    bool is_enabled() const override { return enabled_.load(std::memory_order_acquire); }
    
    common::VoidResult set_enabled(bool enable) override {
        enabled_.store(enable, std::memory_order_release);
        profiler_.set_enabled(enable);
        return common::ok();
    }

    common::VoidResult initialize() override {
        auto result = system_monitor_.start_monitoring();
        if (result.is_err()) {
            return common::VoidResult::err(result.error());
        }
        return common::ok();
    }

    common::VoidResult cleanup() override {
        auto result = system_monitor_.stop_monitoring();
        if (result.is_err()) {
            return common::VoidResult::err(result.error());
        }
        return common::ok();
    }

    common::Result<metrics_snapshot> collect() override;
    
    /**
     * @brief Create a scoped timer for an operation
     */
    scoped_timer time_operation(const std::string& operation_name) {
        return scoped_timer(&profiler_, operation_name);
    }
    
    /**
     * @brief Get performance profiler
     * @return Reference to the internal performance profiler
     */
    performance_profiler& get_profiler() { return profiler_; }

    /**
     * @brief Get performance profiler (const)
     * @return Const reference to the internal performance profiler
     */
    const performance_profiler& get_profiler() const { return profiler_; }

    /**
     * @brief Get system monitor
     * @return Reference to the internal system monitor
     */
    system_monitor& get_system_monitor() { return system_monitor_; }

    /**
     * @brief Get system monitor (const)
     * @return Const reference to the internal system monitor
     */
    const system_monitor& get_system_monitor() const { return system_monitor_; }
    
    /**
     * @brief Set performance thresholds
     * @thread_safety Thread-safe. Uses mutex for synchronization.
     */
    void set_cpu_threshold(double threshold) {
        std::lock_guard<std::mutex> lock(thresholds_mutex_);
        thresholds_.cpu_threshold = threshold;
    }

    void set_memory_threshold(double threshold) {
        std::lock_guard<std::mutex> lock(thresholds_mutex_);
        thresholds_.memory_threshold = threshold;
    }

    void set_latency_threshold(std::chrono::milliseconds threshold) {
        std::lock_guard<std::mutex> lock(thresholds_mutex_);
        thresholds_.latency_threshold = threshold;
    }

    /**
     * @brief Get current threshold values
     * @thread_safety Thread-safe. Uses mutex for synchronization.
     */
    thresholds get_thresholds() const {
        std::lock_guard<std::mutex> lock(thresholds_mutex_);
        return thresholds_;
    }
    
    /**
     * @brief Check if any thresholds are exceeded
     */
    common::Result<bool> check_thresholds() const;

    // IMonitor interface implementation (Phase 2.3.4)

    /**
     * @brief Reset all performance profiler samples and system metrics
     * @note For IMonitor interface compatibility, use performance_monitor_adapter
     */
    void reset() {
        profiler_.clear_all_samples();
        clear_all_metrics();
    }

    // =========================================================================
    // Tagged Metric Recording Methods
    // =========================================================================

    /**
     * @brief Record a counter metric (monotonically increasing value)
     *
     * @param name Metric name (must not be empty)
     * @param value Value to add (should be >= 0 for counters)
     * @param tags Key-value labels for metric dimensions (default: empty)
     * @return common::VoidResult Success or error with details
     *
     * @thread_safety Thread-safe, uses shared_mutex for synchronization
     *
     * @example
     * @code
     * // Without tags
     * monitor.record_counter("requests_total", 1);
     *
     * // With tags
     * monitor.record_counter("http_requests_total", 1, {
     *     {"method", "GET"},
     *     {"endpoint", "/api/users"},
     *     {"status_code", "200"}
     * });
     * @endcode
     */
    common::VoidResult record_counter(const std::string& name, double value,
                                      const tag_map& tags = {});

    /**
     * @brief Record a gauge metric (instantaneous value)
     *
     * @param name Metric name (must not be empty)
     * @param value Current value (can be positive or negative)
     * @param tags Key-value labels for metric dimensions (default: empty)
     * @return common::VoidResult Success or error with details
     *
     * @thread_safety Thread-safe, uses shared_mutex for synchronization
     *
     * @example
     * @code
     * // Without tags
     * monitor.record_gauge("temperature", 25.5);
     *
     * // With tags
     * monitor.record_gauge("active_connections", 42, {
     *     {"pool", "database"},
     *     {"host", "db-primary"}
     * });
     * @endcode
     */
    common::VoidResult record_gauge(const std::string& name, double value,
                                    const tag_map& tags = {});

    /**
     * @brief Record a histogram metric (distribution of values)
     *
     * @param name Metric name (must not be empty)
     * @param value Observed value to record
     * @param tags Key-value labels for metric dimensions (default: empty)
     * @return common::VoidResult Success or error with details
     *
     * @thread_safety Thread-safe, uses shared_mutex for synchronization
     *
     * @example
     * @code
     * // Without tags
     * monitor.record_histogram("response_time_ms", 150.5);
     *
     * // With tags
     * monitor.record_histogram("request_duration_ms", 150.5, {
     *     {"service", "auth"},
     *     {"operation", "login"}
     * });
     * @endcode
     */
    common::VoidResult record_histogram(const std::string& name, double value,
                                        const tag_map& tags = {});

    /**
     * @brief Get all recorded tagged metrics
     *
     * @return Vector of tagged_metric containing all recorded metrics with their tags
     *
     * @thread_safety Thread-safe, uses shared_mutex for synchronization
     */
    std::vector<tagged_metric> get_all_tagged_metrics() const;

    /**
     * @brief Clear all recorded tagged metrics
     *
     * @thread_safety Thread-safe, uses shared_mutex for synchronization
     */
    void clear_all_metrics();

private:
    /**
     * @brief Generate a unique key from metric name and tags
     */
    static std::string make_metric_key(const std::string& name, const tag_map& tags);

    /**
     * @brief Internal method to record a metric with type and tags
     */
    common::VoidResult record_metric_internal(const std::string& name, double value,
                                              recorded_metric_type type, const tag_map& tags);
};

/**
 * @brief Global performance monitor instance
 */
performance_monitor& global_performance_monitor();

/**
 * @brief Helper macro for timing code sections
 */
#define PERF_TIMER(operation_name) \
    kcenon::monitoring::scoped_timer _perf_timer( \
        &kcenon::monitoring::global_performance_monitor().get_profiler(), \
        operation_name \
    )

#define PERF_TIMER_CUSTOM(profiler, operation_name) \
    kcenon::monitoring::scoped_timer _perf_timer(profiler, operation_name)

/**
 * @brief Performance benchmark utility
 */
class performance_benchmark {
private:
    performance_profiler profiler_;
    std::string name_;
    std::uint32_t iterations_{1000};
    std::uint32_t warmup_iterations_{100};
    
public:
    explicit performance_benchmark(const std::string& name)
        : name_(name) {}
    
    /**
     * @brief Set number of benchmark iterations
     * @param iterations Number of iterations to run during the benchmark
     */
    void set_iterations(std::uint32_t iterations) {
        iterations_ = iterations;
    }

    /**
     * @brief Set number of warmup iterations
     * @param warmup Number of warmup iterations to run before the benchmark
     */
    void set_warmup_iterations(std::uint32_t warmup) {
        warmup_iterations_ = warmup;
    }
    
    /**
     * @brief Run a benchmark
     */
    template<typename Func>
    common::Result<performance_metrics> run(
        const std::string& operation_name,
        Func&& func
    ) {
        // Warmup
        for (std::uint32_t i = 0; i < warmup_iterations_; ++i) {
            func();
        }
        
        // Actual benchmark
        for (std::uint32_t i = 0; i < iterations_; ++i) {
            auto start = std::chrono::high_resolution_clock::now();
            
            try {
                func();
            } catch (...) {
                // Record error
                auto end = std::chrono::high_resolution_clock::now();
                auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    end - start
                );
                profiler_.record_sample(operation_name, duration, false);
                continue;
            }
            
            auto end = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
                end - start
            );
            profiler_.record_sample(operation_name, duration, true);
        }
        
        return profiler_.get_metrics(operation_name);
    }
    
    /**
     * @brief Compare two operations
     */
    template<typename Func1, typename Func2>
    common::Result<std::pair<performance_metrics, performance_metrics>> compare(
        const std::string& operation1_name,
        Func1&& func1,
        const std::string& operation2_name,
        Func2&& func2
    ) {
        auto result1 = run(operation1_name, std::forward<Func1>(func1));
        if (result1.is_err()) {
            return common::Result<std::pair<performance_metrics, performance_metrics>>::err(result1.error());
        }

        auto result2 = run(operation2_name, std::forward<Func2>(func2));
        if (result2.is_err()) {
            return common::Result<std::pair<performance_metrics, performance_metrics>>::err(result2.error());
        }

        return common::ok(std::make_pair(result1.value(), result2.value()));
    }
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Platform-specific system metrics collection functions
#if defined(__linux__)
/**
 * @brief Get system metrics on Linux using /proc filesystem
 * @return System metrics or error
 */
common::Result<system_metrics> get_linux_system_metrics();
#endif

#if defined(_WIN32)
/**
 * @brief Get system metrics on Windows using PDH API
 * @return System metrics or error
 */
common::Result<system_metrics> get_windows_system_metrics();
#endif

} } // namespace kcenon::monitoring