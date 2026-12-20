// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file performance_monitor.cpp
 * @brief Performance monitoring implementation
 */

#include <kcenon/monitoring/core/performance_monitor.h>
#include <kcenon/monitoring/core/central_collector.h>
#include <kcenon/monitoring/core/thread_local_buffer.h>
#include <kcenon/monitoring/utils/hot_path_helper.h>
#include <kcenon/monitoring/utils/statistics.h>
#include <shared_mutex>
#include <array>
#include <deque>
#include <limits>

// Platform-specific headers for system metrics
#if defined(__APPLE__)
    #include <mach/mach.h>
    #include <mach/mach_host.h>
    #include <mach/host_info.h>
    #include <mach/processor_info.h>
    #include <mach/vm_statistics.h>
    #include <sys/sysctl.h>
    #include <algorithm> // for std::max, std::min
#elif defined(__linux__)
    #include <sys/sysinfo.h>
    #include <unistd.h>
    #include <fstream>
#elif defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <windows.h>
    #include <pdh.h>
#endif

namespace kcenon { namespace monitoring {

namespace {

std::uint64_t next_profiler_id() noexcept {
    static std::atomic<std::uint64_t> counter{1};
    return counter.fetch_add(1, std::memory_order_relaxed);
}

struct tls_buffer_entry {
    std::uint64_t profiler_id{0};
    std::shared_ptr<std::atomic<bool>> alive;
    std::unique_ptr<thread_local_buffer> buffer;
};

struct tls_buffer_cache {
    std::vector<tls_buffer_entry> entries;
    std::uint64_t last_id{0};
    thread_local_buffer* last_buffer{nullptr};

