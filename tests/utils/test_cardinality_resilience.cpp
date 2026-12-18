// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, kcenon
// See the LICENSE file in the project root for full license information.

#include <gtest/gtest.h>
#include <kcenon/monitoring/utils/metric_storage.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace kcenon::monitoring;

namespace {

class CardinalityResilienceTest : public ::testing::Test {};

TEST_F(CardinalityResilienceTest, HighCardinalityStormEnforcesSeriesCap) {
    metric_storage_config config;
    config.ring_buffer_capacity = 256;
    config.max_metrics = 128;
    config.time_series_max_points = 32;
    config.enable_background_processing = false;

    auto storage_res = metric_storage::create(config);
    ASSERT_TRUE(storage_res.is_ok());
    auto& storage = *storage_res.value();

    constexpr size_t total_unique = 10000;
    size_t accepted = 0;
    size_t rejected = 0;

    for (size_t i = 0; i < total_unique; ++i) {
        std::string name = "storm_metric_label_" + std::to_string(i);
        auto res = storage.store_metric(name, static_cast<double>(i));
        if (res.is_ok()) {
            ++accepted;
        } else {
            ++rejected;
        }
        if ((i + 1) % 200 == 0) {
            storage.flush();
        }
    }
    storage.flush();

    EXPECT_LE(storage.series_count(), config.max_metrics);
    EXPECT_LE(accepted, config.max_metrics);
    EXPECT_GE(rejected, total_unique - config.max_metrics);
    EXPECT_GE(storage.get_stats().total_metrics_dropped.load(),
              total_unique - config.max_metrics);

    const size_t footprint_after_first = storage.memory_footprint();

    // Repeat another high-cardinality storm and verify memory footprint stays bounded.
    for (size_t i = total_unique; i < total_unique * 2; ++i) {
        (void)storage.store_metric("storm_metric_wave2_" + std::to_string(i), 1.0);
    }
    storage.flush();

    EXPECT_LE(storage.series_count(), config.max_metrics);
    EXPECT_EQ(storage.memory_footprint(), footprint_after_first);
}

TEST_F(CardinalityResilienceTest, KnownMetricsSurviveHighCardinalityStorm) {
    metric_storage_config config;
    config.ring_buffer_capacity = 128;
    config.max_metrics = 64;
    config.time_series_max_points = 64;
    config.enable_background_processing = false;

    auto storage_res = metric_storage::create(config);
    ASSERT_TRUE(storage_res.is_ok());
    auto& storage = *storage_res.value();

    constexpr size_t known_count = 16;
    for (size_t i = 0; i < known_count; ++i) {
        ASSERT_TRUE(storage.store_metric("known_metric_" + std::to_string(i), 1.0).is_ok());
    }
    storage.flush();

    // Fill remaining cardinality slots and then flood with 5,000 unique labels.
    for (size_t i = 0; i < 5000; ++i) {
        (void)storage.store_metric("attacker_label_" + std::to_string(i), 99.0);
    }

    // Update all known metrics after the storm; none should be evicted or rejected.
    for (size_t i = 0; i < known_count; ++i) {
        auto res = storage.store_metric("known_metric_" + std::to_string(i),
                                        1000.0 + static_cast<double>(i));
        EXPECT_TRUE(res.is_ok()) << "Known metric " << i << " was rejected";
    }
    storage.flush();

    EXPECT_LE(storage.series_count(), config.max_metrics);
    for (size_t i = 0; i < known_count; ++i) {
        auto latest = storage.get_latest_value("known_metric_" + std::to_string(i));
        ASSERT_TRUE(latest.is_ok()) << "Known metric " << i << " missing after storm";
        EXPECT_DOUBLE_EQ(latest.value(), 1000.0 + static_cast<double>(i));
    }
}

TEST_F(CardinalityResilienceTest, ConcurrentHighCardinalityStormIsThreadSafe) {
    metric_storage_config config;
    config.ring_buffer_capacity = 512;
    config.max_metrics = 128;
    config.time_series_max_points = 32;
    config.enable_background_processing = true;
    config.flush_interval = std::chrono::milliseconds(5);

    auto storage_res = metric_storage::create(config);
    ASSERT_TRUE(storage_res.is_ok());
    auto& storage = *storage_res.value();

    constexpr int num_threads = 4;
    constexpr int iterations = 1500;
    std::atomic<size_t> rejected_total{0};
    std::vector<std::thread> workers;
    workers.reserve(num_threads);

    for (int t = 0; t < num_threads; ++t) {
        workers.emplace_back([&, t]() {
            for (int i = 0; i < iterations; ++i) {
                std::string name = "t" + std::to_string(t) + "_label_" + std::to_string(i);
                if (storage.store_metric(name, static_cast<double>(i)).is_err()) {
                    rejected_total.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }

    for (auto& w : workers) {
        w.join();
    }
    storage.flush();

    EXPECT_LE(storage.series_count(), config.max_metrics);
    EXPECT_GT(rejected_total.load(), 0u);
    EXPECT_GE(storage.get_stats().total_metrics_dropped.load(), rejected_total.load());
}

TEST_F(CardinalityResilienceTest, BatchPathDropsUnregisteredMetricsAndPreservesKnownSeries) {
    metric_storage_config config;
    config.ring_buffer_capacity = 32;
    config.max_metrics = 4;
    config.time_series_max_points = 16;
    config.enable_background_processing = false;

    auto storage_res = metric_storage::create(config);
    ASSERT_TRUE(storage_res.is_ok());
    auto& storage = *storage_res.value();

    // Register one known metric
    ASSERT_TRUE(storage.store_metric("known_batch_metric", 1.0).is_ok());
    storage.flush();

    // Build a batch mixing known and many unregistered high-cardinality hashes
    metric_batch batch;
    batch.metrics.emplace_back(create_metric_metadata("known_batch_metric", metric_type::gauge), 42.0);
    for (size_t i = 0; i < 64; ++i) {
        batch.metrics.emplace_back(
            create_metric_metadata("unregistered_flood_" + std::to_string(i), metric_type::gauge),
            static_cast<double>(i));
    }

    const size_t stored = storage.store_metrics_batch(batch);
    EXPECT_EQ(stored, 1u);
    EXPECT_GE(storage.get_stats().total_metrics_dropped.load(), 64u);

    storage.flush();
    EXPECT_EQ(storage.series_count(), 1u);
    auto latest = storage.get_latest_value("known_batch_metric");
    ASSERT_TRUE(latest.is_ok());
    EXPECT_DOUBLE_EQ(latest.value(), 42.0);
}

}  // namespace
