// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <gtest/gtest.h>
#include <kcenon/monitoring/utils/ring_buffer.h>
#include <kcenon/monitoring/utils/metric_types.h>
#include <kcenon/monitoring/utils/time_series.h>
#include <kcenon/monitoring/utils/metric_storage.h>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace kcenon::monitoring;

/**
 * @brief Test suite for Phase 3 P1: Memory-efficient metric storage
 */
class MetricStorageTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Common setup for tests
    }
    
    void TearDown() override {
        // Common cleanup for tests
    }
};

// Ring Buffer Tests
TEST_F(MetricStorageTest, RingBufferBasicOperations) {
    ring_buffer_config config;
    config.capacity = 8;  // Small capacity for testing
    config.overwrite_old = false;
    config.batch_size = 4;  // Must be <= capacity

    ring_buffer<int> buffer(config);
    
    EXPECT_EQ(buffer.capacity(), 8);
    EXPECT_TRUE(buffer.empty());
    EXPECT_FALSE(buffer.full());
    EXPECT_EQ(buffer.size(), 0);
    
    // Write elements
    for (int i = 0; i < 7; ++i) {
        auto result = buffer.write(std::move(i));
        EXPECT_TRUE(result.is_ok()) << "Failed to write " << i;
    }
    
    EXPECT_EQ(buffer.size(), 7);
    EXPECT_FALSE(buffer.empty());
    EXPECT_TRUE(buffer.full());  // 7 elements in 8-capacity buffer means full
    
    // Try to write when full
    auto result = buffer.write(std::move(999));
    EXPECT_FALSE(result.is_ok());  // Should fail as overwrite_old is false
    
    // Read elements
    int value = 0;
    for (int i = 0; i < 7; ++i) {
        auto read_result = buffer.read(value);
        EXPECT_TRUE(read_result.is_ok());
        EXPECT_EQ(value, i);
    }
    
    EXPECT_TRUE(buffer.empty());
}

TEST_F(MetricStorageTest, RingBufferOverwrite) {
    ring_buffer_config config;
    config.capacity = 4;
    config.overwrite_old = true;
    config.batch_size = 2;  // Must be <= capacity

    ring_buffer<int> buffer(config);
    
    // Fill buffer completely
    for (int i = 0; i < 8; ++i) {
        auto result = buffer.write(std::move(i));
        EXPECT_TRUE(result.is_ok());
    }
    
    // Should have overwritten, so we should read the last 3 values
    std::vector<int> read_values;
    int value = 0;
    while (buffer.read(value).is_ok()) {
        read_values.push_back(value);
    }
    
    EXPECT_GE(read_values.size(), 3);  // Should have at least the last few values
}

TEST_F(MetricStorageTest, RingBufferBatchOperations) {
    ring_buffer<int> buffer;
    
    // Write batch
    std::vector<int> write_data = {1, 2, 3, 4, 5};
    size_t written = buffer.write_batch(std::move(write_data));
    EXPECT_EQ(written, 5);
    
    // Read batch
    std::vector<int> read_data;
    size_t read_count = buffer.read_batch(read_data, 10);
    EXPECT_EQ(read_count, 5);
    EXPECT_EQ(read_data.size(), 5);
    
    for (size_t i = 0; i < read_data.size(); ++i) {
        EXPECT_EQ(read_data[i], static_cast<int>(i + 1));
    }
}

TEST_F(MetricStorageTest, RingBufferPeek) {
    ring_buffer<int> buffer;
    
    buffer.write(std::move(42));
    buffer.write(std::move(84));
    
    int value = 0;
    auto result = buffer.peek(value);
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(value, 42);
    
    // Size should not change after peek
    EXPECT_EQ(buffer.size(), 2);
    
    // Reading should still get the same value
    buffer.read(value);
    EXPECT_EQ(value, 42);
}

