// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file central_collector.cpp
 * @brief Central collector implementation for aggregating metrics
 */

#include <kcenon/monitoring/core/central_collector.h>
#include <algorithm>
#include <array>
#include <limits>
#include <mutex>
#include <vector>

namespace kcenon { namespace monitoring {

namespace {

struct batch_aggregate {
    std::string_view operation_name;
    std::size_t hash{0};
    std::uint64_t total_calls{0};
    std::uint64_t error_count{0};
    std::int64_t total_duration_ns{0};
    std::int64_t min_duration_ns{(std::numeric_limits<std::int64_t>::max)()};
    std::int64_t max_duration_ns{(std::numeric_limits<std::int64_t>::lowest)()};

    void accumulate(const metric_sample& sample) noexcept {
        ++total_calls;
        if (!sample.success) {
            ++error_count;
        }
        const auto duration_ns = sample.duration.count();
        total_duration_ns += duration_ns;
        min_duration_ns = (std::min)(min_duration_ns, duration_ns);
        max_duration_ns = (std::max)(max_duration_ns, duration_ns);
    }
};

void apply_aggregate(performance_profile& p, const batch_aggregate& agg) noexcept {
    p.total_calls += agg.total_calls;
    p.error_count += agg.error_count;
    p.total_duration_ns += agg.total_duration_ns;
    p.min_duration_ns = (std::min)(p.min_duration_ns, agg.min_duration_ns);
    p.max_duration_ns = (std::max)(p.max_duration_ns, agg.max_duration_ns);
    if (p.total_calls > 0) {
        p.avg_duration_ns = p.total_duration_ns / static_cast<std::int64_t>(p.total_calls);
    }
}

}  // namespace

central_collector::central_collector(size_t max_profiles)
    : max_profiles_(max_profiles) {
}

void central_collector::receive_batch(const std::vector<metric_sample>& samples) {
    receive_batch(samples.data(), samples.size());
}

void central_collector::receive_batch(const metric_sample* samples, size_t count) {
    if (!samples || count == 0) {
        return;
    }

    batches_received_.fetch_add(1, std::memory_order_relaxed);
    total_samples_.fetch_add(count, std::memory_order_relaxed);

    if (count == 1) {
        process_sample(samples[0]);
        return;
    }

    static constexpr size_t kInlineAggs = 32;
    static constexpr size_t kInlineHashSlots = 64;  // Must be power of 2 >= 2 * kInlineAggs
    std::array<batch_aggregate, kInlineAggs> inline_aggs{};
    std::array<int16_t, kInlineHashSlots> inline_table{};
    inline_table.fill(-1);
    size_t inline_count = 0;

    std::vector<batch_aggregate> overflow_aggs;
    std::vector<int32_t> overflow_table;
    size_t overflow_mask = 0;
    bool using_overflow = false;

    const std::hash<std::string_view> hasher;
    std::string_view last_op;
    size_t last_idx = 0;
    bool has_last = false;

    auto spill_to_overflow = [&]() {
        using_overflow = true;
        // Power-of-2 capacity >= 2 * count for <= 50% load factor
        size_t table_cap = 128;
        const size_t min_cap = (std::max)(count * 2, size_t(128));
        while (table_cap < min_cap) {
            table_cap <<= 1;
        }
        overflow_mask = table_cap - 1;
        overflow_table.assign(table_cap, -1);
        overflow_aggs.reserve((std::min)(count, size_t(512)));
        for (size_t j = 0; j < inline_count; ++j) {
            overflow_aggs.push_back(inline_aggs[j]);
            size_t slot = inline_aggs[j].hash & overflow_mask;
            while (overflow_table[slot] != -1) {
                slot = (slot + 1) & overflow_mask;
            }
            overflow_table[slot] = static_cast<int32_t>(j);
        }
    };

    for (size_t i = 0; i < count; ++i) {
        const auto& sample = samples[i];
        const std::string_view op = sample.operation_name;

        if (has_last && op == last_op) {
            if (using_overflow) {
                overflow_aggs[last_idx].accumulate(sample);
            } else {
                inline_aggs[last_idx].accumulate(sample);
            }
            continue;
        }

        const size_t h = hasher(op);

        if (!using_overflow) {
            size_t slot = h & (kInlineHashSlots - 1);
            bool matched = false;
            while (inline_table[slot] != -1) {
                const size_t agg_idx = static_cast<size_t>(inline_table[slot]);
                if (inline_aggs[agg_idx].hash == h &&
                    inline_aggs[agg_idx].operation_name == op) {
                    inline_aggs[agg_idx].accumulate(sample);
                    last_op = op;
                    last_idx = agg_idx;
                    has_last = true;
                    matched = true;
                    break;
                }
                slot = (slot + 1) & (kInlineHashSlots - 1);
            }
            if (matched) {
                continue;
            }

            if (inline_count < kInlineAggs) {
                inline_aggs[inline_count].operation_name = op;
                inline_aggs[inline_count].hash = h;
                inline_aggs[inline_count].accumulate(sample);
                inline_table[slot] = static_cast<int16_t>(inline_count);
                last_op = op;
                last_idx = inline_count;
                has_last = true;
                ++inline_count;
                continue;
            }

            spill_to_overflow();
        }

        // Rehash overflow table if load factor exceeds 50%
        if ((overflow_aggs.size() + 1) * 2 > overflow_table.size()) {
            const size_t new_cap = overflow_table.size() * 2;
            overflow_mask = new_cap - 1;
            overflow_table.assign(new_cap, -1);
            for (size_t j = 0; j < overflow_aggs.size(); ++j) {
                size_t s = overflow_aggs[j].hash & overflow_mask;
                while (overflow_table[s] != -1) {
                    s = (s + 1) & overflow_mask;
                }
                overflow_table[s] = static_cast<int32_t>(j);
            }
        }

        size_t slot = h & overflow_mask;
        bool matched = false;
        while (overflow_table[slot] != -1) {
            const size_t agg_idx = static_cast<size_t>(overflow_table[slot]);
            if (overflow_aggs[agg_idx].hash == h &&
                overflow_aggs[agg_idx].operation_name == op) {
                overflow_aggs[agg_idx].accumulate(sample);
                last_op = op;
                last_idx = agg_idx;
                has_last = true;
                matched = true;
                break;
            }
            slot = (slot + 1) & overflow_mask;
        }
        if (!matched) {
            const size_t new_idx = overflow_aggs.size();
            overflow_aggs.emplace_back();
            overflow_aggs.back().operation_name = op;
            overflow_aggs.back().hash = h;
            overflow_aggs.back().accumulate(sample);
            overflow_table[slot] = static_cast<int32_t>(new_idx);
            last_op = op;
            last_idx = new_idx;
            has_last = true;
        }
    }

    const batch_aggregate* aggs = using_overflow ? overflow_aggs.data() : inline_aggs.data();
    const size_t num_ops = using_overflow ? overflow_aggs.size() : inline_count;

    const auto now_ticks = std::chrono::steady_clock::now().time_since_epoch().count();

    std::array<std::shared_ptr<profile_data>, kInlineAggs> inline_profiles;
    std::vector<std::shared_ptr<profile_data>> overflow_profiles;
    std::shared_ptr<profile_data>* resolved = nullptr;
    if (num_ops <= kInlineAggs) {
        resolved = inline_profiles.data();
    } else {
        overflow_profiles.resize(num_ops);
        resolved = overflow_profiles.data();
    }

    size_t missing_count = 0;
    {
        std::shared_lock<std::shared_mutex> read_lock(profiles_mutex_);
        for (size_t i = 0; i < num_ops; ++i) {
            auto it = profiles_.find(aggs[i].operation_name);
            if (it != profiles_.end()) {
                resolved[i] = it->second;
            } else {
                ++missing_count;
            }
        }
    }

    if (missing_count > 0) {
        std::unique_lock<std::shared_mutex> write_lock(profiles_mutex_);
        for (size_t i = 0; i < num_ops; ++i) {
            if (resolved[i]) {
                continue;
            }
            auto it = profiles_.find(aggs[i].operation_name);
            if (it != profiles_.end()) {
                resolved[i] = it->second;
            } else {
                if (max_profiles_ > 0 && profiles_.size() >= max_profiles_) {
                    evict_lru();
                }
                auto created = std::make_shared<profile_data>();
                created->profile.operation_name = std::string(aggs[i].operation_name);
                created->last_access_time.store(now_ticks, std::memory_order_relaxed);
                auto [ins_it, _] = profiles_.emplace(
                    std::string(aggs[i].operation_name), std::move(created));
                resolved[i] = ins_it->second;
            }
        }
    }

    for (size_t i = 0; i < num_ops; ++i) {
        const auto& profile = resolved[i];
        profile->last_access_time.store(now_ticks, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(profile->mutex);
        apply_aggregate(profile->profile, aggs[i]);
    }
}

void central_collector::process_sample(const metric_sample& sample) {
    std::shared_ptr<profile_data> profile;
    const auto now_ticks = std::chrono::steady_clock::now().time_since_epoch().count();

    // Try to find existing profile with shared lock (hot path)
    {
        std::shared_lock<std::shared_mutex> read_lock(profiles_mutex_);
        auto it = profiles_.find(sample.operation_name);
        if (it != profiles_.end()) {
            profile = it->second;
        }
    }

    // Create new profile if needed
    if (!profile) {
        std::unique_lock<std::shared_mutex> write_lock(profiles_mutex_);
        // Double-check after acquiring write lock
        auto it = profiles_.find(sample.operation_name);
        if (it != profiles_.end()) {
            profile = it->second;
        } else {
            // Check LRU eviction
            if (max_profiles_ > 0 && profiles_.size() >= max_profiles_) {
                evict_lru();
            }
            auto created = std::make_shared<profile_data>();
            created->profile.operation_name = sample.operation_name;
            created->last_access_time.store(now_ticks, std::memory_order_relaxed);
            auto [ins_it, _] = profiles_.emplace(sample.operation_name, std::move(created));
            profile = ins_it->second;
        }
    }

    // Update last access time
    profile->last_access_time.store(now_ticks, std::memory_order_relaxed);

    // Aggregate sample into profile (with per-profile lock)
    std::lock_guard<std::mutex> lock(profile->mutex);

    auto& p = profile->profile;
    p.total_calls++;
    if (!sample.success) {
        p.error_count++;
    }

    // Update timing statistics
    auto duration_ns = sample.duration.count();
    p.total_duration_ns += duration_ns;
    p.min_duration_ns = (std::min)(p.min_duration_ns, duration_ns);
    p.max_duration_ns = (std::max)(p.max_duration_ns, duration_ns);

    // Update average
    if (p.total_calls > 0) {
        p.avg_duration_ns = p.total_duration_ns / static_cast<std::int64_t>(p.total_calls);
    }
}

void central_collector::evict_lru() {
    // Find least recently used profile
    auto lru_it = profiles_.end();
    auto oldest_time = (std::numeric_limits<std::chrono::steady_clock::rep>::max)();

    for (auto it = profiles_.begin(); it != profiles_.end(); ++it) {
        if (it->second) {
            auto access_time = it->second->last_access_time.load(std::memory_order_relaxed);
            if (access_time < oldest_time) {
                oldest_time = access_time;
                lru_it = it;
            }
        }
    }

    if (lru_it != profiles_.end()) {
        profiles_.erase(lru_it);
        lru_evictions_.fetch_add(1, std::memory_order_relaxed);
    }
}

common::Result<performance_profile> central_collector::get_profile(const std::string& operation_name) const {
    std::shared_ptr<profile_data> profile;
    {
        std::shared_lock<std::shared_mutex> lock(profiles_mutex_);
        auto it = profiles_.find(operation_name);
        if (it == profiles_.end()) {
            error_info err(monitoring_error_code::metric_not_found,
                          "Operation profile not found: " + operation_name);
            return common::Result<performance_profile>::err(err.to_common_error());
        }
        profile = it->second;
    }

    // Lock the profile outside profiles_mutex_ while copying
    std::lock_guard<std::mutex> profile_lock(profile->mutex);
    return common::Result<performance_profile>(profile->profile);
}

std::unordered_map<std::string, performance_profile> central_collector::get_all_profiles() const {
    std::vector<std::pair<std::string, std::shared_ptr<profile_data>>> snapshot;
    {
        std::shared_lock<std::shared_mutex> lock(profiles_mutex_);
        snapshot.reserve(profiles_.size());
        for (const auto& [name, data] : profiles_) {
            if (data) {
                snapshot.emplace_back(name, data);
            }
        }
    }

    std::unordered_map<std::string, performance_profile> result;
    result.reserve(snapshot.size());
    for (const auto& [name, data] : snapshot) {
        std::lock_guard<std::mutex> profile_lock(data->mutex);
        result.emplace(name, data->profile);
    }
    return result;
}

void central_collector::clear() {
    std::unique_lock<std::shared_mutex> lock(profiles_mutex_);
    profiles_.clear();
    total_samples_.store(0, std::memory_order_relaxed);
    batches_received_.store(0, std::memory_order_relaxed);
    lru_evictions_.store(0, std::memory_order_relaxed);
}

bool central_collector::clear_profile(const std::string& operation_name) {
    std::unique_lock<std::shared_mutex> lock(profiles_mutex_);
    return profiles_.erase(operation_name) > 0;
}

size_t central_collector::get_operation_count() const {
    std::shared_lock<std::shared_mutex> lock(profiles_mutex_);
    return profiles_.size();
}

central_collector::stats central_collector::get_stats() const {
    return stats{
        .operation_count = get_operation_count(),
        .total_samples = total_samples_.load(std::memory_order_relaxed),
        .batches_received = batches_received_.load(std::memory_order_relaxed),
        .lru_evictions = lru_evictions_.load(std::memory_order_relaxed)
    };
}

}} // namespace kcenon::monitoring