    ~tls_buffer_cache() {
        last_id = 0;
        last_buffer = nullptr;
        for (auto& entry : entries) {
            if (entry.buffer && entry.alive &&
                !entry.alive->load(std::memory_order_acquire)) {
                entry.buffer->set_collector(nullptr);
            }
        }
        entries.clear();
    }
};

tls_buffer_cache& thread_buffer_cache() {
    static thread_local tls_buffer_cache cache;
    return cache;
}

void merge_profile_into_metrics(performance_metrics& metrics,
                                const performance_profile& prof,
                                bool has_existing) {
    if (prof.total_calls == 0) {
        return;
    }
    const auto prof_total = std::chrono::nanoseconds(prof.total_duration_ns);
    const auto prof_min = std::chrono::nanoseconds(prof.min_duration_ns);
    const auto prof_max = std::chrono::nanoseconds(prof.max_duration_ns);
    const auto prof_avg = std::chrono::nanoseconds(prof.avg_duration_ns);

    if (!has_existing) {
        metrics.call_count = prof.total_calls;
        metrics.error_count = prof.error_count;
        metrics.total_duration = prof_total;
        metrics.min_duration = prof_min;
        metrics.max_duration = prof_max;
        metrics.mean_duration = prof_avg;
        metrics.median_duration = prof_avg;
        metrics.p95_duration = prof_max;
        metrics.p99_duration = prof_max;
    } else {
        metrics.call_count += prof.total_calls;
        metrics.error_count += prof.error_count;
        metrics.total_duration += prof_total;
        metrics.min_duration = (std::min)(metrics.min_duration, prof_min);
        metrics.max_duration = (std::max)(metrics.max_duration, prof_max);
        if (metrics.call_count > 0) {
            metrics.mean_duration =
                metrics.total_duration /
                static_cast<std::chrono::nanoseconds::rep>(metrics.call_count);
        }
    }
}

}  // namespace

performance_profiler::performance_profiler()
    : profiler_id_(next_profiler_id())
    , alive_(std::make_shared<std::atomic<bool>>(true)) {
}

performance_profiler::~performance_profiler() {
    if (alive_) {
        alive_->store(false, std::memory_order_release);
    }
}

std::shared_ptr<central_collector> performance_profiler::ensure_lock_free_collector() {
    std::call_once(collector_init_once_, [this]() {
        lock_free_collector_ = std::make_shared<central_collector>(max_profiles_);
        has_lock_free_collector_.store(true, std::memory_order_release);
    });
    return lock_free_collector_;
}

thread_local_buffer& performance_profiler::get_thread_local_buffer(
    const std::shared_ptr<central_collector>& collector) const {
    auto& cache = thread_buffer_cache();
    if (cache.last_id == profiler_id_ && cache.last_buffer != nullptr) {
        return *cache.last_buffer;
    }

    // Prune entries belonging to destroyed profilers before lookup/insert
    for (auto it = cache.entries.begin(); it != cache.entries.end();) {
        if (it->alive && !it->alive->load(std::memory_order_acquire)) {
            if (it->buffer) {
                it->buffer->set_collector(nullptr);
            }
            if (cache.last_id == it->profiler_id) {
                cache.last_id = 0;
                cache.last_buffer = nullptr;
            }
            it = cache.entries.erase(it);
        } else {
            ++it;
        }
    }

    for (auto& entry : cache.entries) {
        if (entry.profiler_id == profiler_id_) {
            cache.last_id = profiler_id_;
            cache.last_buffer = entry.buffer.get();
            return *entry.buffer;
        }
    }

    auto buf = std::make_unique<thread_local_buffer>(
        thread_local_buffer::DEFAULT_CAPACITY, collector);
    thread_local_buffer* raw = buf.get();
    cache.entries.push_back(tls_buffer_entry{profiler_id_, alive_, std::move(buf)});
    cache.last_id = profiler_id_;
    cache.last_buffer = raw;
    return *raw;
}

void performance_profiler::flush_current_thread_buffer() const {
    auto& cache = thread_buffer_cache();
    for (auto& entry : cache.entries) {
        if (entry.profiler_id == profiler_id_ && entry.buffer) {
            entry.buffer->flush();
            return;
        }
    }
}

void performance_profiler::clear_current_thread_buffer() const {
    auto& cache = thread_buffer_cache();
    for (auto& entry : cache.entries) {
        if (entry.profiler_id == profiler_id_ && entry.buffer) {
            entry.buffer->clear();
            return;
        }
    }
}

void performance_profiler::set_lock_free_mode(bool enable) {
    if (enable) {
        (void)ensure_lock_free_collector();
    } else if (has_lock_free_collector_.load(std::memory_order_acquire)) {
        flush_current_thread_buffer();
    }
    use_lock_free_path_.store(enable, std::memory_order_release);
}

void performance_profiler::evict_lru_across_shards(std::size_t held_shard_idx) {
    // Caller holds shards_[held_shard_idx].mutex uniquely.
    std::size_t best_shard = held_shard_idx;
    std::string best_key;
    auto oldest_time = (std::numeric_limits<std::chrono::steady_clock::rep>::max)();

    {
        auto& shard = shards_[held_shard_idx];
        for (const auto& [k, p] : shard.profiles) {
            if (p) {
                const auto t = p->last_access_time.load(std::memory_order_relaxed);
                if (t < oldest_time) {
                    oldest_time = t;
                    best_key = k;
                }
            }
        }
    }

    // Check remaining shards only if held shard is empty
    if (best_key.empty()) {
        for (std::size_t s = 0; s < kProfileShards; ++s) {
            if (s == held_shard_idx) {
                continue;
            }
            std::shared_lock<std::shared_mutex> slock(shards_[s].mutex);
            for (const auto& [k, p] : shards_[s].profiles) {
                if (p) {
                    const auto t = p->last_access_time.load(std::memory_order_relaxed);
                    if (t < oldest_time) {
                        oldest_time = t;
                        best_shard = s;
                        best_key = k;
                    }
                }
            }
        }
    }

    if (best_key.empty()) {
        return;
    }

    if (best_shard == held_shard_idx) {
        if (shards_[held_shard_idx].profiles.erase(best_key) > 0) {
            total_profiles_.fetch_sub(1, std::memory_order_relaxed);
        }
    } else {
        std::unique_lock<std::shared_mutex> target_lock(shards_[best_shard].mutex);
        if (shards_[best_shard].profiles.erase(best_key) > 0) {
            total_profiles_.fetch_sub(1, std::memory_order_relaxed);
        }
    }
}

common::Result<bool> performance_profiler::record_sample(
    const std::string& operation_name,
    std::chrono::nanoseconds duration,
    bool success) {

    if (!enabled_.load(std::memory_order_relaxed)) {
        return common::ok(true);
    }

    if (use_lock_free_path_.load(std::memory_order_relaxed)) {
        auto collector = has_lock_free_collector_.load(std::memory_order_acquire)
            ? lock_free_collector_
            : ensure_lock_free_collector();
        if (collector) {
            auto& tls_buf = get_thread_local_buffer(collector);
            tls_buf.record_auto_flush(metric_sample(operation_name, duration, success));
            return common::ok(true);
        }
    }

    auto& shard = shards_[shard_index_for(operation_name)];
    std::shared_ptr<profile_data> profile;

    // First, try read lock on the target shard (hot path optimization)
    {
        std::shared_lock<std::shared_mutex> read_lock(shard.mutex);
        auto it = shard.profiles.find(operation_name);
        if (it != shard.profiles.end()) {
            profile = it->second;
        }
    }

    // If not found, acquire write lock on the target shard to create
    if (!profile) {
        const std::size_t shard_idx = shard_index_for(operation_name);
        std::unique_lock<std::shared_mutex> write_lock(shard.mutex);
        auto& profile_ptr = shard.profiles[operation_name];
        if (!profile_ptr) {
            if (max_profiles_ > 0 &&
                total_profiles_.load(std::memory_order_relaxed) >= max_profiles_) {
                evict_lru_across_shards(shard_idx);
            }
            profile_ptr = std::make_shared<profile_data>();
            total_profiles_.fetch_add(1, std::memory_order_relaxed);
        }
        profile = profile_ptr;
    }

    // Update last access time atomically (thread-safe without locks)
    profile->last_access_time.store(
        std::chrono::steady_clock::now().time_since_epoch().count(),
        std::memory_order_relaxed
    );

    // Update counters
    profile->call_count.fetch_add(1, std::memory_order_relaxed);
    if (!success) {
        profile->error_count.fetch_add(1, std::memory_order_relaxed);
    }

    // Record sample in per-profile ring buffer (shared_ptr keeps profile alive across clear/evict)
    const std::size_t max_samples = max_samples_per_operation_.load(std::memory_order_relaxed);
    if (max_samples > 0) {
        std::lock_guard<std::mutex> sample_lock(profile->mutex);
        if (profile->samples.size() < max_samples) {
            profile->samples.push_back(duration);
        } else {
            if (profile->samples.size() > max_samples) {
                profile->samples.resize(max_samples);
                profile->sample_write_idx %= max_samples;
            }
            profile->samples[profile->sample_write_idx] = duration;
            const std::size_t next_idx = profile->sample_write_idx + 1;
            profile->sample_write_idx = (next_idx < max_samples) ? next_idx : 0;
        }
    }

    return common::ok(true);
}

common::Result<performance_metrics> performance_profiler::get_metrics(
    const std::string& operation_name) const {

    const bool has_lf = has_lock_free_collector_.load(std::memory_order_acquire);
    if (has_lf) {
        flush_current_thread_buffer();
    }

    const auto& shard = shards_[shard_index_for(operation_name)];
    std::shared_ptr<profile_data> profile;
    {
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.profiles.find(operation_name);
        if (it != shard.profiles.end()) {
            profile = it->second;
        }
    }

    common::Result<performance_profile> lf_profile =
        common::Result<performance_profile>::err(
            error_info(monitoring_error_code::not_found, "Not found").to_common_error());
    if (has_lf && lock_free_collector_) {
        lf_profile = lock_free_collector_->get_profile(operation_name);
    }

    if (!profile && lf_profile.is_err()) {
        error_info err(monitoring_error_code::not_found,
                      "Operation not found: " + operation_name);
        return common::Result<performance_metrics>::err(err.to_common_error());
    }

    performance_metrics metrics;
    metrics.operation_name = operation_name;
    bool has_existing = false;

    if (profile) {
        // Update last access time atomically (for LRU tracking)
        profile->last_access_time.store(
            std::chrono::steady_clock::now().time_since_epoch().count(),
            std::memory_order_relaxed
        );

        std::vector<std::chrono::nanoseconds> samples_copy;
        std::uint64_t calls = 0;
        std::uint64_t errors = 0;
        {
            std::lock_guard<std::mutex> sample_lock(profile->mutex);
            calls = profile->call_count.load(std::memory_order_acquire);
            errors = profile->error_count.load(std::memory_order_relaxed);
            samples_copy = profile->samples;
        }

        metrics.call_count = calls;
        metrics.error_count = errors;

        if (!samples_copy.empty()) {
            // Compute statistics outside all locks with in-place sort
            auto computed = stats::compute_inplace(samples_copy);
            metrics.min_duration = computed.min;
            metrics.max_duration = computed.max;
            metrics.mean_duration = computed.mean;
            metrics.median_duration = computed.median;
            metrics.p95_duration = computed.p95;
            metrics.p99_duration = computed.p99;
            metrics.total_duration = computed.total;
            has_existing = true;
        }
    }

    if (lf_profile.is_ok()) {
        merge_profile_into_metrics(metrics, lf_profile.value(), has_existing);
    }

    return common::ok(metrics);
}

// system_monitor implementation
struct system_monitor::monitor_impl {
    std::atomic<bool> monitoring{false};
    std::thread monitor_thread;
    std::deque<system_metrics> history;  // Changed from vector for O(1) front removal
    mutable std::mutex history_mutex;
    std::chrono::milliseconds interval{1000};