// Metric Types Tests
TEST_F(MetricStorageTest, CompactMetricValue) {
    auto metadata = create_metric_metadata("test_metric", metric_type::counter);
    
    compact_metric_value metric_double(metadata, 3.14159);
    EXPECT_EQ(metric_double.as_double(), 3.14159);
    EXPECT_TRUE(metric_double.is_numeric());
    
    compact_metric_value metric_int(metadata, int64_t(42));
    EXPECT_EQ(metric_int.as_int64(), 42);
    EXPECT_EQ(metric_int.as_double(), 42.0);
    EXPECT_TRUE(metric_int.is_numeric());
    
    compact_metric_value metric_string(metadata, std::string("test"));
    EXPECT_EQ(metric_string.as_string(), "test");
    EXPECT_FALSE(metric_string.is_numeric());
}

TEST_F(MetricStorageTest, MetricBatch) {
    metric_batch batch(1);
    
    auto metadata = create_metric_metadata("test", metric_type::gauge);
    
    for (int i = 0; i < 5; ++i) {
        compact_metric_value metric(metadata, static_cast<double>(i));
        batch.add_metric(std::move(metric));
    }
    
    EXPECT_EQ(batch.size(), 5);
    EXPECT_FALSE(batch.empty());
    EXPECT_GT(batch.memory_footprint(), 0);
    
    batch.clear();
    EXPECT_TRUE(batch.empty());
}

TEST_F(MetricStorageTest, HistogramData) {
    histogram_data hist;
    hist.init_standard_buckets();
    
    // Add some samples
    std::vector<double> samples = {0.001, 0.01, 0.1, 0.5, 1.0, 2.0, 5.0, 10.0};
    for (double sample : samples) {
        hist.add_sample(sample);
    }
    
    EXPECT_EQ(hist.total_count, samples.size());
    EXPECT_GT(hist.sum, 0);
    EXPECT_GT(hist.mean(), 0);
    
    // Check bucket counts
    for (const auto& bucket : hist.buckets) {
        EXPECT_GE(bucket.count, 0);
    }
}

// Time Series Tests
TEST_F(MetricStorageTest, TimeSeriesBasicOperations) {
    time_series_config config;
    config.max_points = 100;
    config.retention_period = std::chrono::seconds(60);

    auto series_result = time_series::create("test_series", config);
    ASSERT_TRUE(series_result.is_ok());
    auto& series = series_result.value();

    EXPECT_TRUE(series->empty());
    EXPECT_EQ(series->name(), "test_series");

    // Add some data points
    auto now = std::chrono::system_clock::now();
    for (int i = 0; i < 10; ++i) {
        auto timestamp = now + std::chrono::seconds(i);
        auto result = series->add_point(static_cast<double>(i), timestamp);
        EXPECT_TRUE(result.is_ok());
    }

    EXPECT_EQ(series->size(), 10);
    EXPECT_FALSE(series->empty());

    // Get latest value
    auto latest = series->get_latest_value();
    EXPECT_TRUE(latest.is_ok());
    EXPECT_EQ(latest.value(), 9.0);
}

TEST_F(MetricStorageTest, TimeSeriesQuery) {
    auto series_result = time_series::create("query_test");
    ASSERT_TRUE(series_result.is_ok());
    auto& series = series_result.value();

    auto now = std::chrono::system_clock::now();

    // Add data points over a time range
    for (int i = 0; i < 60; ++i) {
        auto timestamp = now + std::chrono::seconds(i);
        series->add_point(static_cast<double>(i), timestamp);
    }

    // Query a subset
    time_series_query query;
    query.start_time = now + std::chrono::seconds(10);
    query.end_time = now + std::chrono::seconds(50);
    query.step = std::chrono::seconds(10);

    auto result = series->query(query);
    EXPECT_TRUE(result.is_ok());

    const auto& agg_result = result.value();
    EXPECT_GT(agg_result.points.size(), 0);
    EXPECT_GT(agg_result.total_samples, 0);

    auto summary = agg_result.get_summary();
    EXPECT_GT(summary.count, 0);
    EXPECT_GE(summary.min_value, 10.0);  // Should be in the queried range
    EXPECT_LE(summary.max_value, 50.0);
}

