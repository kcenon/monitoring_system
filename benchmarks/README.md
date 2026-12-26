# monitoring_system Performance Benchmarks

Phase 0, Task 0.2: Baseline Performance Benchmarking

## Overview

This directory contains comprehensive performance benchmarks for the monitoring_system, measuring:

- **Metric Collection**: Single log write performance (p50, p95, p99)
- **Event Publication**: Sustained logging performance (messages/sec)
- **File Collector Overhead**: Collector Overhead overhead and performance impact
- **System Resource Collection**: Asynchronous logging performance and queue behavior

## Building

### Prerequisites

```bash
# macOS (Homebrew)
brew install google-benchmark

# Ubuntu/Debian
sudo apt-get install libbenchmark-dev

# From source
git clone https://github.com/google/benchmark.git
cd benchmark
cmake -E make_directory build
cmake -E chdir build cmake -DBENCHMARK_DOWNLOAD_DEPENDENCIES=on -DCMAKE_BUILD_TYPE=Release ../
cmake --build build --config Release
sudo cmake --build build --config Release --target install
```

### Build Benchmarks

```bash
cd monitoring_system
cmake -B build -S . -DLOGGER_BUILD_BENCHMARKS=ON
cmake --build build

# Or use the build target
cd build
make monitoring_benchmarks
```

## Running Benchmarks

### Run All Benchmarks

```bash
./build/benchmarks/monitoring_benchmarks
```

### Run Specific Benchmark Categories

```bash
# Write latency benchmarks only
./build/benchmarks/monitoring_benchmarks --benchmark_filter=WriteLatency

# Event Publication benchmarks only
./build/benchmarks/monitoring_benchmarks --benchmark_filter=Event Publication

# Collector Overhead benchmarks only
./build/benchmarks/monitoring_benchmarks --benchmark_filter=Collector Overhead

# Async writer benchmarks only
./build/benchmarks/monitoring_benchmarks --benchmark_filter=Async
```

### Output Formats

```bash
# Console output (default)
./build/benchmarks/monitoring_benchmarks

# JSON output
./build/benchmarks/monitoring_benchmarks --benchmark_format=json

# CSV output
./build/benchmarks/monitoring_benchmarks --benchmark_format=csv

# Save to file
./build/benchmarks/monitoring_benchmarks --benchmark_format=json --benchmark_out=results.json
```

### Advanced Options

```bash
# Run for minimum time (for stable results)
./build/benchmarks/monitoring_benchmarks --benchmark_min_time=5.0

# Specify number of iterations
./build/benchmarks/monitoring_benchmarks --benchmark_repetitions=10

# Show all statistics
./build/benchmarks/monitoring_benchmarks --benchmark_report_aggregates_only=false
```

## Benchmark Categories

### 1. Metric Collection Benchmarks

**File**: `logger_write_bench.cpp`

Measures single log write performance:

- Null writer (measures logger overhead only)
- File writer (measures full file I/O)
- Different log levels (trace, debug, info, warning, error)
- Message formatting overhead (0, 1, 3, 10 arguments)
- Message size impact (50, 500, 5000 bytes)
- Memory allocation overhead

**Target Metrics**:
- Write latency: < 100μs (p99)
- File write latency: < 1ms (p99)

### 2. Event Publication Benchmarks

**File**: `logger_throughput_bench.cpp`

Measures sustained logging performance:

- Single-threaded throughput
- Multi-threaded throughput
- Burst throughput (log storms)
- Sustained throughput (long duration)
- Event Publication with variable message sizes
- Event Publication with log level filtering
- Contention under heavy multi-threaded load

**Target Metrics**:
- Event Publication: > 100k messages/sec (single-threaded)
- Multi-threaded scaling: near-linear up to 4 threads

### 3. Collector Overhead Benchmarks

**File**: `logger_rotation_bench.cpp`

Measures file rotation performance:

- Collector Overhead overhead time
- Write performance during rotation
- File size threshold accuracy
- Maximum files rotation behavior
- Concurrent rotation (multi-threaded)

**Target Metrics**:
- Collector Overhead overhead: < 10ms
- Minimal performance degradation during rotation

### 4. System Resource Collection Benchmarks

**File**: `logger_async_bench.cpp`

Measures asynchronous logging performance:

- Async vs sync throughput comparison
- Queue latency measurement
- Queue size impact
- Queue saturation behavior
- Multi-threaded async performance
- Flush overhead
- Variable message size handling

**Target Metrics**:
- Async queue latency: < 1ms (p99)
- Event Publication improvement: > 2x vs synchronous
- Queue saturation: graceful degradation

## Baseline Results

### Performance Baseline Documentation

This project maintains a comprehensive performance baseline document:

**[`docs/performance/BASELINE.md`](../docs/performance/BASELINE.md)**