    ~monitor_impl() {
        if (monitoring) {
            monitoring = false;
            if (monitor_thread.joinable()) {
                monitor_thread.join();
            }
        }
    }
};

system_monitor::system_monitor() : impl_(std::make_unique<monitor_impl>()) {}

system_monitor::~system_monitor() = default;

system_monitor::system_monitor(system_monitor&&) noexcept = default;
system_monitor& system_monitor::operator=(system_monitor&&) noexcept = default;

common::Result<system_metrics> system_monitor::get_current_metrics() const {
#if defined(__APPLE__)
    // macOS implementation using mach APIs
    system_metrics metrics;
    metrics.timestamp = std::chrono::system_clock::now();

    // Get CPU usage via host_processor_info
    {
        natural_t processor_count;
        processor_info_array_t cpu_info;
        mach_msg_type_number_t cpu_info_count;

        if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO,
                                &processor_count,
                                &cpu_info,
                                &cpu_info_count) == KERN_SUCCESS) {

            uint64_t total_ticks = 0;
            uint64_t idle_ticks = 0;

            for (natural_t i = 0; i < processor_count; ++i) {
                processor_cpu_load_info_t cpu_load =
                    &((processor_cpu_load_info_t)cpu_info)[i];

                for (int state = 0; state < CPU_STATE_MAX; ++state) {
                    total_ticks += cpu_load->cpu_ticks[state];
                }
                idle_ticks += cpu_load->cpu_ticks[CPU_STATE_IDLE];
            }

            if (total_ticks > 0) {
                double usage = 100.0 * (1.0 - (static_cast<double>(idle_ticks) / total_ticks));
                metrics.cpu_usage_percent = (std::max)(0.0, (std::min)(100.0, usage));
            }

            vm_deallocate(mach_task_self(),
                         reinterpret_cast<vm_address_t>(cpu_info),
                         cpu_info_count * sizeof(int));
        }
    }

