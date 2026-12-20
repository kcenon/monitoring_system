#pragma once

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.


/**
 * @file ring_buffer.h
 * @brief Lock-free ring buffer for efficient metric storage
 *
 * This file provides a high-performance, memory-efficient ring buffer
 * implementation specifically designed for metric storage with minimal
 * allocation overhead and cache-friendly access patterns.
 *
 * @note For C++20 module migration:
 *       - This header will be in the internal partition
 *       - Export only through buffer_manager or buffering_strategy
 */

#include <kcenon/monitoring/core/result_types.h>
#include <kcenon/monitoring/core/error_codes.h>
#include <memory>
#include <atomic>
#include <vector>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <type_traits>

namespace kcenon { namespace monitoring {

/**
 * @struct ring_buffer_config
 * @brief Configuration for ring buffer behavior
 */
struct ring_buffer_config {
    size_t capacity = 8192;                        // Default capacity (power of 2)
    bool overwrite_old = true;                     // Overwrite oldest data when full
    size_t batch_size = 64;                        // Batch size for bulk operations
    std::chrono::milliseconds gc_interval{1000};   // Garbage collection interval

    /**
     * @brief Validate ring buffer configuration
     */
    common::VoidResult validate() const {
        if (capacity == 0 || (capacity & (capacity - 1)) != 0) {
            return common::VoidResult::err(error_info(monitoring_error_code::invalid_configuration,
                             "Capacity must be a power of 2").to_common_error());
        }

        if (batch_size == 0 || batch_size > capacity) {
            return common::VoidResult::err(error_info(monitoring_error_code::invalid_configuration,
                             "Invalid batch size").to_common_error());
        }

        return common::ok();
    }
};

/**
 * @struct ring_buffer_stats
 * @brief Statistics for ring buffer performance monitoring
 *
 * Producer and consumer counters are aligned to separate 64-byte cache lines
 * to prevent false sharing between concurrent writers and readers.
 */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324) // structure was padded due to alignment specifier
#endif

struct ring_buffer_stats {
    // Producer cache line
    alignas(64) std::atomic<size_t> total_writes{0};
    std::atomic<size_t> overwrites{0};
    std::atomic<size_t> failed_writes{0};
    std::atomic<size_t> contention_retries{0};

    // Consumer cache line
    alignas(64) std::atomic<size_t> total_reads{0};
    std::atomic<size_t> failed_reads{0};

    alignas(64) std::chrono::system_clock::time_point creation_time;

    ring_buffer_stats() : creation_time(std::chrono::system_clock::now()) {}

    /**
     * @brief Get current utilization percentage
     */
    double get_utilization(size_t current_size, size_t capacity) const {
        return capacity > 0 ? (static_cast<double>(current_size) / capacity) * 100.0 : 0.0;
    }

    /**
     * @brief Get write success rate
     */
    double get_write_success_rate() const {
        auto total = total_writes.load();
        auto failed = failed_writes.load();
        return total > 0 ? (1.0 - static_cast<double>(failed) / total) * 100.0 : 100.0;
    }

    /**
     * @brief Get overflow rate (overwrites per total writes)
     */
    double get_overflow_rate() const {
        auto total = total_writes.load();
        auto overflows = overwrites.load();
        return total > 0 ? (static_cast<double>(overflows) / total) * 100.0 : 0.0;
    }

    /**
     * @brief Check if overflow rate is high (> 10%)
     */
    bool is_overflow_rate_high() const {
        return get_overflow_rate() > 10.0;
    }

    /**
     * @brief Get average contention (retries per write)
     */
    double get_avg_contention() const {
        auto total = total_writes.load();
        auto retries = contention_retries.load();
        return total > 0 ? static_cast<double>(retries) / total : 0.0;
    }

    /**
     * @brief Get read success rate
     */
    double get_read_success_rate() const {
        auto total = total_reads.load();
        auto failed = failed_reads.load();
        return total > 0 ? (1.0 - static_cast<double>(failed) / total) * 100.0 : 100.0;
    }
};

/**
 * @class ring_buffer
 * @brief Lock-free ring buffer with per-slot sequence publication (Vyukov MPMC)
 * @tparam T The type of elements to store
 *
 * Uses per-slot atomic sequence numbers so producers publish slots only after
 * writing element data and consumers release slots only after reading them.
 */
template<typename T>
class ring_buffer {
private:
    static_assert(std::is_move_constructible_v<T>, "T must be move constructible");
    static_assert(std::is_move_assignable_v<T>, "T must be move assignable");

    struct validated_tag {};

    struct alignas(64) slot_t {
        std::atomic<size_t> sequence{0};
        T data{};
    };

