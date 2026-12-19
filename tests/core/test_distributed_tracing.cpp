// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file test_distributed_tracing.cpp
 * @brief Unit tests for distributed tracing functionality
 */

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <kcenon/monitoring/tracing/distributed_tracer.h>
#include <kcenon/monitoring/exporters/trace_exporters.h>

using namespace kcenon::monitoring;

class DistributedTracingTest : public ::testing::Test {
protected:
    distributed_tracer tracer;
    
    void SetUp() override {
        // Reset global tracer state if needed
    }
    
    void TearDown() override {
        // Cleanup
    }
};

TEST_F(DistributedTracingTest, CreateRootSpan) {
    auto span_result = tracer.start_span("test_operation", "test_service");
    ASSERT_TRUE(span_result.is_ok());
    
    auto span = span_result.value();
    EXPECT_FALSE(span->trace_id.empty());
    EXPECT_FALSE(span->span_id.empty());
    EXPECT_TRUE(span->parent_span_id.empty());
    EXPECT_EQ(span->operation_name, "test_operation");
    EXPECT_EQ(span->service_name, "test_service");
    EXPECT_FALSE(span->is_finished());
}

TEST_F(DistributedTracingTest, CreateChildSpan) {
    auto parent_result = tracer.start_span("parent_operation");
    ASSERT_TRUE(parent_result.is_ok());
    auto parent = parent_result.value();
    
    auto child_result = tracer.start_child_span(*parent, "child_operation");
    ASSERT_TRUE(child_result.is_ok());
    auto child = child_result.value();
    
    EXPECT_EQ(child->trace_id, parent->trace_id);
    EXPECT_NE(child->span_id, parent->span_id);
    EXPECT_EQ(child->parent_span_id, parent->span_id);
    EXPECT_EQ(child->operation_name, "child_operation");
}