    // Get memory usage via host_statistics64
    {
        vm_statistics64_data_t vm_stats;
        mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;

        if (host_statistics64(mach_host_self(), HOST_VM_INFO64,
                             reinterpret_cast<host_info64_t>(&vm_stats),
                             &count) == KERN_SUCCESS) {

            // Page size (typically 4096 bytes on macOS)
            vm_size_t page_size;
            host_page_size(mach_host_self(), &page_size);

            // Calculate total physical memory
            uint64_t total_memory = 0;
            {
                int mib[2] = {CTL_HW, HW_MEMSIZE};
                size_t length = sizeof(total_memory);
                sysctl(mib, 2, &total_memory, &length, nullptr, 0);
            }

            // Calculate used memory (active + wired + compressed)
            uint64_t active_pages = vm_stats.active_count;
            uint64_t wired_pages = vm_stats.wire_count;
            uint64_t compressed_pages = vm_stats.compressor_page_count;

            metrics.memory_usage_bytes =
                (active_pages + wired_pages + compressed_pages) * page_size;

            metrics.available_memory_bytes =
                vm_stats.free_count * page_size;

            if (total_memory > 0) {
                metrics.memory_usage_percent =
                    100.0 * (static_cast<double>(metrics.memory_usage_bytes) / total_memory);
            }
        }
    }

    // Get thread count via task_info
    {
        task_basic_info_64_data_t task_basic_info;
        mach_msg_type_number_t count = TASK_BASIC_INFO_64_COUNT;

        if (task_info(mach_task_self(), TASK_BASIC_INFO_64,
                     reinterpret_cast<task_info_t>(&task_basic_info),
                     &count) == KERN_SUCCESS) {
            metrics.thread_count = task_basic_info.resident_size / 1024; // Rough approximation
        }
    }