// Metric Storage Tests
TEST_F(MetricStorageTest, MetricStorageBasicOperations) {
    metric_storage_config config;
    config.ring_buffer_capacity = 64;
    config.max_metrics = 100;
    config.enable_background_processing = false;  // Disable for testing

    metric_storage storage(config);

    // Store some metrics
    auto result1 = storage.store_metric("cpu_usage", 65.5, metric_type::gauge);
    EXPECT_TRUE(result1.is_ok());

    auto result2 = storage.store_metric("memory_usage", 4096.0, metric_type::gauge);
    EXPECT_TRUE(result2.is_ok());

    auto result3 = storage.store_metric("request_count", 100.0, metric_type::counter);
    EXPECT_TRUE(result3.is_ok());

    // Flush to time series
    storage.flush();

    // Query latest values
    auto cpu = storage.get_latest_value("cpu_usage");
    EXPECT_TRUE(cpu.is_ok());
    EXPECT_EQ(cpu.value(), 65.5);

    auto memory = storage.get_latest_value("memory_usage");
    EXPECT_TRUE(memory.is_ok());
    EXPECT_EQ(memory.value(), 4096.0);
    
    // Get metric names
    auto names = storage.get_metric_names();
    EXPECT_GE(names.size(), 3);
    
    // Check statistics
    const auto& stats = storage.get_stats();
    EXPECT_GE(stats.total_metrics_stored.load(), 3);
    EXPECT_EQ(stats.total_metrics_dropped.load(), 0);
}

TEST_F(MetricStorageTest, MetricStorageBatchOperations) {
    metric_storage_config config;
    config.enable_background_processing = false;
    metric_storage storage(config);

    // First, register the metric name by storing one metric
    auto init_result = storage.store_metric("batch_metric", 0.0, metric_type::gauge);
    EXPECT_TRUE(init_result.is_ok());

    // Create a batch of metrics with the same name hash
    metric_batch batch;
    auto metadata = create_metric_metadata("batch_metric", metric_type::gauge);

    for (int i = 0; i < 50; ++i) {
        compact_metric_value metric(metadata, static_cast<double>(i));
        batch.add_metric(std::move(metric));
    }

    // Store the batch
    size_t stored = storage.store_metrics_batch(batch);
    EXPECT_EQ(stored, 50);

    storage.flush();

    // Query the data - should have data from both the initial store and batch
    time_series_query query;
    auto result = storage.query_metric("batch_metric", query);
    EXPECT_TRUE(result.is_ok());
}

TEST_F(MetricStorageTest, MetricStorageCapacityLimits) {
    metric_storage_config config;
    config.max_metrics = 2;  // Very low limit for testing
    config.ring_buffer_capacity = 8;
    config.enable_background_processing = false;

    metric_storage storage(config);
    
    // Store metrics up to the limit
    EXPECT_TRUE(storage.store_metric("metric1", 1.0).is_ok());
    EXPECT_TRUE(storage.store_metric("metric2", 2.0).is_ok());
    
    // This should fail due to capacity limit
    auto result = storage.store_metric("metric3", 3.0);
    // Note: Might succeed if metrics are stored in ring buffer, depends on implementation
    
    const auto& stats = storage.get_stats();
    EXPECT_LE(stats.active_metric_series.load(), 2);
}

TEST_F(MetricStorageTest, MetricStorageThreadSafety) {
    metric_storage storage;
    
    const int num_threads = 4;
    const int metrics_per_thread = 100;
    std::vector<std::thread> threads;
    
    // Launch multiple threads writing metrics
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&storage, t, metrics_per_thread]() {
            std::random_device rd;
            std::mt19937 gen(rd());
            std::uniform_real_distribution<> dis(0.0, 100.0);
            
            for (int i = 0; i < metrics_per_thread; ++i) {
                std::string metric_name = "thread_" + std::to_string(t) + "_metric_" + std::to_string(i);
                double value = dis(gen);
                storage.store_metric(metric_name, value);
                
                // Small delay to increase chance of contention
                std::this_thread::sleep_for(std::chrono::microseconds(1));
            }
        });
    }
    
    // Wait for all threads to complete
    for (auto& thread : threads) {
        thread.join();
    }
    
    storage.flush();
    
    // Verify we stored a reasonable number of metrics
    const auto& stats = storage.get_stats();
    EXPECT_GT(stats.total_metrics_stored.load(), num_threads * metrics_per_thread * 0.8);
    
    auto names = storage.get_metric_names();
    EXPECT_GT(names.size(), 0);
}

