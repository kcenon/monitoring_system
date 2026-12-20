// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file distributed_tracer.cpp
 * @brief Implementation of distributed tracing functionality
 */

#include <kcenon/monitoring/tracing/distributed_tracer.h>
#include <kcenon/monitoring/exporters/trace_exporters.h>
#include <thread>
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <shared_mutex>

namespace kcenon { namespace monitoring {

namespace {

std::string format_current_thread_id() {
    const std::size_t tid = std::hash<std::thread::id>{}(std::this_thread::get_id());
    static constexpr char kHex[] = "0123456789abcdef";
    std::array<char, sizeof(std::size_t) * 2> buf{};
    std::size_t v = tid;
    for (int i = static_cast<int>(buf.size()) - 1; i >= 0; --i) {
        buf[static_cast<std::size_t>(i)] = kHex[v & 0xFU];
        v >>= 4;
    }
    return std::string(buf.data(), buf.size());
}

std::vector<trace_span> materialize_spans(
    const std::vector<std::shared_ptr<const trace_span>>& span_ptrs) {
    std::vector<trace_span> out;
    out.reserve(span_ptrs.size());
    for (const auto& sp : span_ptrs) {
        if (sp) {
            out.push_back(*sp);
        }
    }
    return out;
}

}  // namespace

/**
 * @brief Private implementation of distributed tracer
 */
struct distributed_tracer::tracer_impl {
    // Thread-local storage for current span
    static thread_local std::shared_ptr<trace_span> current_span;

    // Storage for all spans (shared_ptr<const trace_span> avoids deep-copying spans)
    mutable std::shared_mutex spans_mutex;
    std::unordered_map<std::string, std::vector<std::shared_ptr<const trace_span>>> traces;

    // Export buffer for finished spans
    std::vector<std::shared_ptr<const trace_span>> finished_spans_;
    mutable std::mutex export_mutex_;
    size_t export_batch_size_ = 100;

    // Exporter integration
    std::shared_ptr<trace_exporter_interface> exporter_;
    trace_export_settings export_settings_;
    std::atomic<std::size_t> exported_spans_{0};
    std::atomic<std::size_t> failed_exports_{0};
    std::atomic<std::size_t> dropped_spans_{0};

    // Configuration
    std::string default_service_name{"monitoring_system"};
    std::atomic<size_t> max_traces{10000};
    std::atomic<size_t> max_spans_per_trace{1000};
    
    /**
     * @brief Store a span pointer without deep copy
     */
    common::Result<bool> store_span(std::shared_ptr<const trace_span> span) {
        if (!span) {
            return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::invalid_argument, "Error").to_common_error());
        }

        std::unique_lock lock(spans_mutex);
        
        auto& trace_spans = traces[span->trace_id];
        if (trace_spans.size() >= max_spans_per_trace) {
            return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::resource_exhausted, "Error").to_common_error());
        }
        
        trace_spans.push_back(std::move(span));
        
        // Cleanup old traces if we have too many
        if (traces.size() > max_traces) {
            // Find oldest trace (simple strategy - in production, use LRU or time-based)
            auto oldest = traces.begin();
            traces.erase(oldest);
        }
        
        return true;
    }
    
    /**
     * @brief Generate unique span ID
     */
    std::string generate_span_id() {
        return thread_context::generate_request_id();
    }
    
    /**
     * @brief Generate unique trace ID
     */
    std::string generate_trace_id() {
        return thread_context::generate_correlation_id();
    }

    /**
     * @brief Export spans using a snapshotted exporter outside export_mutex_
     */
    common::VoidResult export_with_snapshot(
        const std::shared_ptr<trace_exporter_interface>& exporter,
        const std::vector<std::shared_ptr<const trace_span>>& span_ptrs) {
        if (!exporter) {
            return common::ok();
        }

        auto materialized = materialize_spans(span_ptrs);
        auto result = exporter->export_spans(materialized);
        if (result.is_ok()) {
            exported_spans_.fetch_add(materialized.size(), std::memory_order_relaxed);
        } else {
            failed_exports_.fetch_add(1, std::memory_order_relaxed);
        }
        return result;
    }

    /**
     * @brief Check if queue is at capacity and drop spans if necessary
     * @note Caller must hold export_mutex_
     * @return Number of spans dropped
     */
    std::size_t enforce_queue_limit() {
        if (finished_spans_.size() <= export_settings_.max_queue_size) {
            return 0;
        }

        std::size_t to_drop = finished_spans_.size() - export_settings_.max_queue_size;
        finished_spans_.erase(finished_spans_.begin(),
                              finished_spans_.begin() + static_cast<std::ptrdiff_t>(to_drop));
        dropped_spans_.fetch_add(to_drop, std::memory_order_relaxed);
        return to_drop;
    }
};