    return common::ok(metrics);

#elif defined(__linux__)
    // Linux implementation using /proc filesystem
    return get_linux_system_metrics();

#elif defined(_WIN32)
    // Windows implementation using PDH (Performance Data Helper)
    return get_windows_system_metrics();

#else
    // Unknown platform
    error_info err(monitoring_error_code::system_resource_unavailable,
                  "Platform-specific system metrics not implemented for this platform. "
                  "Supported platforms: macOS (implemented), Linux (TODO), Windows (TODO).");
    return common::Result<system_metrics>::err(err.to_common_error());
#endif
}

common::Result<bool> system_monitor::start_monitoring(std::chrono::milliseconds interval) {
    if (impl_->monitoring) {
        return common::ok(true);
    }

    impl_->interval = interval;
    impl_->monitoring = true;

    // Start background monitoring thread
    impl_->monitor_thread = std::thread([this]() {
        while (impl_->monitoring.load(std::memory_order_acquire)) {
            auto metrics = get_current_metrics();
            if (metrics.is_ok()) {
                std::lock_guard<std::mutex> lock(impl_->history_mutex);
                impl_->history.push_back(metrics.value());

                // Trim history to prevent unbounded growth (keep last hour with 1s interval)
                // Using deque for O(1) front removal instead of O(n) vector::erase
                if (impl_->history.size() > 3600) {
                    impl_->history.pop_front();
                }
            }
            std::this_thread::sleep_for(impl_->interval);
        }
    });

    return common::ok(true);
}

common::Result<bool> system_monitor::stop_monitoring() {
    if (!impl_->monitoring) {
        return common::ok(true);
    }

    impl_->monitoring = false;
    if (impl_->monitor_thread.joinable()) {
        impl_->monitor_thread.join();
    }

    return common::ok(true);
}

bool system_monitor::is_monitoring() const {
    return impl_->monitoring;
}

std::vector<system_metrics> system_monitor::get_history(std::chrono::seconds duration) const {
    (void)duration; // Suppress unused parameter warning
    std::lock_guard<std::mutex> lock(impl_->history_mutex);
    // Convert deque to vector for API compatibility
    return std::vector<system_metrics>(impl_->history.begin(), impl_->history.end());
}

// performance_monitor additional methods
common::Result<metrics_snapshot> performance_monitor::collect() {
    metrics_snapshot snapshot;
    snapshot.capture_time = std::chrono::system_clock::now();
    snapshot.source_id = name_;

    // Add system metrics
    auto system_metrics_result = system_monitor_.get_current_metrics();
    if (system_metrics_result.is_ok()) {
        auto& sys_metrics = system_metrics_result.value();

        // Convert system metrics to metric_value format
        snapshot.add_metric("cpu_usage", sys_metrics.cpu_usage_percent);
        snapshot.add_metric("memory_usage", sys_metrics.memory_usage_percent);
        snapshot.add_metric("memory_bytes", static_cast<double>(sys_metrics.memory_usage_bytes));
        snapshot.add_metric("thread_count", static_cast<double>(sys_metrics.thread_count));
    }

    // Add profiler metrics
    auto profiler_metrics = profiler_.get_all_metrics();
    for (const auto& perf_metric : profiler_metrics) {
        // Add the metric value (using mean duration as the primary metric)
        snapshot.add_metric(perf_metric.operation_name,
                          static_cast<double>(perf_metric.mean_duration.count()));
    }

    // Add tagged metrics (counters, gauges, histograms)
    auto tagged = get_all_tagged_metrics();
    for (const auto& metric : tagged) {
        snapshot.add_metric(metric.name, metric.value, metric.tags);
    }

    return common::ok(snapshot);
}

common::Result<bool> performance_monitor::check_thresholds() const {
    return common::ok(true); // Stub implementation
}

