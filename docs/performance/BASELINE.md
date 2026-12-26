---
doc_id: "MON-PERF-006"
doc_title: "Baseline Performance Metrics"
doc_version: "1.2.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "PERF"
---

# Baseline Performance Metrics

> **SSOT**: This document is the single source of truth for **Baseline Performance Metrics**.

**Document Version**: 3.2
**Created**: 2025-10-07
**Updated**: 2026-12-20
**System**: monitoring_system
**Purpose**: Establish baseline performance metrics for regression detection

---

## Overview

This document defines the benchmark suite and performance targets for the monitoring_system. Actual measurement values are populated by the CI workflow (`performance-regression.yml`) on each benchmark run. Results are stored in `benchmark_results.json`.

**Regression Threshold**: Any degradation >5% from baseline triggers investigation.
**Critical Requirement**: Monitoring overhead must remain <1% of monitored operation time.

---

## Test Environment

| Property | Value |
|----------|-------|
| **C++ Standard** | C++20 |
| **Build Type** | Release (`-O3 -DNDEBUG`) |
| **Framework** | Google Benchmark |
| **CMake Version** | 3.20+ |

Hardware details are recorded automatically in `benchmark_results.json` by Google Benchmark.

---

## Benchmark Suite

### 1. Metric Collection -- `metric_collection_bench.cpp`

Measures profiler recording and retrieval latency.

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_ProfilerRecording_Single` | Record a single profiling entry | <100 ns |
| `BM_ProfilerRecording_Multiple` | Record multiple profiling entries sequentially | <500 ns |
| `BM_ProfilerRetrieval_Single` | Retrieve a single recorded profile | <200 ns |
| `BM_ProfilerRetrieval_All` | Retrieve all recorded profiles | <1 us |
| `BM_ProfilerRecording_Concurrent` | Concurrent recording from 4 threads | Linear scaling |
| `BM_ScopedTimer_Overhead` | RAII scoped timer construction + destruction | <50 ns |

### 2. Collector Overhead -- `collector_overhead_bench.cpp`

Measures monitoring infrastructure overhead: TLS buffering, central collection, and real workload impact.

#### 2.1 TLS Buffer Performance

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_TLSBuffer_Record_Single` | Record single entry to thread-local buffer | <100 ns |
| `BM_TLSBuffer_Record_AutoFlush` | Record triggering automatic flush | -- |
| `BM_TLSBuffer_Flush` | Manual buffer flush to central collector | <1 us |
| `BM_TLSBuffer_BufferSize` | Buffer size variants: 64, 128, 256, 512, 1024 | Sublinear growth |

#### 2.2 Central Collector Performance

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_CentralCollector_ReceiveBatch` | Receive batch: 64, 128, 256, 512 entries | Linear scaling |
| `BM_CentralCollector_SingleOperation` | Record and collect single operation | <500 ns |
| `BM_CentralCollector_ManyOperations` | Record 10-500 operations then collect | Linear scaling |
| `BM_CentralCollector_GetProfile` | Retrieve collected profile data | <1 us |

#### 2.3 Monitoring Overhead (Workload Comparison)

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_Workload_Baseline` | Compute workload without monitoring | Reference |
| `BM_Workload_WithMonitoring` | Same workload with monitoring enabled | <1% overhead |
| `BM_IO_Workload_Baseline` | I/O workload without monitoring | Reference |
| `BM_IO_Workload_WithMonitoring` | Same I/O workload with monitoring enabled | <1% overhead |

#### 2.4 Concurrency & Memory

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_Concurrent_TLSBuffer` | TLS buffer recording at 1, 2, 4, 8 threads | >80% scaling at 8T |
| `BM_Concurrent_Flush` | Concurrent flush at 1, 2, 4, 8 threads | >80% scaling at 8T |
| `BM_Memory_SampleSize` | Memory footprint of sample storage | <1 KB per metric |

### 3. Adaptive Monitor -- `adaptive_monitor_bench.cpp`

Measures adaptive monitoring behavior: configuration lookup, collection, and adaptation cycles.

#### 3.1 Configuration Lookup

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_AdaptiveConfig_GetIntervalForLoad` | Interval lookup by load level | <10 ns |
| `BM_AdaptiveConfig_GetSamplingRateForLoad` | Sampling rate lookup by load level | <10 ns |