    alignas(64) std::atomic<size_t> enqueue_pos_{0};  // Producer cache line
    alignas(64) std::atomic<size_t> dequeue_pos_{0};  // Consumer cache line

    std::unique_ptr<slot_t[]> slots_;
    size_t mask_{0};
    size_t max_items_{0};
    ring_buffer_config config_;
    mutable ring_buffer_stats stats_;

    void init_slots() noexcept {
        for (size_t i = 0; i < config_.capacity; ++i) {
            slots_[i].sequence.store(i, std::memory_order_relaxed);
        }
    }

    // Private constructor for validated creation via create()
    ring_buffer(const ring_buffer_config& config, validated_tag)
        : slots_(std::make_unique<slot_t[]>(config.capacity))
        , mask_(config.capacity - 1)
        , max_items_(config.capacity > 1 ? config.capacity - 1 : 0)
        , config_(config) {
        init_slots();
    }

    /**
     * @brief Attempt to evict the oldest published item using the Vyukov dequeue protocol
     */
    bool evict_oldest() noexcept {
        size_t pos = dequeue_pos_.load(std::memory_order_acquire);
        for (size_t attempts = 0; attempts < 1024; ++attempts) {
            slot_t& cell = slots_[pos & mask_];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff =
                static_cast<std::ptrdiff_t>(seq) - static_cast<std::ptrdiff_t>(pos + 1);
            if (diff == 0) {
                if (dequeue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
                    cell.sequence.store(pos + config_.capacity, std::memory_order_release);
                    stats_.overwrites.fetch_add(1, std::memory_order_relaxed);
                    return true;
                }
            } else if (diff < 0) {
                const size_t enq = enqueue_pos_.load(std::memory_order_acquire);
                if (enq <= pos) {
                    return true;  // A consumer freed space concurrently
                }
                std::this_thread::yield();
                pos = dequeue_pos_.load(std::memory_order_acquire);
            } else {
                // Another consumer or producer already advanced dequeue_pos_
                return true;
            }
        }
        return false;
    }

public:
    /**
     * @brief Create a ring buffer with validated configuration
     * @param config Ring buffer configuration options
     * @return Result containing the ring buffer or error
     */
    static common::Result<std::unique_ptr<ring_buffer>> create(
        const ring_buffer_config& config = {}) {
        auto validation = config.validate();
        if (validation.is_err()) {
            return common::Result<std::unique_ptr<ring_buffer>>::err(
                error_info(monitoring_error_code::invalid_configuration,
                           "Invalid ring buffer configuration: " +
                               validation.error().message)
                    .to_common_error());
        }
        return common::ok(std::unique_ptr<ring_buffer>(
            new ring_buffer(config, validated_tag{})));
    }

    /**
     * @brief Constructor with configuration
     * @param config Ring buffer configuration options
     * @throws std::invalid_argument if configuration validation fails
     * @deprecated Use create() for Result-based error handling
     */
    explicit ring_buffer(const ring_buffer_config& config = {})
        : slots_(std::make_unique<slot_t[]>(config.capacity))
        , mask_(config.capacity - 1)
        , max_items_(config.capacity > 1 ? config.capacity - 1 : 0)
        , config_(config) {

        // Validate configuration
        auto validation = config_.validate();
        if (validation.is_err()) {
            throw std::invalid_argument("Invalid ring buffer configuration: " +
                                      validation.error().message);
        }
        init_slots();
    }

    // Non-copyable but moveable
    ring_buffer(const ring_buffer&) = delete;
    ring_buffer& operator=(const ring_buffer&) = delete;
    ring_buffer(ring_buffer&&) = default;
    ring_buffer& operator=(ring_buffer&&) = default;

    /**
     * @brief Write a single element to the buffer
     * @param item Item to write
     * @return Result indicating success or failure
     */
    common::VoidResult write(T&& item) {
        stats_.total_writes.fetch_add(1, std::memory_order_relaxed);

        if (max_items_ == 0) {
            stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
            return common::VoidResult::err(
                error_info(monitoring_error_code::storage_full,
                           "Ring buffer capacity too small").to_common_error());
        }

        size_t pos = enqueue_pos_.load(std::memory_order_relaxed);
        constexpr size_t max_retries = 1024;
        size_t retry_count = 0;

        for (;;) {
            const size_t deq = dequeue_pos_.load(std::memory_order_acquire);
            if (pos >= deq && (pos - deq) >= max_items_) {
                if (!config_.overwrite_old) {
                    stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
                    const size_t current_size = size();
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::storage_full,
                                   "Ring buffer is full (size: " +
                                   std::to_string(current_size) +
                                   "/" + std::to_string(config_.capacity) +
                                   ", overwrites: " +
                                   std::to_string(stats_.overwrites.load()) + ")")
                            .to_common_error());
                }

                if (!evict_oldest()) {
                    if (++retry_count > max_retries) {
                        stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
                        return common::VoidResult::err(
                            error_info(monitoring_error_code::collection_failed,
                                       "Failed to write to ring buffer after " +
                                       std::to_string(max_retries) +
                                       " retries (high contention)")
                                .to_common_error());
                    }
                    stats_.contention_retries.fetch_add(1, std::memory_order_relaxed);
                }
                pos = enqueue_pos_.load(std::memory_order_relaxed);
                continue;
            }