// performance_profiler additional methods
std::vector<performance_metrics> performance_profiler::get_all_metrics() const {
    const bool has_lf = has_lock_free_collector_.load(std::memory_order_acquire);
    if (has_lf) {
        flush_current_thread_buffer();
    }

    std::vector<std::pair<std::string, std::shared_ptr<profile_data>>> snapshot;
    snapshot.reserve(total_profiles_.load(std::memory_order_relaxed));
    for (std::size_t s = 0; s < kProfileShards; ++s) {
        const auto& shard = shards_[s];
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        for (const auto& [name, profile] : shard.profiles) {
            if (profile) {
                snapshot.emplace_back(name, profile);
            }
        }
    }

    std::vector<performance_metrics> result;
    result.reserve(snapshot.size());

    std::unordered_map<std::string, performance_profile> lf_profiles;
    if (has_lf && lock_free_collector_) {
        lf_profiles = lock_free_collector_->get_all_profiles();
    }

    for (const auto& [name, profile] : snapshot) {
        std::vector<std::chrono::nanoseconds> samples_copy;
        performance_metrics metrics;
        metrics.operation_name = name;
        {
            std::lock_guard<std::mutex> sample_lock(profile->mutex);
            metrics.call_count = profile->call_count.load(std::memory_order_acquire);
            metrics.error_count = profile->error_count.load(std::memory_order_relaxed);
            samples_copy = profile->samples;
        }

        bool has_existing = false;
        if (!samples_copy.empty()) {
            // Compute statistics outside all locks with in-place sort
            auto computed = stats::compute_inplace(samples_copy);
            metrics.min_duration = computed.min;
            metrics.max_duration = computed.max;
            metrics.mean_duration = computed.mean;
            metrics.median_duration = computed.median;
            metrics.p95_duration = computed.p95;
            metrics.p99_duration = computed.p99;
            metrics.total_duration = computed.total;
            has_existing = true;
        }

        if (!lf_profiles.empty()) {
            auto lf_it = lf_profiles.find(name);
            if (lf_it != lf_profiles.end()) {
                merge_profile_into_metrics(metrics, lf_it->second, has_existing);
                lf_profiles.erase(lf_it);
            }
        }

        result.push_back(std::move(metrics));
    }

    for (const auto& [name, prof] : lf_profiles) {
        performance_metrics metrics;
        metrics.operation_name = name;
        merge_profile_into_metrics(metrics, prof, false);
        result.push_back(std::move(metrics));
    }

    return result;
}

common::Result<bool> performance_profiler::clear_samples(const std::string& operation_name) {
    if (has_lock_free_collector_.load(std::memory_order_acquire)) {
        flush_current_thread_buffer();
        if (lock_free_collector_) {
            lock_free_collector_->clear_profile(operation_name);
        }
    }

    auto& shard = shards_[shard_index_for(operation_name)];
    std::unique_lock<std::shared_mutex> lock(shard.mutex);

    auto it = shard.profiles.find(operation_name);
    if (it != shard.profiles.end()) {
        std::lock_guard<std::mutex> data_lock(it->second->mutex);
        it->second->samples.clear();
        it->second->sample_write_idx = 0;
        it->second->call_count.store(0, std::memory_order_relaxed);
        it->second->error_count.store(0, std::memory_order_relaxed);
    }

    return common::ok(true);
}

void performance_profiler::clear_all_samples() {
    if (has_lock_free_collector_.load(std::memory_order_acquire)) {
        clear_current_thread_buffer();
        if (lock_free_collector_) {
            lock_free_collector_->clear();
        }
    }

    for (std::size_t s = 0; s < kProfileShards; ++s) {
        auto& shard = shards_[s];
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        for (auto& [name, profile] : shard.profiles) {
            std::lock_guard<std::mutex> data_lock(profile->mutex);
            profile->samples.clear();
            profile->sample_write_idx = 0;
            profile->call_count.store(0, std::memory_order_relaxed);
            profile->error_count.store(0, std::memory_order_relaxed);
        }
    }
}

// IMonitor interface implementations removed (use performance_monitor_adapter instead)

// =========================================================================
// Tagged Metric Recording Methods
// =========================================================================

std::string performance_monitor::make_metric_key(const std::string& name, const tag_map& tags) {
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

    std::string key;
    key.reserve(total_len);
    key.append(name);
    for (std::size_t i = 0; i < n; ++i) {
        key.push_back(';');
        key.append(ptrs[i]->first);
        key.push_back('=');
        key.append(ptrs[i]->second);
    }
    return key;
}

