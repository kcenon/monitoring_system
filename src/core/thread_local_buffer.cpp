// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file thread_local_buffer.cpp
 * @brief Thread-local buffer implementation for lock-free metric collection
 */

#include <kcenon/monitoring/core/thread_local_buffer.h>
#include <kcenon/monitoring/core/central_collector.h>

namespace kcenon { namespace monitoring {

thread_local_buffer::thread_local_buffer(size_t capacity,
                                         std::shared_ptr<central_collector> collector)
    : capacity_(capacity)
    , collector_(collector)
    , stats_() {
    // Reserve capacity but defer allocation until first use.
    // Short-lived threads that never record metrics avoid the cost
    // of constructing `capacity` metric_sample objects up front.
    buffer_.reserve(capacity);
}

thread_local_buffer::~thread_local_buffer() {
    // Flush any remaining samples before destruction
    if (write_index_ > 0) {
        flush();
    }
}

bool thread_local_buffer::record(const metric_sample& sample) {
    if (is_full()) {
        return false;  // Buffer full, caller should flush
    }

    // Grow the vector lazily on first use (capacity is already reserved)
    if (write_index_ < buffer_.size()) {
        buffer_[write_index_] = sample;
    } else {
        buffer_.push_back(sample);
    }
    ++write_index_;
    ++stats_.total_records;
    return true;
}

bool thread_local_buffer::record(metric_sample&& sample) {
    if (is_full()) {
        return false;
    }

    if (write_index_ < buffer_.size()) {
        buffer_[write_index_] = std::move(sample);
    } else {
        buffer_.push_back(std::move(sample));
    }
    ++write_index_;
    ++stats_.total_records;
    return true;
}

bool thread_local_buffer::record_auto_flush(const metric_sample& sample) {
    if (!record(sample)) {
        // Buffer full, flush and retry
        flush();
        ++stats_.auto_flushes;
        return record(sample);
    }
    return true;
}

bool thread_local_buffer::record_auto_flush(metric_sample&& sample) {
    if (!record(std::move(sample))) {
        flush();
        ++stats_.auto_flushes;
        return record(std::move(sample));
    }
    return true;
}

size_t thread_local_buffer::flush() {
    if (write_index_ == 0 || !collector_) {
        return 0;  // Nothing to flush or no collector
    }

    size_t flushed = write_index_;

    // Pass contiguous span directly without copying into a temporary vector
    collector_->receive_batch(buffer_.data(), write_index_);

    // Reset write index (buffer stays allocated)
    write_index_ = 0;
    ++stats_.total_flushes;

    return flushed;
}

}} // namespace kcenon::monitoring