// Define thread-local storage
thread_local std::shared_ptr<trace_span> distributed_tracer::tracer_impl::current_span;

distributed_tracer::distributed_tracer() 
    : impl_(std::make_unique<tracer_impl>()) {
}

distributed_tracer::~distributed_tracer() = default;

distributed_tracer::distributed_tracer(distributed_tracer&&) noexcept = default;
distributed_tracer& distributed_tracer::operator=(distributed_tracer&&) noexcept = default;

common::Result<std::shared_ptr<trace_span>> distributed_tracer::start_span(
    const std::string& operation_name,
    const std::string& service_name) {
    
    auto span = std::make_shared<trace_span>();
    span->trace_id = impl_->generate_trace_id();
    span->span_id = impl_->generate_span_id();
    span->operation_name = operation_name;
    span->service_name = service_name.empty() ? impl_->default_service_name : service_name;
    span->start_time = std::chrono::system_clock::now();
    
    // Add default tags
    span->tags["span.kind"] = "internal";
    span->tags["service.name"] = span->service_name;
    
    // Get thread context if available
    auto* ctx = thread_context::current();
    if (ctx) {
        span->tags["thread.id"] = format_current_thread_id();
        if (!ctx->correlation_id.empty()) {
            span->tags["correlation.id"] = ctx->correlation_id;
        }
    }
    
    return span;
}

common::Result<std::shared_ptr<trace_span>> distributed_tracer::start_child_span(
    const trace_span& parent,
    const std::string& operation_name) {
    
    auto span = std::make_shared<trace_span>();
    span->trace_id = parent.trace_id;
    span->span_id = impl_->generate_span_id();
    span->parent_span_id = parent.span_id;
    span->operation_name = operation_name;
    span->service_name = parent.service_name;
    span->start_time = std::chrono::system_clock::now();
    
    // Inherit baggage from parent
    span->baggage = parent.baggage;
    
    // Add default tags
    span->tags["span.kind"] = "internal";
    span->tags["service.name"] = span->service_name;
    span->tags["parent.span.id"] = parent.span_id;
    
    return span;
}

common::Result<std::shared_ptr<trace_span>> distributed_tracer::start_span_from_context(
    const trace_context& context,
    const std::string& operation_name) {
    
    auto span = std::make_shared<trace_span>();
    span->trace_id = context.trace_id;
    span->span_id = impl_->generate_span_id();
    span->parent_span_id = context.span_id;
    span->operation_name = operation_name;
    span->service_name = impl_->default_service_name;
    span->start_time = std::chrono::system_clock::now();
    
    // Copy baggage from context
    span->baggage = context.baggage;
    
    // Add tags
    span->tags["span.kind"] = "server";
    span->tags["service.name"] = span->service_name;
    span->tags["parent.span.id"] = context.span_id;
    
    return span;
}

common::Result<bool> distributed_tracer::finish_span(std::shared_ptr<trace_span> span) {
    if (!span) {
        return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::invalid_argument, "Error").to_common_error());
    }

    if (span->is_finished()) {
        return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::already_exists, "Error").to_common_error());
    }

    span->end_time = std::chrono::system_clock::now();
    span->calculate_duration();

    // Set status if not already set
    if (span->status == trace_span::status_code::unset) {
        span->status = trace_span::status_code::ok;
    }

    std::shared_ptr<const trace_span> const_span = span;
    std::shared_ptr<trace_exporter_interface> exporter_snapshot;
    std::vector<std::shared_ptr<const trace_span>> spans_to_export;

    // Store in export buffer and snapshot exporter + batch before unlocking
    {
        std::lock_guard<std::mutex> lock(impl_->export_mutex_);
        impl_->finished_spans_.push_back(const_span);

        // Enforce queue size limit
        impl_->enforce_queue_limit();

        // Auto-flush when buffer reaches threshold
        if (impl_->export_settings_.export_on_finish &&
            impl_->finished_spans_.size() >= impl_->export_settings_.batch_size) {
            exporter_snapshot = impl_->exporter_;
            if (exporter_snapshot) {
                spans_to_export.swap(impl_->finished_spans_);
            } else {
                impl_->finished_spans_.clear();
            }
        }
    }

    // Export outside export_mutex_ so I/O does not block concurrent span finishes
    if (exporter_snapshot && !spans_to_export.empty()) {
        auto export_result = impl_->export_with_snapshot(exporter_snapshot, spans_to_export);
        if (export_result.is_err()) {
            std::lock_guard<std::mutex> lock(impl_->export_mutex_);
            impl_->finished_spans_.insert(impl_->finished_spans_.end(),
                                         std::make_move_iterator(spans_to_export.begin()),
                                         std::make_move_iterator(spans_to_export.end()));
            impl_->enforce_queue_limit();
        }
    }

    // Store the span in traces collection without deep copy
    return impl_->store_span(std::move(const_span));
}