This unified document contains:
- User-friendly performance summaries with actual measured results
- Detailed benchmark templates for regression detection
- CI baseline thresholds and technical specifications
- High-level metrics and feature validation

**All stakeholders** (users, developers, and CI/CD) should refer to this single source of truth for performance information.

### Recording Benchmark Results

**To be measured**: Run benchmarks and record results in `docs/performance/BASELINE.md`

Expected baseline ranges (to be confirmed):

| Metric | Target | Acceptable |
|--------|--------|------------|
| Metric Collection (null) | < 1μs | < 10μs |
| Metric Collection (file) | < 100μs | < 1ms |
| Event Publication (single) | > 100k msg/s | > 50k msg/s |
| Event Publication (4 threads) | > 300k msg/s | > 150k msg/s |
| Collector Overhead Overhead | < 10ms | < 50ms |
| Async Queue Latency | < 100μs | < 1ms |

## Interpreting Results

### Understanding Benchmark Output

```
---------------------------------------------------------------
Benchmark                         Time           CPU Iterations
---------------------------------------------------------------
BM_WriteLatency_Info          2456 ns       2455 ns     284891
```

- **Time**: Wall clock time per iteration
- **CPU**: CPU time per iteration
- **Iterations**: Number of times the benchmark was run

### Percentiles

For latency-sensitive benchmarks, focus on p95 and p99:

```bash
# Run with statistics
./build/benchmarks/monitoring_benchmarks --benchmark_enable_random_interleaving=true
```

### Comparison

To compare before/after performance:

```bash
# Baseline
./build/benchmarks/monitoring_benchmarks --benchmark_out=baseline.json --benchmark_out_format=json

# After changes
./build/benchmarks/monitoring_benchmarks --benchmark_out=after.json --benchmark_out_format=json

# Compare (requires benchmark tools)
compare.py baseline.json after.json
```

## CI Integration

Benchmarks are run in CI on every PR to detect performance regressions.

See `.github/workflows/performance-regression.yml` for configuration.

### Committed-baseline regression gate

In addition to the workflow-dispatch baseline snapshots, the CI job runs a
deterministic regression gate against a **version-controlled** baseline:

- **Baselines:** `benchmarks/baselines/<runner>.json` (Google Benchmark JSON),
  e.g. `benchmarks/baselines/ubuntu-24.04.json`.
- **Comparator:** `common_system/ci/perf/compare_benchmarks.py` (central A/B comparator).
- **Default policy:** `real_time` median regression threshold `10%`, deterministic counters `2%`.

Run it locally:

```bash
python3 ../common_system/ci/perf/compare_benchmarks.py \
  --base   benchmarks/baselines/ubuntu-24.04.json \
  --head   build/benchmarks/benchmark_results.json \
  --threshold-pct 10
```

Exit codes: `0` = no regression, `1` = regression detected, `2` = usage/IO
error. An empty current-results file is treated as inconclusive (exit `0`).

#### Updating the committed baseline

Update `benchmarks/baselines/<runner>.json` only for a **justified, reviewed**
performance change that has landed on the mainline:

1. Run the `Benchmarks` workflow (or the benchmarks locally on a comparable
   runner) and capture the `--benchmark_format=json` output.
2. Replace the relevant baseline file with the new numbers, preserving the
   `context.note` field.
3. Commit the baseline update alongside the change that justifies it and explain
   the delta in the PR description.

> The baseline values currently committed are seeded placeholders; refresh them
> from a real CI measurement before treating the gate as authoritative.

## Troubleshooting

### Google Benchmark Not Found

```bash
# Check installation
find /usr -name "*benchmark*" 2>/dev/null

# Try pkg-config
pkg-config --modversion benchmark

# Reinstall
brew reinstall google-benchmark  # macOS
```

### Build Errors

```bash
# Clean build
rm -rf build
cmake -B build -S . -DLOGGER_BUILD_BENCHMARKS=ON
cmake --build build -j8
```

### Unstable Results

```bash
# Increase minimum time
./build/benchmarks/monitoring_benchmarks --benchmark_min_time=10.0

# Disable CPU frequency scaling (Linux)
sudo cpupower frequency-set --governor performance
```

## Contributing

When adding new benchmarks:

1. Follow existing naming conventions (`BM_Category_SpecificTest`)
2. Use appropriate benchmark types (Fixture, Threaded, etc.)
3. Set meaningful labels and counters
4. Document target metrics in file header
5. Clean up resources in TearDown/after benchmark
6. Update this README with new benchmark description

## References

- [Google Benchmark Documentation](https://github.com/google/benchmark)
- [Benchmark Best Practices](https://github.com/google/benchmark/blob/main/docs/user_guide.md)
- [monitoring_system Architecture](../docs/ARCHITECTURE.md)

---

**Last Updated**: 2025-10-07
**Phase**: 0 - Foundation and Tooling
**Status**: Baseline measurement in progress