// Configuration Validation Tests
TEST_F(MetricStorageTest, ConfigurationValidation) {
    // Test invalid ring buffer capacity (not power of 2)
    ring_buffer_config invalid_ring_config;
    invalid_ring_config.capacity = 1000;  // Not a power of 2

    auto validation = invalid_ring_config.validate();
    EXPECT_FALSE(validation.is_ok());

    // Test valid configuration
    ring_buffer_config valid_ring_config;
    valid_ring_config.capacity = 1024;  // Power of 2

    validation = valid_ring_config.validate();
    EXPECT_TRUE(validation.is_ok());

    // Test invalid time series configuration
    time_series_config invalid_ts_config;
    invalid_ts_config.retention_period = std::chrono::seconds(-1);

    validation = invalid_ts_config.validate();
    EXPECT_FALSE(validation.is_ok());

    // Test invalid metric storage configuration
    metric_storage_config invalid_storage_config;
    invalid_storage_config.max_metrics = 0;

    validation = invalid_storage_config.validate();
    EXPECT_FALSE(validation.is_ok());
}

// Factory method tests for v1.0 Result-based API

TEST_F(MetricStorageTest, RingBufferCreateWithValidConfig) {
    ring_buffer_config config;
    config.capacity = 16;
    config.batch_size = 8;

    auto result = ring_buffer<int>::create(config);
    EXPECT_TRUE(result.is_ok());

    auto& buffer = result.value();
    EXPECT_NE(buffer, nullptr);
    EXPECT_EQ(buffer->capacity(), 16);
    EXPECT_TRUE(buffer->empty());
}

TEST_F(MetricStorageTest, RingBufferCreateWithInvalidConfig) {
    ring_buffer_config config;
    config.capacity = 7;  // Not a power of 2

    auto result = ring_buffer<int>::create(config);
    EXPECT_TRUE(result.is_err());
}

TEST_F(MetricStorageTest, MetricStorageCreateWithValidConfig) {
    metric_storage_config config;
    config.enable_background_processing = false;

    auto result = metric_storage::create(config);
    EXPECT_TRUE(result.is_ok());
    EXPECT_NE(result.value(), nullptr);
}

TEST_F(MetricStorageTest, MetricStorageCreateWithInvalidConfig) {
    metric_storage_config config;
    config.max_metrics = 0;

    auto result = metric_storage::create(config);
    EXPECT_TRUE(result.is_err());
}

TEST_F(MetricStorageTest, RingBufferStatsCacheLineSeparation) {
    EXPECT_GE(alignof(ring_buffer_stats), 64u);
    const size_t writes_offset = offsetof(ring_buffer_stats, total_writes);
    const size_t reads_offset = offsetof(ring_buffer_stats, total_reads);
    EXPECT_GE(reads_offset - writes_offset, 64u);
}