            slot_t& cell = slots_[pos & mask_];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff =
                static_cast<std::ptrdiff_t>(seq) - static_cast<std::ptrdiff_t>(pos);

            if (diff == 0) {
                if (enqueue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_acq_rel, std::memory_order_relaxed)) {
                    // Publish element only after writing data
                    cell.data = std::move(item);
                    cell.sequence.store(pos + 1, std::memory_order_release);
                    return common::ok();
                }
                stats_.contention_retries.fetch_add(1, std::memory_order_relaxed);
            } else if (diff < 0) {
                if (!config_.overwrite_old) {
                    const size_t deq_now = dequeue_pos_.load(std::memory_order_acquire);
                    if (pos >= deq_now && (pos - deq_now) >= max_items_) {
                        stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
                        const size_t current_size = size();
                        return common::VoidResult::err(
                            error_info(monitoring_error_code::storage_full,
                                       "Ring buffer is full (size: " +
                                       std::to_string(current_size) +
                                       "/" + std::to_string(config_.capacity) +
                                       ", overwrites: " +
                                       std::to_string(stats_.overwrites.load()) + ")")
                                .to_common_error());
                    }
                } else {
                    (void)evict_oldest();
                }

                if (++retry_count > max_retries) {
                    stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::collection_failed,
                                   "Failed to write to ring buffer after " +
                                   std::to_string(max_retries) +
                                   " retries (high contention)")
                            .to_common_error());
                }
                stats_.contention_retries.fetch_add(1, std::memory_order_relaxed);
                std::this_thread::yield();
                pos = enqueue_pos_.load(std::memory_order_relaxed);
            } else {
                if (++retry_count > max_retries) {
                    stats_.failed_writes.fetch_add(1, std::memory_order_relaxed);
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::collection_failed,
                                   "Failed to write to ring buffer after " +
                                   std::to_string(max_retries) +
                                   " retries (high contention)")
                            .to_common_error());
                }
                stats_.contention_retries.fetch_add(1, std::memory_order_relaxed);
                pos = enqueue_pos_.load(std::memory_order_relaxed);
            }
        }
    }

    /**
     * @brief Write multiple elements in batch
     * @param items Vector of items to write
     * @return Number of items successfully written
     */
    size_t write_batch(std::vector<T>&& items) {
        if (items.empty()) {
            return 0;
        }

        size_t written = 0;

        for (auto& item : items) {
            auto result = write(std::move(item));
            if (result.is_ok()) {
                ++written;
            } else if (!config_.overwrite_old) {
                // Stop on first failure if not overwriting to prevent data loss
                break;
            }
        }

        return written;
    }

    /**
     * @brief Read a single element from the buffer
     * @param item Reference to store the read item
     * @return Result indicating success or failure
     */
    common::VoidResult read(T& item) {
        stats_.total_reads.fetch_add(1, std::memory_order_relaxed);

        size_t pos = dequeue_pos_.load(std::memory_order_acquire);
        constexpr size_t max_retries = 4096;
        size_t retry_count = 0;

        for (;;) {
            slot_t& cell = slots_[pos & mask_];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff =
                static_cast<std::ptrdiff_t>(seq) - static_cast<std::ptrdiff_t>(pos + 1);

            if (diff == 0) {
                if (dequeue_pos_.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
                    item = std::move(cell.data);
                    cell.sequence.store(pos + config_.capacity, std::memory_order_release);
                    return common::ok();
                }
            } else if (diff < 0) {
                const size_t enq = enqueue_pos_.load(std::memory_order_acquire);
                if (pos >= enq) {
                    stats_.failed_reads.fetch_add(1, std::memory_order_relaxed);
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::collection_failed,
                                   "Ring buffer is empty").to_common_error());
                }
                if (++retry_count > max_retries) {
                    stats_.failed_reads.fetch_add(1, std::memory_order_relaxed);
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::collection_failed,
                                   "Ring buffer is empty").to_common_error());
                }
                std::this_thread::yield();
                pos = dequeue_pos_.load(std::memory_order_acquire);
            } else {
                pos = dequeue_pos_.load(std::memory_order_acquire);
            }
        }
    }

    /**
     * @brief Read multiple elements in batch
     * @param items Vector to store read items
     * @param max_count Maximum number of items to read
     * @return Number of items actually read
     */
    size_t read_batch(std::vector<T>& items, size_t max_count = SIZE_MAX) {
        if (max_count == 0) {
            return 0;
        }

        size_t batch_size = (std::min)(max_count, config_.batch_size);
        items.reserve(items.size() + batch_size);

        size_t read_count = 0;
        T temp_item;

        while (read_count < batch_size) {
            auto result = read(temp_item);
            if (result.is_err()) {
                break; // No more items to read
            }

            items.emplace_back(std::move(temp_item));
            ++read_count;
        }

        return read_count;
    }

    /**
     * @brief Peek at the next item without removing it
     * @param item Reference to store the peeked item
     * @return Result indicating success or failure
     */
    common::VoidResult peek(T& item) const {
        size_t pos = dequeue_pos_.load(std::memory_order_acquire);
        for (size_t attempts = 0; attempts < 1024; ++attempts) {
            const slot_t& cell = slots_[pos & mask_];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff =
                static_cast<std::ptrdiff_t>(seq) - static_cast<std::ptrdiff_t>(pos + 1);
            if (diff == 0) {
                item = cell.data; // Copy, don't move
                return common::ok();
            }
            if (diff < 0) {
                const size_t enq = enqueue_pos_.load(std::memory_order_acquire);
                if (pos >= enq) {
                    return common::VoidResult::err(
                        error_info(monitoring_error_code::collection_failed,
                                   "Ring buffer is empty").to_common_error());
                }
                std::this_thread::yield();
                pos = dequeue_pos_.load(std::memory_order_acquire);
            } else {
                pos = dequeue_pos_.load(std::memory_order_acquire);
            }
        }
        return common::VoidResult::err(
            error_info(monitoring_error_code::collection_failed,
                       "Ring buffer is empty").to_common_error());
    }

    /**
     * @brief Get current number of elements in buffer
     */
    size_t size() const noexcept {
        const size_t deq = dequeue_pos_.load(std::memory_order_acquire);
        const size_t enq = enqueue_pos_.load(std::memory_order_acquire);
        if (enq <= deq) {
            return 0;
        }
        return (std::min)(enq - deq, max_items_);
    }

    /**
     * @brief Check if buffer is empty
     */
    bool empty() const noexcept {
        return size() == 0;
    }

    /**
     * @brief Check if buffer is full
     */
    bool full() const noexcept {
        return size() >= max_items_;
    }

    /**
     * @brief Get buffer capacity
     */
    size_t capacity() const noexcept {
        return config_.capacity;
    }

    /**
     * @brief Clear all elements in the buffer
     */
    void clear() noexcept {
        enqueue_pos_.store(0, std::memory_order_relaxed);
        dequeue_pos_.store(0, std::memory_order_relaxed);
        init_slots();
        std::atomic_thread_fence(std::memory_order_release);
    }

    /**
     * @brief Get buffer configuration
     */
    const ring_buffer_config& get_config() const noexcept {
        return config_;
    }

    /**
     * @brief Get buffer statistics
     */
    const ring_buffer_stats& get_stats() const noexcept {
        return stats_;
    }

    /**
     * @brief Reset statistics
     */
    void reset_stats() noexcept {
        stats_.total_writes.store(0);
        stats_.total_reads.store(0);
        stats_.overwrites.store(0);
        stats_.failed_writes.store(0);
        stats_.failed_reads.store(0);
        stats_.contention_retries.store(0);
        stats_.creation_time = std::chrono::system_clock::now();
    }

    /**
     * @brief Check if buffer is experiencing high overflow
     * @return true if overflow rate exceeds threshold
     */
    bool is_overflow_rate_high() const noexcept {
        return stats_.is_overflow_rate_high();
    }

    /**
     * @brief Get overflow rate percentage
     */
    double get_overflow_rate() const noexcept {
        return stats_.get_overflow_rate();
    }
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

/**
 * @brief Helper function to create a ring buffer with default configuration
 */
template<typename T>
std::unique_ptr<ring_buffer<T>> make_ring_buffer(size_t capacity = 8192) {
    ring_buffer_config config;
    config.capacity = capacity;
    return std::make_unique<ring_buffer<T>>(config);
}

/**
 * @brief Helper function to create a ring buffer with custom configuration
 */
template<typename T>
std::unique_ptr<ring_buffer<T>> make_ring_buffer(const ring_buffer_config& config) {
    return std::make_unique<ring_buffer<T>>(config);
}

} } // namespace kcenon::monitoring