std::shared_ptr<trace_span> distributed_tracer::get_current_span() const {
    return impl_->current_span;
}

void distributed_tracer::set_current_span(std::shared_ptr<trace_span> span) {
    impl_->current_span = span;
}

trace_context distributed_tracer::extract_context(const trace_span& span) const {
    trace_context ctx;
    ctx.trace_id = span.trace_id;
    ctx.span_id = span.span_id;
    ctx.trace_flags = "01";  // Sampled
    ctx.baggage = span.baggage;
    return ctx;
}

common::Result<std::vector<trace_span>> distributed_tracer::get_trace(const std::string& trace_id) const {
    std::shared_lock lock(impl_->spans_mutex);

    auto it = impl_->traces.find(trace_id);
    if (it == impl_->traces.end()) {
        error_info err(kcenon::monitoring::monitoring_error_code::not_found, "Trace not found");
        return common::Result<std::vector<trace_span>>::err(err.to_common_error());
    }

    return common::ok(materialize_spans(it->second));
}

common::Result<bool> distributed_tracer::export_spans(std::vector<trace_span> spans) {
    // In a real implementation, this would export to Jaeger, Zipkin, etc.
    // For now, just validate the spans
    for (const auto& span : spans) {
        if (!span.is_finished()) {
            return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::invalid_state, "Error").to_common_error());
        }
    }
    
    // Store spans under a single lock acquisition
    std::unique_lock lock(impl_->spans_mutex);
    for (auto& span : spans) {
        auto const_span = std::make_shared<const trace_span>(std::move(span));
        auto& trace_spans = impl_->traces[const_span->trace_id];
        if (trace_spans.size() >= impl_->max_spans_per_trace) {
            return common::Result<bool>::err(error_info(kcenon::monitoring::monitoring_error_code::resource_exhausted, "Error").to_common_error());
        }
        trace_spans.push_back(std::move(const_span));
        if (impl_->traces.size() > impl_->max_traces) {
            impl_->traces.erase(impl_->traces.begin());
        }
    }

    return common::ok(true);
}

void distributed_tracer::set_exporter(std::shared_ptr<trace_exporter_interface> exporter) {
    std::lock_guard<std::mutex> lock(impl_->export_mutex_);
    impl_->exporter_ = std::move(exporter);
}

std::shared_ptr<trace_exporter_interface> distributed_tracer::get_exporter() const {
    std::lock_guard<std::mutex> lock(impl_->export_mutex_);
    return impl_->exporter_;
}

void distributed_tracer::configure_export(const trace_export_settings& settings) {
    std::lock_guard<std::mutex> lock(impl_->export_mutex_);
    impl_->export_settings_ = settings;
    impl_->export_batch_size_ = settings.batch_size;
}

trace_export_settings distributed_tracer::get_export_settings() const {
    std::lock_guard<std::mutex> lock(impl_->export_mutex_);
    return impl_->export_settings_;
}

common::VoidResult distributed_tracer::flush() {
    std::shared_ptr<trace_exporter_interface> exporter_snapshot;
    std::vector<std::shared_ptr<const trace_span>> spans_to_export;

    {
        std::lock_guard<std::mutex> lock(impl_->export_mutex_);

        if (impl_->finished_spans_.empty()) {
            return common::ok();
        }

        if (!impl_->exporter_) {
            // No exporter configured, just clear the buffer
            impl_->finished_spans_.clear();
            return common::ok();
        }

        exporter_snapshot = impl_->exporter_;
        spans_to_export.swap(impl_->finished_spans_);
    }

    // Export outside export_mutex_
    auto result = impl_->export_with_snapshot(exporter_snapshot, spans_to_export);
    if (result.is_err()) {
        // On failure, put spans back
        std::lock_guard<std::mutex> lock(impl_->export_mutex_);
        impl_->finished_spans_.insert(impl_->finished_spans_.end(),
                                     std::make_move_iterator(spans_to_export.begin()),
                                     std::make_move_iterator(spans_to_export.end()));
        impl_->enforce_queue_limit();
    }

    return result;
}

std::unordered_map<std::string, std::size_t> distributed_tracer::get_export_stats() const {
    std::size_t pending = 0;
    {
        std::lock_guard<std::mutex> lock(impl_->export_mutex_);
        pending = impl_->finished_spans_.size();
    }

    return {
        {"exported_spans", impl_->exported_spans_.load(std::memory_order_relaxed)},
        {"failed_exports", impl_->failed_exports_.load(std::memory_order_relaxed)},
        {"dropped_spans", impl_->dropped_spans_.load(std::memory_order_relaxed)},
        {"pending_spans", pending}
    };
}

// Global tracer instance
distributed_tracer& global_tracer() {
    static distributed_tracer instance;
    return instance;
}

} } // namespace kcenon::monitoring