TEST_F(DistributedTracingTest, FinishSpan) {
    auto span_result = tracer.start_span("test_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    // Add some delay to have measurable duration
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    
    auto finish_result = tracer.finish_span(span);
    ASSERT_TRUE(finish_result.is_ok());
    
    EXPECT_TRUE(span->is_finished());
    EXPECT_GT(span->duration.count(), 0);
    EXPECT_EQ(span->status, trace_span::status_code::ok);
}

TEST_F(DistributedTracingTest, CannotFinishSpanTwice) {
    auto span_result = tracer.start_span("test_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();

    auto first_finish = tracer.finish_span(span);
    ASSERT_TRUE(first_finish.is_ok());

    auto second_finish = tracer.finish_span(span);
    ASSERT_TRUE(second_finish.is_err());
}

TEST_F(DistributedTracingTest, TraceContextPropagation) {
    auto span_result = tracer.start_span("test_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    // Add baggage
    span->baggage["user_id"] = "12345";
    span->baggage["request_type"] = "api";
    
    // Extract context - explicitly use const trace_span&
    const trace_span& span_ref = *span;
    auto context = tracer.extract_context(span_ref);
    EXPECT_EQ(context.trace_id, span->trace_id);
    EXPECT_EQ(context.span_id, span->span_id);
    EXPECT_EQ(context.baggage["user_id"], "12345");
    EXPECT_EQ(context.baggage["request_type"], "api");
}

TEST_F(DistributedTracingTest, W3CTraceContextFormat) {
    trace_context ctx;
    ctx.trace_id = "0af7651916cd43dd8448eb211c80319c";
    ctx.span_id = "b7ad6b7169203331";
    ctx.trace_flags = "01";
    
    auto header = ctx.to_w3c_traceparent();
    EXPECT_EQ(header, "00-0af7651916cd43dd8448eb211c80319c-b7ad6b7169203331-01");
    
    auto parsed_result = trace_context::from_w3c_traceparent(header);
    ASSERT_TRUE(parsed_result.is_ok());
    auto parsed = parsed_result.value();
    
    EXPECT_EQ(parsed.trace_id, ctx.trace_id);
    EXPECT_EQ(parsed.span_id, ctx.span_id);
    EXPECT_EQ(parsed.trace_flags, ctx.trace_flags);
}

TEST_F(DistributedTracingTest, InjectExtractContext) {
    auto span_result = tracer.start_span("test_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();

    span->baggage["test_key"] = "test_value";

    // Inject into carrier (simulating HTTP headers)
    std::unordered_map<std::string, std::string> headers;
    auto context = tracer.extract_context(*span);
    tracer.inject_context(context, headers);

    EXPECT_TRUE(headers.contains("traceparent"));
    EXPECT_TRUE(headers.contains("baggage-test_key"));

    // Verify traceparent header format (00-traceid-spanid-flags)
    auto traceparent = headers["traceparent"];
    EXPECT_EQ(traceparent.substr(0, 3), "00-");
    EXPECT_FALSE(traceparent.empty());

    // Extract from carrier
    auto extracted_result = tracer.extract_context_from_carrier(headers);
    ASSERT_TRUE(extracted_result.is_ok());
    auto extracted = extracted_result.value();

    // Verify baggage is preserved through inject/extract cycle
    EXPECT_EQ(extracted.baggage["test_key"], "test_value");

    // Verify trace_id and span_id are extracted (may differ from original due to W3C format)
    EXPECT_FALSE(extracted.trace_id.empty());
    EXPECT_FALSE(extracted.span_id.empty());
}

TEST_F(DistributedTracingTest, StartSpanFromContext) {
    // Simulate incoming request with trace context
    trace_context incoming_ctx;
    incoming_ctx.trace_id = "0af7651916cd43dd8448eb211c80319c";
    incoming_ctx.span_id = "b7ad6b7169203331";
    incoming_ctx.baggage["user_id"] = "67890";
    
    auto span_result = tracer.start_span_from_context(incoming_ctx, "handle_request");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    EXPECT_EQ(span->trace_id, incoming_ctx.trace_id);
    EXPECT_NE(span->span_id, incoming_ctx.span_id);  // New span ID
    EXPECT_EQ(span->parent_span_id, incoming_ctx.span_id);
    EXPECT_EQ(span->baggage["user_id"], "67890");
}

TEST_F(DistributedTracingTest, CurrentSpanManagement) {
    EXPECT_EQ(tracer.get_current_span(), nullptr);
    
    auto span_result = tracer.start_span("test_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    tracer.set_current_span(span);
    EXPECT_EQ(tracer.get_current_span(), span);
    
    // Different thread should have different current span
    std::thread other_thread([&]() {
        EXPECT_EQ(tracer.get_current_span(), nullptr);
        
        auto other_span_result = tracer.start_span("other_operation");
        ASSERT_TRUE(other_span_result.is_ok());
        auto other_span = other_span_result.value();
        
        tracer.set_current_span(other_span);
        EXPECT_EQ(tracer.get_current_span(), other_span);
    });
    other_thread.join();
    
    // Original thread should still have its span
    EXPECT_EQ(tracer.get_current_span(), span);
}

TEST_F(DistributedTracingTest, ScopedSpan) {
    {
        auto span_result = tracer.start_span("scoped_operation");
        ASSERT_TRUE(span_result.is_ok());
        scoped_span scoped(span_result.value(), &tracer);
        
        EXPECT_EQ(tracer.get_current_span(), span_result.value());
        EXPECT_FALSE(scoped->is_finished());
        
        // Span should be accessible via scoped object
        scoped->tags["custom_tag"] = "custom_value";
    }
    // Span should be finished after leaving scope
    // Note: We can't directly check as the span is finished and stored
}

TEST_F(DistributedTracingTest, GetTrace) {
    auto span1_result = tracer.start_span("operation1");
    ASSERT_TRUE(span1_result.is_ok());
    auto span1 = span1_result.value();
    
    auto span2_result = tracer.start_child_span(*span1, "operation2");
    ASSERT_TRUE(span2_result.is_ok());
    auto span2 = span2_result.value();
    
    auto span3_result = tracer.start_child_span(*span2, "operation3");
    ASSERT_TRUE(span3_result.is_ok());
    auto span3 = span3_result.value();
    
    // Finish all spans
    tracer.finish_span(span1);
    tracer.finish_span(span2);
    tracer.finish_span(span3);
    
    // Get all spans for the trace
    auto trace_result = tracer.get_trace(span1->trace_id);
    ASSERT_TRUE(trace_result.is_ok());
    auto trace = trace_result.value();
    
    EXPECT_EQ(trace.size(), 3);
    
    // All spans should have the same trace ID
    for (const auto& span : trace) {
        EXPECT_EQ(span.trace_id, span1->trace_id);
        EXPECT_TRUE(span.is_finished());
    }
}

TEST_F(DistributedTracingTest, SpanTags) {
    auto span_result = tracer.start_span("tagged_operation", "my_service");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    // Check default tags
    EXPECT_EQ(span->tags["span.kind"], "internal");
    EXPECT_EQ(span->tags["service.name"], "my_service");
    
    // Add custom tags
    span->tags["http.method"] = "GET";
    span->tags["http.status_code"] = "200";
    span->tags["user.id"] = "user123";
    
    EXPECT_EQ(span->tags["http.method"], "GET");
    EXPECT_EQ(span->tags["http.status_code"], "200");
    EXPECT_EQ(span->tags["user.id"], "user123");
}

TEST_F(DistributedTracingTest, SpanStatus) {
    auto span_result = tracer.start_span("status_operation");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    
    EXPECT_EQ(span->status, trace_span::status_code::unset);
    
    // Set error status
    span->status = trace_span::status_code::error;
    span->status_message = "Operation failed due to timeout";
    
    tracer.finish_span(span);
    
    EXPECT_EQ(span->status, trace_span::status_code::error);
    EXPECT_EQ(span->status_message, "Operation failed due to timeout");
}

TEST_F(DistributedTracingTest, BaggagePropagation) {
    auto parent_result = tracer.start_span("parent");
    ASSERT_TRUE(parent_result.is_ok());
    auto parent = parent_result.value();
    
    parent->baggage["session_id"] = "abc123";
    parent->baggage["feature_flag"] = "enabled";
    
    auto child_result = tracer.start_child_span(*parent, "child");
    ASSERT_TRUE(child_result.is_ok());
    auto child = child_result.value();
    
    // Child should inherit baggage
    EXPECT_EQ(child->baggage["session_id"], "abc123");
    EXPECT_EQ(child->baggage["feature_flag"], "enabled");
    
    // Child can add its own baggage
    child->baggage["child_data"] = "xyz";
    
    auto grandchild_result = tracer.start_child_span(*child, "grandchild");
    ASSERT_TRUE(grandchild_result.is_ok());
    auto grandchild = grandchild_result.value();
    
    // Grandchild should have all baggage
    EXPECT_EQ(grandchild->baggage["session_id"], "abc123");
    EXPECT_EQ(grandchild->baggage["feature_flag"], "enabled");
    EXPECT_EQ(grandchild->baggage["child_data"], "xyz");
}

TEST_F(DistributedTracingTest, ExportSpans) {
    std::vector<trace_span> spans_to_export;
    
    // Create and finish spans
    for (int i = 0; i < 5; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        auto span = span_result.value();
        
        tracer.finish_span(span);
        spans_to_export.push_back(*span);
    }
    
    auto export_result = tracer.export_spans(spans_to_export);
    ASSERT_TRUE(export_result.is_ok());
    
    // Verify spans were stored
    auto trace_result = tracer.get_trace(spans_to_export[0].trace_id);
    ASSERT_TRUE(trace_result.is_ok());
    auto trace = trace_result.value();
    
    // Note: In this test, all spans have different trace IDs
    // In a real scenario, they might be part of the same trace
}

// Test with macros
TEST_F(DistributedTracingTest, TraceMacros) {
    {
        TRACE_SPAN("macro_operation");
        
        // The span should be active
        auto current = global_tracer().get_current_span();
        ASSERT_NE(current, nullptr);
        EXPECT_EQ(current->operation_name, "macro_operation");
        
        // Nested span
        {
            TRACE_CHILD_SPAN(*current, "nested_operation");
            auto nested = global_tracer().get_current_span();
            ASSERT_NE(nested, nullptr);
            EXPECT_EQ(nested->operation_name, "nested_operation");
            EXPECT_EQ(nested->parent_span_id, current->span_id);
        }
    }
    // Spans should be finished after leaving scope
}

// Mock exporter for testing exporter integration
class MockTraceExporter : public trace_exporter_interface {
public:
    std::vector<trace_span> exported_spans;
    std::atomic<std::size_t> export_count{0};
    std::atomic<std::size_t> flush_count{0};
    std::atomic<std::size_t> shutdown_count{0};
    bool should_fail = false;

    kcenon::common::VoidResult export_spans(const std::vector<trace_span>& spans) override {
        if (should_fail) {
            return kcenon::common::VoidResult::err(error_info(monitoring_error_code::operation_failed,
                "Mock export failure", "test").to_common_error());
        }
        for (const auto& span : spans) {
            exported_spans.push_back(span);
        }
        export_count++;
        return kcenon::common::ok();
    }

    kcenon::common::VoidResult flush() override {
        flush_count++;
        return kcenon::common::ok();
    }

    kcenon::common::VoidResult shutdown() override {
        shutdown_count++;
        return kcenon::common::ok();
    }

    std::unordered_map<std::string, std::size_t> get_stats() const override {
        return {
            {"exported_spans", exported_spans.size()},
            {"export_count", export_count.load()},
            {"flush_count", flush_count.load()},
            {"shutdown_count", shutdown_count.load()}
        };
    }
};

class ExporterIntegrationTest : public ::testing::Test {
protected:
    distributed_tracer tracer;
    std::shared_ptr<MockTraceExporter> mock_exporter;

    void SetUp() override {
        mock_exporter = std::make_shared<MockTraceExporter>();
    }

    void TearDown() override {
        tracer.set_exporter(nullptr);
    }
};

TEST_F(ExporterIntegrationTest, SetAndGetExporter) {
    EXPECT_EQ(tracer.get_exporter(), nullptr);

    tracer.set_exporter(mock_exporter);
    EXPECT_EQ(tracer.get_exporter(), mock_exporter);

    tracer.set_exporter(nullptr);
    EXPECT_EQ(tracer.get_exporter(), nullptr);
}

TEST_F(ExporterIntegrationTest, ConfigureExportSettings) {
    trace_export_settings settings;
    settings.batch_size = 50;
    settings.max_queue_size = 1000;
    settings.export_on_finish = true;

    tracer.configure_export(settings);

    auto retrieved = tracer.get_export_settings();
    EXPECT_EQ(retrieved.batch_size, 50);
    EXPECT_EQ(retrieved.max_queue_size, 1000);
    EXPECT_TRUE(retrieved.export_on_finish);
}

TEST_F(ExporterIntegrationTest, AutoExportWhenBatchSizeReached) {
    tracer.set_exporter(mock_exporter);

    trace_export_settings settings;
    settings.batch_size = 5;
    settings.export_on_finish = true;
    tracer.configure_export(settings);

    // Create and finish enough spans to trigger export
    for (int i = 0; i < 5; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    // Should have triggered one export
    EXPECT_EQ(mock_exporter->export_count.load(), 1);
    EXPECT_EQ(mock_exporter->exported_spans.size(), 5);
}

TEST_F(ExporterIntegrationTest, ManualFlush) {
    tracer.set_exporter(mock_exporter);

    trace_export_settings settings;
    settings.batch_size = 100;  // Large batch size to prevent auto-export
    settings.export_on_finish = true;
    tracer.configure_export(settings);

    // Create a few spans (less than batch size)
    for (int i = 0; i < 3; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    // No auto-export should have happened
    EXPECT_EQ(mock_exporter->export_count.load(), 0);

    // Manual flush
    auto flush_result = tracer.flush();
    ASSERT_TRUE(flush_result.is_ok());

    // Now spans should be exported
    EXPECT_EQ(mock_exporter->export_count.load(), 1);
    EXPECT_EQ(mock_exporter->exported_spans.size(), 3);
}

TEST_F(ExporterIntegrationTest, FlushWithNoExporter) {
    // No exporter set
    EXPECT_EQ(tracer.get_exporter(), nullptr);

    // Create and finish some spans
    for (int i = 0; i < 3; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    // Flush should succeed (just clears the buffer)
    auto flush_result = tracer.flush();
    EXPECT_TRUE(flush_result.is_ok());
}

TEST_F(ExporterIntegrationTest, ExportFailureRetainsSpans) {
    mock_exporter->should_fail = true;
    tracer.set_exporter(mock_exporter);

    trace_export_settings settings;
    settings.batch_size = 100;
    settings.max_queue_size = 200;
    tracer.configure_export(settings);

    // Create some spans
    for (int i = 0; i < 3; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    // Flush should fail
    auto flush_result = tracer.flush();
    EXPECT_TRUE(flush_result.is_err());

    // Spans should still be in queue (we can verify via stats)
    auto stats = tracer.get_export_stats();
    EXPECT_EQ(stats["pending_spans"], 3);

    // Now fix the exporter and try again
    mock_exporter->should_fail = false;
    flush_result = tracer.flush();
    EXPECT_TRUE(flush_result.is_ok());

    // Now spans should be exported
    EXPECT_EQ(mock_exporter->exported_spans.size(), 3);
}

TEST_F(ExporterIntegrationTest, ExportStats) {
    tracer.set_exporter(mock_exporter);

    trace_export_settings settings;
    settings.batch_size = 5;
    tracer.configure_export(settings);

    // Create and finish spans
    for (int i = 0; i < 10; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    auto stats = tracer.get_export_stats();
    EXPECT_EQ(stats["exported_spans"], 10);
    EXPECT_EQ(stats["failed_exports"], 0);
    EXPECT_EQ(stats["dropped_spans"], 0);
}

TEST_F(ExporterIntegrationTest, QueueSizeLimitEnforced) {
    tracer.set_exporter(mock_exporter);
    mock_exporter->should_fail = true;  // Make exports fail to fill queue

    trace_export_settings settings;
    settings.batch_size = 100;  // Large batch size
    settings.max_queue_size = 5;  // Small queue
    settings.export_on_finish = false;  // Disable auto-export
    tracer.configure_export(settings);

    // Create more spans than queue can hold
    for (int i = 0; i < 10; ++i) {
        auto span_result = tracer.start_span("operation_" + std::to_string(i));
        ASSERT_TRUE(span_result.is_ok());
        tracer.finish_span(span_result.value());
    }

    // Stats should show dropped spans
    auto stats = tracer.get_export_stats();
    EXPECT_GT(stats["dropped_spans"], 0);
    EXPECT_LE(stats["pending_spans"], 5);
}

TEST_F(ExporterIntegrationTest, ExportedSpansContainCorrectData) {
    tracer.set_exporter(mock_exporter);

    trace_export_settings settings;
    settings.batch_size = 1;  // Export immediately
    tracer.configure_export(settings);

    auto span_result = tracer.start_span("test_operation", "test_service");
    ASSERT_TRUE(span_result.is_ok());
    auto span = span_result.value();
    span->tags["custom_tag"] = "custom_value";

    tracer.finish_span(span);

    ASSERT_EQ(mock_exporter->exported_spans.size(), 1);
    const auto& exported = mock_exporter->exported_spans[0];

    EXPECT_EQ(exported.operation_name, "test_operation");
    EXPECT_EQ(exported.service_name, "test_service");
    EXPECT_EQ(exported.trace_id, span->trace_id);
    EXPECT_EQ(exported.span_id, span->span_id);
    auto tag_it = exported.tags.find("custom_tag");
    ASSERT_NE(tag_it, exported.tags.end());
    EXPECT_EQ(tag_it->second, "custom_value");
    EXPECT_TRUE(exported.is_finished());
}

TEST_F(ExporterIntegrationTest, FinishSpanAndFlushUnlockBeforeExportIO) {
    class BlockingMockExporter : public trace_exporter_interface {
    public:
        std::atomic<bool> in_export{false};
        std::promise<void> allow_return;
        std::shared_future<void> gate{allow_return.get_future().share()};
        std::mutex vec_mutex;
        std::vector<trace_span> exported;

        kcenon::common::VoidResult export_spans(const std::vector<trace_span>& spans) override {
            in_export.store(true, std::memory_order_release);
            gate.wait_for(std::chrono::seconds(5));
            std::lock_guard<std::mutex> lock(vec_mutex);
            exported.insert(exported.end(), spans.begin(), spans.end());
            return kcenon::common::ok();
        }
        kcenon::common::VoidResult flush() override { return kcenon::common::ok(); }
        kcenon::common::VoidResult shutdown() override { return kcenon::common::ok(); }
        std::unordered_map<std::string, std::size_t> get_stats() const override { return {}; }
    };

    auto blocking_exporter = std::make_shared<BlockingMockExporter>();
    tracer.set_exporter(blocking_exporter);

    trace_export_settings settings;
    settings.batch_size = 1;
    settings.export_on_finish = true;
    tracer.configure_export(settings);

    std::thread exporter_thread([this]() {
        auto s = tracer.start_span("slow_export_op");
        ASSERT_TRUE(s.is_ok());
        tracer.finish_span(s.value());
    });

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!blocking_exporter->in_export.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    ASSERT_TRUE(blocking_exporter->in_export.load(std::memory_order_acquire));

    // While export_spans() I/O is blocked, get_export_stats() and another finish_span()
    // with export_on_finish disabled must complete immediately without blocking on export_mutex_.
    trace_export_settings queued_settings = settings;
    queued_settings.export_on_finish = false;
    tracer.configure_export(queued_settings);

    auto fast_span = tracer.start_span("non_blocking_op");
    ASSERT_TRUE(fast_span.is_ok());
    EXPECT_TRUE(tracer.finish_span(fast_span.value()).is_ok());

    auto stats = tracer.get_export_stats();
    EXPECT_EQ(stats["pending_spans"], 1u);

    blocking_exporter->allow_return.set_value();
    exporter_thread.join();

    EXPECT_TRUE(tracer.flush().is_ok());
    EXPECT_EQ(blocking_exporter->exported.size(), 2u);
}

TEST_F(ExporterIntegrationTest, ConcurrentFinishFlushAndGetExportStats) {
    class ThreadSafeMockExporter : public trace_exporter_interface {
    public:
        std::atomic<std::size_t> total{0};
        kcenon::common::VoidResult export_spans(const std::vector<trace_span>& spans) override {
            total.fetch_add(spans.size(), std::memory_order_relaxed);
            return kcenon::common::ok();
        }
        kcenon::common::VoidResult flush() override { return kcenon::common::ok(); }
        kcenon::common::VoidResult shutdown() override { return kcenon::common::ok(); }
        std::unordered_map<std::string, std::size_t> get_stats() const override { return {}; }
    };

    auto ts_exporter = std::make_shared<ThreadSafeMockExporter>();
    tracer.set_exporter(ts_exporter);

    trace_export_settings settings;
    settings.batch_size = 8;
    settings.max_queue_size = 1024;
    settings.export_on_finish = true;
    tracer.configure_export(settings);

    constexpr int num_threads = 4;
    constexpr int spans_per_thread = 100;
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([this]() {
            thread_context::create();
            for (int i = 0; i < spans_per_thread; ++i) {
                auto span_res = tracer.start_span("concurrent_span");
                ASSERT_TRUE(span_res.is_ok());
                const auto& sp = span_res.value();
                EXPECT_EQ(sp->span_id.size(), 16u);
                EXPECT_EQ(sp->trace_id.size(), 32u);
                EXPECT_TRUE(tracer.finish_span(sp).is_ok());
                if (i % 15 == 0) {
                    (void)tracer.get_export_stats();
                    (void)tracer.flush();
                }
            }
            thread_context::clear();
        });
    }

    for (auto& th : threads) {
        th.join();
    }

    EXPECT_TRUE(tracer.flush().is_ok());
    auto final_stats = tracer.get_export_stats();
    EXPECT_EQ(final_stats["pending_spans"], 0u);
    EXPECT_EQ(final_stats["exported_spans"], static_cast<std::size_t>(num_threads * spans_per_thread));
    EXPECT_EQ(ts_exporter->total.load(), static_cast<std::size_t>(num_threads * spans_per_thread));
}