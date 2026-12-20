---
doc_id: "MON-PERF-006"
doc_title: "Baseline Performance Metrics"
doc_version: "1.1.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "PERF"
---

# Baseline Performance Metrics

> **SSOT**: This document is the single source of truth for **Baseline Performance Metrics**.

**Document Version**: 3.1
**Created**: 2025-10-07
**Updated**: 2026-12-20
**System**: monitoring_system
**Purpose**: Establish baseline performance metrics for regression detection

---

## Overview

This document defines the benchmark suite and performance targets for the monitoring_system. Actual measurement values are populated by the CI workflow (`benchmarks.yml`) on each benchmark run. Results are stored in `benchmark_results.json`.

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

## How to Run Benchmarks

```bash
# Build
cmake -B build -DCMAKE_BUILD_TYPE=Release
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

The `benchmarks.yml` workflow:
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