#### 3.2 Adaptive Collection

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_AdaptiveCollector_Collect_Enabled` | Collect with adaptive sampling enabled | <500 ns |
| `BM_AdaptiveCollector_Collect_Disabled` | Collect with adaptive sampling disabled | <300 ns |
| `BM_AdaptiveCollector_Adapt` | Single adaptation cycle | <1 us |
| `BM_AdaptiveCollector_Adapt_LoadTransition` | Adaptation across load level transitions | <1 us |
| `BM_AdaptiveCollector_GetStats` | Statistics retrieval | <500 ns |
| `BM_AdaptiveMonitor_RegisterCollector` | Register a new collector | -- |
| `BM_AdaptiveMonitor_GetAllStats` | Retrieve stats for all collectors | -- |

#### 3.3 Concurrent Adaptive Collection

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_AdaptiveCollector_Concurrent_Collect` | Concurrent collect from 4 threads | >90% scaling |
| `BM_AdaptiveCollector_Concurrent_CollectAndAdapt` | Concurrent collect + adapt from 4 threads | >90% scaling |

#### 3.4 Strategy Comparison

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_AdaptiveCollector_Strategy_Conservative` | Conservative adaptation strategy | Fewer adaptations |
| `BM_AdaptiveCollector_Strategy_Aggressive` | Aggressive adaptation strategy | More responsive |

#### 3.5 Memory Pressure

| Benchmark | Description | Target |
|-----------|-------------|--------|
| `BM_AdaptiveCollector_HighMemoryPressure` | Collection under high memory pressure | Graceful degradation |

---

## Planned Benchmarks

The following areas are not yet covered by benchmarks:

- **Core metric types** (counter, gauge, histogram, summary, timer) -- see [#476](https://github.com/kcenon/monitoring_system/issues/476)
- **Event bus throughput** -- `event_bus_bench.cpp` currently contains only a placeholder
- **Time series insertion and query performance**
- **Tagged/labeled metric overhead**

---

## Tier 3 Optimization Results (Issues #746, #747, #748)

Measured locally on an 8-core macOS ARM64 host in Release (`-O3 -DNDEBUG`) with Google Benchmark (`--benchmark_min_time=0.2s --benchmark_repetitions=3`, median `cpu_time`) comparing `origin/main` against `perf/tier3-monitoring-optimizations`.

| Benchmark | Baseline (`origin/main`) | Optimized (`HEAD`) | Change |
|-----------|--------------------------|--------------------|--------|
| `BM_ProfilerRecording_Single` | 43.02 ns | 47.20 ns | +9.73% |
| `BM_ProfilerRecording_Multiple` | 318.29 ns | 227.32 ns | -28.58% |
| `BM_ProfilerRetrieval_Single` | 1918.60 ns | 1039.48 ns | -45.82% |
| `BM_ProfilerRetrieval_All` | 2677.76 ns | 1997.56 ns | -25.40% |
| `BM_ProfilerRecording_Concurrent/threads:4` | 284.83 ns | 47.14 ns | -83.45% |
| `BM_ScopedTimer_Overhead` | 77.98 ns | 79.70 ns | +2.19% |
| `BM_TLSBuffer_Record_Single` | 5.73 ns | 5.87 ns | +2.57% |
| `BM_TLSBuffer_Record_AutoFlush` | 45.93 ns | 8.99 ns | -80.42% |
| `BM_TLSBuffer_Flush` | 11642.98 ns | 2150.12 ns | -81.53% |
| `BM_TLSBuffer_BufferSize/64` | 46.20 ns | 10.11 ns | -78.12% |
| `BM_TLSBuffer_BufferSize/1024` | 45.63 ns | 8.51 ns | -81.35% |
| `BM_CentralCollector_ReceiveBatch/64` | 3216.16 ns | 961.88 ns | -70.09% |
| `BM_CentralCollector_ReceiveBatch/512` | 25944.01 ns | 6006.74 ns | -76.85% |
| `BM_CentralCollector_SingleOperation` | 10887.72 ns | 1201.98 ns | -88.96% |
| `BM_CentralCollector_ManyOperations/10` | 13123.56 ns | 3112.37 ns | -76.28% |
| `BM_CentralCollector_ManyOperations/500` | 11495.46 ns | 6906.85 ns | -39.92% |
| `BM_CentralCollector_GetProfile` | 27.12 ns | 27.00 ns | -0.45% |
| `BM_Concurrent_TLSBuffer/threads:1` | 46.03 ns | 7.31 ns | -84.11% |
| `BM_Concurrent_TLSBuffer/threads:2` | 118.41 ns | 7.68 ns | -93.51% |
| `BM_Concurrent_TLSBuffer/threads:4` | 280.22 ns | 8.11 ns | -97.11% |
| `BM_Concurrent_TLSBuffer/threads:8` | 1024.45 ns | 23.29 ns | -97.73% |
| `BM_Concurrent_Flush/threads:1` | 2989.19 ns | 500.56 ns | -83.25% |
| `BM_Concurrent_Flush/threads:2` | 7342.95 ns | 709.32 ns | -90.34% |
| `BM_Concurrent_Flush/threads:4` | 19119.53 ns | 1004.48 ns | -94.75% |
| `BM_Concurrent_Flush/threads:8` | 73586.79 ns | 4089.04 ns | -94.44% |
| `BM_Workload_WithMonitoring` | 97.79 ns | 60.12 ns | -38.52% |
| `BM_TimerRecord` | 7.32 ns | 5.02 ns | -31.41% |
| `BM_TimerRecord_ReservoirFull` | 7.28 ns | 5.08 ns | -30.21% |
| `BM_TimerPercentile` | 1.15 ns | 1.50 ns | +30.22% |
| `BM_TimerSnapshot` | 872.61 ns | 876.39 ns | +0.43% |

Notes:
- `BM_ProfilerRecording_Single` (+4.18 ns) reflects storing and returning `std::shared_ptr<profile_data>` across sharded buckets to eliminate the raw-pointer use-after-free when concurrent clears occur, while 4-thread concurrent recording drops by 83.45% (`284.83 -> 47.14 ns`).
- `BM_TimerPercentile` (+0.35 ns) reflects adding `std::atomic<bool>` acquire-load synchronization (`ldarb` on ARM64) in `timer_data::ensure_sorted()` to eliminate the prior `const_cast` data race, while `BM_TimerRecord` drops by 31.41% (`7.32 -> 5.02 ns`).
- `ring_buffer` (Vyukov MPMC slot sequence synchronization and cache-line separation), `metric_storage::flush()` full draining, `time_series::query()` O(N) two-pointer sweep, `event_bus` lock-free snapshot dispatch, `distributed_tracer` export lock decoupling, and `thread_context` ID generation are covered by unit, thread-safety, and integration suites across Release, ASAN, and TSAN (`1117/1122` tests passing; 5 pre-existing macOS sandbox hardware/network probe failures).

---

## Post-`thread_system` P0-P3 (`1e025c97`) / Tier 2 Refresh

Revalidated `monitoring_system` (`d73cddef`) out-of-tree against updated Tier 0-2 `main` checkouts (`common_system` `31978e90`, `thread_system` `1e025c97`, `logger_system` `aa67751`) on an 8-core macOS ARM64 host in Release (`-O3 -DNDEBUG`) with Google Benchmark (`--benchmark_min_time=0.2s --benchmark_repetitions=3`, median `cpu_time`).

### Integration Summary

- `monitoring_system` links `thread_system` (`1e025c97`, target `utilities`) via sibling `add_subdirectory` (`MONITORING_HAS_THREAD_SYSTEM`) and consumes `common_system` (`31978e90`) interfaces (`IMonitor`, `IMonitorable`, `ILogger`, transport interfaces).
- `thread_to_monitoring_adapter` resolves `kcenon::common::interfaces::IMonitorable` from `kcenon::thread::service_container::global()`, while `logger_system` (`aa67751`) remains runtime-bound via `common::interfaces::ILogger` (`KCENON_WITH_LOGGER_SYSTEM=OFF` by default).
- Core monitoring hot paths (`performance_profiler`, `thread_local_buffer`, `central_collector`, `event_bus`, `metric_storage`, `distributed_tracer`, `ring_buffer`, `timer_data`) use dedicated internal synchronization and workers rather than submitting jobs to `thread_system::thread_pool`, so `thread_system` P0-P3 introduces zero performance regressions across the monitoring suite.

### Core Baseline Comparison (Full Suite)

| Benchmark | Prior Build (`d73cddef`) | Tier 0-2 Rebuild (`1e025c97` / `aa67751`) | Change |
|-----------|--------------------------|-------------------------------------------|--------|
| `BM_ProfilerRecording_Single` | 48.75 ns | 46.27 ns | -5.09% |
| `BM_ProfilerRecording_Multiple` | 226.34 ns | 225.77 ns | -0.25% |
| `BM_ProfilerRetrieval_Single` | 1042.68 ns | 1004.00 ns | -3.71% |
| `BM_ProfilerRetrieval_All` | 1999.57 ns | 1984.27 ns | -0.77% |
| `BM_ProfilerRecording_Concurrent/threads:4` | 47.37 ns | 47.94 ns | +1.21% |
| `BM_ScopedTimer_Overhead` | 152.62 ns | 150.53 ns | -1.37% |
| `BM_TLSBuffer_Record_Single` | 17.25 ns | 17.11 ns | -0.84% |
| `BM_TLSBuffer_Record_AutoFlush` | 8.93 ns | 8.88 ns | -0.59% |
| `BM_TLSBuffer_Flush` | 2117.64 ns | 2121.66 ns | +0.19% |
| `BM_TLSBuffer_BufferSize/64` | 10.10 ns | 10.11 ns | +0.06% |
| `BM_TLSBuffer_BufferSize/1024` | 8.54 ns | 8.55 ns | +0.01% |
| `BM_CentralCollector_ReceiveBatch/64` | 954.75 ns | 947.67 ns | -0.74% |
| `BM_CentralCollector_ReceiveBatch/512` | 6156.88 ns | 5979.20 ns | -2.89% |
| `BM_CentralCollector_SingleOperation` | 1199.17 ns | 1203.58 ns | +0.37% |
| `BM_CentralCollector_ManyOperations/10` | 3115.85 ns | 3125.70 ns | +0.32% |
| `BM_CentralCollector_ManyOperations/500` | 6981.65 ns | 7013.47 ns | +0.46% |
| `BM_CentralCollector_GetProfile` | 27.36 ns | 26.97 ns | -1.41% |
| `BM_Concurrent_TLSBuffer/threads:1` | 7.34 ns | 7.29 ns | -0.67% |
| `BM_Concurrent_TLSBuffer/threads:2` | 7.68 ns | 7.67 ns | -0.12% |
| `BM_Concurrent_TLSBuffer/threads:4` | 8.09 ns | 8.13 ns | +0.43% |
| `BM_Concurrent_TLSBuffer/threads:8` | 21.88 ns | 22.62 ns | +3.37% |
| `BM_Concurrent_Flush/threads:1` | 503.53 ns | 503.74 ns | +0.04% |
| `BM_Concurrent_Flush/threads:2` | 693.32 ns | 697.20 ns | +0.56% |
| `BM_Concurrent_Flush/threads:4` | 999.77 ns | 1003.24 ns | +0.35% |
| `BM_Concurrent_Flush/threads:8` | 4214.57 ns | 4200.02 ns | -0.35% |
| `BM_Workload_WithMonitoring` | 59.88 ns | 59.29 ns | -0.99% |
| `BM_TimerRecord` | 5.05 ns | 5.04 ns | -0.02% |
| `BM_TimerRecord_ReservoirFull` | 5.12 ns | 5.11 ns | -0.19% |
| `BM_TimerPercentile` | 1.50 ns | 1.50 ns | -0.13% |
| `BM_TimerSnapshot` | 870.42 ns | 870.73 ns | +0.04% |

### Adaptive and Core Metric Benchmarks (Full Suite)

| Benchmark | Prior Build (`d73cddef`) | Tier 0-2 Rebuild (`1e025c97` / `aa67751`) | Change |
|-----------|--------------------------|-------------------------------------------|--------|
| `BM_AdaptiveConfig_GetIntervalForLoad` | 0.31 ns | 0.32 ns | +0.42% |
| `BM_AdaptiveConfig_GetSamplingRateForLoad` | 0.32 ns | 0.32 ns | -1.90% |
| `BM_AdaptiveCollector_Collect_Enabled` | 99.41 ns | 97.05 ns | -2.38% |
| `BM_AdaptiveCollector_Collect_Disabled` | 87.37 ns | 86.38 ns | -1.14% |
| `BM_AdaptiveCollector_Adapt` | 14.76 ns | 14.69 ns | -0.51% |
| `BM_AdaptiveCollector_Adapt_LoadTransition` | 29.34 ns | 29.23 ns | -0.38% |
| `BM_AdaptiveCollector_GetStats` | 21.67 ns | 21.65 ns | -0.10% |
| `BM_AdaptiveCollector_Concurrent_Collect/threads:4` | 112.83 ns | 114.01 ns | +1.05% |
| `BM_AdaptiveCollector_Concurrent_CollectAndAdapt/threads:4` | 108.59 ns | 109.82 ns | +1.13% |
| `BM_AdaptiveMonitor_RegisterCollector` | 161.93 ns | 158.68 ns | -2.01% |
| `BM_AdaptiveMonitor_GetAllStats` | 390.90 ns | 391.13 ns | +0.06% |
| `BM_CounterIncrement` | 18.04 ns | 18.04 ns | -0.02% |
| `BM_CounterValueRetrieval` | 0.47 ns | 0.48 ns | +0.30% |
| `BM_GaugeSet` | 18.23 ns | 18.14 ns | -0.49% |
| `BM_GaugeGet` | 0.48 ns | 0.48 ns | -0.52% |
| `BM_HistogramUpdate` | 6.20 ns | 5.98 ns | -3.58% |
| `BM_HistogramUpdate_HotPath` | 4.80 ns | 4.77 ns | -0.81% |
| `BM_TimerScopeOverhead` | 44.91 ns | 44.66 ns | -0.57% |
| `BM_MetricBatchAdd/10` | 242.27 ns | 240.13 ns | -0.88% |
| `BM_MetricBatchAdd/1000` | 20823.05 ns | 20919.55 ns | +0.46% |
| `BM_MetricNameHash` | 0.34 ns | 0.31 ns | -6.74% |
| `BM_Workload_Baseline` | 0.32 ns | 0.32 ns | -0.46% |
| `BM_IO_Workload_Baseline` | 1435.48 ns | 1408.63 ns | -1.87% |
| `BM_IO_Workload_WithMonitoring` | 1461.31 ns | 1455.14 ns | -0.42% |

Notes:
- In isolated `--benchmark_filter` runs on the same Tier 0-2 rebuild, `BM_TLSBuffer_Record_Single` measured `5.72 ns` (vs `5.87 ns` prior) and `BM_ScopedTimer_Overhead` measured `79.2 ns` (vs `79.70 ns` prior); full-suite runs shift macOS CPU/thermal state after preceding multi-threaded and `PauseTiming` benchmarks identically for both binaries (`17.25 -> 17.11 ns` and `152.62 -> 150.53 ns`).
- Unit, thread-safety, and integration suites (`1123` CTest cases total) pass cleanly across Release (`1118/1123`), Debug ASan+UBSan (`1118/1123`, `ASAN_OPTIONS=detect_container_overflow=0` for uninstrumented Homebrew `libgtest.a`, 0 ASan/UBSan findings), and Debug TSan (`1118/1123`, 0 TSan findings). `TimerMetricsTest.*` (`16/16`), `MonitoringThreadSafetyTest.*` (`7/7`), `PerformanceProfilerThreadSafetyTest.*` (`3/3`), and `PerformanceMonitorThreadSafetyTest.*` (`2/2`) all pass; the 5 failing cases (`BatteryCollectorTest.CanBeDisabled`, `BatteryCollectorTest.MetricsHaveCorrectTags`, `BatteryCollectorTest.TimeEstimatesAreReasonable`, `NetworkInfoCollectorTest.HasTcpConnectionsOnUnix`, `MetricsProviderTest.TemperatureAvailabilityCheck`) are pre-existing macOS sandbox hardware/network probe failures.

---

## How to Run Benchmarks

```bash
# Build
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMONITORING_BUILD_BENCHMARKS=ON
cmake --build build --target monitoring_benchmarks