common::VoidResult performance_monitor::record_metric_internal(
    const std::string& name, double value,
    recorded_metric_type type, const tag_map& tags) {

    if (!enabled_.load(std::memory_order_acquire)) {
        return common::ok();
    }

    if (name.empty()) {
        error_info err(monitoring_error_code::invalid_configuration,
                      "Metric name cannot be empty");
        return common::VoidResult::err(err.to_common_error());
    }

    std::shared_ptr<metric_data> data;
    if (tags.empty()) {
        {
            std::shared_lock<std::shared_mutex> read_lock(metrics_mutex_);
            auto it = tagged_metrics_.find(name);
            if (it != tagged_metrics_.end()) {
                data = it->second;
            }
        }
        if (!data) {
            std::unique_lock<std::shared_mutex> write_lock(metrics_mutex_);
            auto& entry = tagged_metrics_[name];
            if (!entry) {
                auto created = std::make_shared<metric_data>();
                created->type = type;
                entry = std::move(created);
            }
            data = entry;
        }
    } else {
        const std::string key = make_metric_key(name, tags);
        {
            std::shared_lock<std::shared_mutex> read_lock(metrics_mutex_);
            auto it = tagged_metrics_.find(key);
            if (it != tagged_metrics_.end()) {
                data = it->second;
            }
        }
        if (!data) {
            std::unique_lock<std::shared_mutex> write_lock(metrics_mutex_);
            auto& entry = tagged_metrics_[key];
            if (!entry) {
                auto created = std::make_shared<metric_data>();
                created->type = type;
                created->tags = tags;
                entry = std::move(created);
            }
            data = entry;
        }
    }

    // Update outside metrics_mutex_ (shared_ptr keeps metric_data alive across clear_all_metrics)
    data->last_update_ns.store(
        std::chrono::system_clock::now().time_since_epoch().count(),
        std::memory_order_relaxed);

    switch (type) {
        case recorded_metric_type::counter: {
            double expected = data->value.load(std::memory_order_relaxed);
            while (!data->value.compare_exchange_weak(
                expected, expected + value,
                std::memory_order_relaxed, std::memory_order_relaxed)) {
            }
            break;
        }
        case recorded_metric_type::gauge:
            data->value.store(value, std::memory_order_relaxed);
            break;
        case recorded_metric_type::histogram: {
            data->value.store(value, std::memory_order_relaxed);
            std::lock_guard<std::mutex> hlock(data->histogram_mutex);
            if (data->max_histogram_samples > 0) {
                if (data->histogram_values.size() < data->max_histogram_samples) {
                    data->histogram_values.push_back(value);
                } else {
                    data->histogram_values[data->histogram_write_idx] = value;
                    data->histogram_write_idx =
                        (data->histogram_write_idx + 1) % data->max_histogram_samples;
                }
            }
            break;
        }
    }

    return common::ok();
}

common::VoidResult performance_monitor::record_counter(const std::string& name, double value,
                                                        const tag_map& tags) {
    return record_metric_internal(name, value, recorded_metric_type::counter, tags);
}

common::VoidResult performance_monitor::record_gauge(const std::string& name, double value,
                                                      const tag_map& tags) {
    return record_metric_internal(name, value, recorded_metric_type::gauge, tags);
}

common::VoidResult performance_monitor::record_histogram(const std::string& name, double value,
                                                          const tag_map& tags) {
    return record_metric_internal(name, value, recorded_metric_type::histogram, tags);
}

std::vector<tagged_metric> performance_monitor::get_all_tagged_metrics() const {
    std::vector<std::pair<std::string, std::shared_ptr<metric_data>>> snapshot;
    {
        std::shared_lock<std::shared_mutex> lock(metrics_mutex_);
        snapshot.reserve(tagged_metrics_.size());
        for (const auto& [key, data] : tagged_metrics_) {
            if (data) {
                snapshot.emplace_back(key, data);
            }
        }
    }

    std::vector<tagged_metric> result;
    result.reserve(snapshot.size());
    for (const auto& [key, data] : snapshot) {
        auto semicolon_pos = key.find(';');
        std::string name = (semicolon_pos != std::string::npos)
            ? key.substr(0, semicolon_pos)
            : key;

        tagged_metric metric(
            name,
            data->value.load(std::memory_order_relaxed),
            data->type,
            data->tags);
        metric.timestamp = std::chrono::system_clock::time_point(
            std::chrono::system_clock::duration(
                data->last_update_ns.load(std::memory_order_relaxed)));
        result.push_back(std::move(metric));
    }

    return result;
}

void performance_monitor::clear_all_metrics() {
    std::unique_lock<std::shared_mutex> lock(metrics_mutex_);
    tagged_metrics_.clear();
}

// Global instance
performance_monitor& global_performance_monitor() {
    static performance_monitor instance;
    return instance;
}

} } // namespace kcenon::monitoring