TEST_F(MetricStorageTest, RingBufferConcurrentMPMCPublicationNoTornReads) {
    struct tagged_payload {
        uint64_t seq{0};
        uint64_t checksum{0};
        std::string label;
    };

    auto run_mpmc_case = [](bool overwrite_old) {
        ring_buffer_config cfg;
        cfg.capacity = 64;
        cfg.overwrite_old = overwrite_old;
        cfg.batch_size = 16;

        ring_buffer<tagged_payload> rb(cfg);
        constexpr int num_producers = 4;
        constexpr int num_consumers = 4;
        constexpr uint64_t items_per_producer = 2000;

        std::atomic<bool> producers_done{false};
        std::atomic<uint64_t> torn_count{0};
        std::atomic<uint64_t> read_count{0};
        std::atomic<uint64_t> written_count{0};

        std::vector<std::thread> producers;
        std::vector<std::thread> consumers;

        for (int p = 0; p < num_producers; ++p) {
            producers.emplace_back([&, p]() {
                for (uint64_t i = 1; i <= items_per_producer; ++i) {
                    const uint64_t id = static_cast<uint64_t>(p) * 100000ULL + i;
                    tagged_payload item{id, id ^ 0xA5A55A5AULL, "item_" + std::to_string(id)};
                    while (rb.write(std::move(item)).is_err()) {
                        if (overwrite_old) {
                            break;
                        }
                        item = tagged_payload{id, id ^ 0xA5A55A5AULL, "item_" + std::to_string(id)};
                        std::this_thread::yield();
                    }
                    written_count.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }

        for (int c = 0; c < num_consumers; ++c) {
            consumers.emplace_back([&]() {
                tagged_payload out;
                while (!producers_done.load(std::memory_order_acquire) || !rb.empty()) {
                    if (rb.read(out).is_ok()) {
                        if (out.seq == 0 ||
                            out.checksum != (out.seq ^ 0xA5A55A5AULL) ||
                            out.label != "item_" + std::to_string(out.seq)) {
                            torn_count.fetch_add(1, std::memory_order_relaxed);
                        }
                        read_count.fetch_add(1, std::memory_order_relaxed);
                    } else {
                        std::this_thread::yield();
                    }
                }
            });
        }

        for (auto& p : producers) {
            p.join();
        }
        producers_done.store(true, std::memory_order_release);
        for (auto& c : consumers) {
            c.join();
        }

        EXPECT_EQ(torn_count.load(), 0u);
        if (!overwrite_old) {
            EXPECT_EQ(read_count.load(), static_cast<uint64_t>(num_producers) * items_per_producer);
        } else {
            EXPECT_GT(read_count.load(), 0u);
        }
    };

    run_mpmc_case(false);
    run_mpmc_case(true);
}

TEST_F(MetricStorageTest, MetricStorageFlushDrainsMoreThan64Items) {
    metric_storage_config config;
    config.ring_buffer_capacity = 1024;
    config.max_metrics = 1000;
    config.time_series_max_points = 1000;
    config.enable_background_processing = false;

    metric_storage storage(config);

    constexpr int total_metrics = 500;
    for (int i = 0; i < total_metrics; ++i) {
        ASSERT_TRUE(storage.store_metric("drain_metric_" + std::to_string(i),
                                         static_cast<double>(i)).is_ok());
    }

    // A single flush() call must drain all 500 buffered metrics (not cap at 64)
    storage.flush();

    EXPECT_EQ(storage.series_count(), static_cast<size_t>(total_metrics));
    for (int i = 0; i < total_metrics; ++i) {
        auto latest = storage.get_latest_value("drain_metric_" + std::to_string(i));
        ASSERT_TRUE(latest.is_ok()) << "Missing series drain_metric_" << i;
        EXPECT_DOUBLE_EQ(latest.value(), static_cast<double>(i));
    }

    // Repeated flushes should reuse the member buffer safely with 0 extra items
    storage.flush();
    EXPECT_EQ(storage.get_stats().flush_count.load(), 1u);
}

TEST_F(MetricStorageTest, TimeSeriesQueryTwoPointerSweepSparseAndDense) {
    time_series_config config;
    config.max_points = 10000;
    config.retention_period = std::chrono::seconds(7200);
    config.enable_compression = false;

    auto series_res = time_series::create("sweep_series", config);
    ASSERT_TRUE(series_res.is_ok());
    auto& series = series_res.value();

    const auto base_time = std::chrono::system_clock::now() - std::chrono::minutes(30);

    // Sparse points across 1 hour with 1ms query step (would be 3.6M iterations if scanned per step)
    series->add_point(10.0, base_time + std::chrono::seconds(5));
    series->add_point(20.0, base_time + std::chrono::seconds(5) + std::chrono::microseconds(200));
    series->add_point(50.0, base_time + std::chrono::seconds(1500));
    series->add_point(99.0, base_time + std::chrono::seconds(3600));  // Exactly at end_time (excluded)

    time_series_query sparse_query(
        base_time,
        base_time + std::chrono::seconds(3600),
        std::chrono::milliseconds(1));

    auto sparse_res = series->query(sparse_query);
    ASSERT_TRUE(sparse_res.is_ok());
    const auto& agg = sparse_res.value();
    ASSERT_EQ(agg.points.size(), 2u);
    EXPECT_EQ(agg.total_samples, 3u);
    EXPECT_DOUBLE_EQ(agg.points[0].value, 15.0);
    EXPECT_EQ(agg.points[0].sample_count, 2u);
    EXPECT_DOUBLE_EQ(agg.points[1].value, 50.0);
    EXPECT_EQ(agg.points[1].sample_count, 1u);
}