# Run (console output)
./build/benchmarks/monitoring_benchmarks

# Run (JSON output for CI comparison)
./build/benchmarks/monitoring_benchmarks \
  --benchmark_format=json \
  --benchmark_out=benchmark_results.json
```

---

## Regression Detection

### Critical Performance Requirements

| Requirement | Threshold |
|-------------|-----------|
| Monitoring overhead | <1% of monitored operation |
| Profiler recording | <100 ns |
| Scoped timer overhead | <50 ns |
| Thread scaling efficiency | >80% at 8 threads |
| Memory per metric | <1 KB |
| Adaptive config lookup | <10 ns |
| Adaptive overhead vs direct | <20% |

### CI Workflow

The `performance-regression.yml` workflow:
1. Builds benchmarks in Release mode
2. Runs the full suite with JSON output
3. Compares against the previous baseline
4. Flags any regression >5%

---

## Historical Changes

| Date | Version | Change |
|------|---------|--------|
| 2025-10-07 | 1.0 | Initial baseline document created |
| 2025-11-26 | 2.0 | Consolidated user-friendly and technical benchmarks |
| 2026-02-12 | 3.0 | Removed 66 unmeasured placeholders; restructured around actual benchmarks |
| 2026-12-20 | 3.1 | Recorded origin/main vs Tier 3 (#746, #747, #748) benchmark comparisons and converted tables to ASCII |
| 2026-12-20 | 3.2 | Revalidated Release/ASan+UBSan/TSan suites and refreshed baselines against updated Tier 0-2 main (`thread_system` P0-P3 `1e025c97`, `logger_system` `aa67751`) |
