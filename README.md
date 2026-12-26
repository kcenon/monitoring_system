[![CI](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml)
[![Static Analysis](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml)
[![Documentation](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml)

# Monitoring System

**Status: active** | **Latest published release:** [v0.1.0](https://github.com/kcenon/monitoring_system/releases/tag/v0.1.0) (version `2.0.0` staged, untagged)

> **Language:** **English** | [한국어](README.kr.md)

## Overview

`monitoring_system` is a C++20 observability library in the [kcenon](https://github.com/kcenon) ecosystem providing metrics collection with bounded metric cardinality (`#729`, `#732`), distributed tracing (W3C Trace Context / OpenTelemetry export), health monitoring, alerting, and reliability patterns (circuit breakers, retries) with `Result<T>` error handling.

Benchmark suites, baseline measurements, and methodology are maintained in [docs/BENCHMARKS.md](docs/BENCHMARKS.md) and [docs/performance/BASELINE.md](docs/performance/BASELINE.md); collector implementation status is tracked in [docs/SUPPORT_STATUS.md](docs/SUPPORT_STATUS.md).

## Key Features

- **Metrics & Collectors**: Pluggable collector factory (`metric_factory`), system/CPU/memory/disk/network collectors, ring-buffer and time-series storage with `create()` factories and enforced cardinality limits, and optional hardware/container plugins.
- **Distributed Tracing**: `distributed_tracer` (`global_tracer()`) with W3C `traceparent` context propagation, span lifecycle management, and optional OTLP/gRPC export (`MONITORING_WITH_GRPC=ON`).
- **Health & Reliability**: `health_monitor`, alert rule evaluation, circuit breakers, and `common_system` `IMonitor` adapters (`make_monitor_adapter()` returning `Result<std::shared_ptr<IMonitor>>`).
- **Zero-Asio Network Transports**: Migrated to `network_system` v1.0.0 facades (`#727`).
- **C++20 Modules (Experimental)**: Optional `kcenon::monitoring_modules` target (`MONITORING_ENABLE_MODULES=ON`, CMake 3.28+).

## Quick Start

### Requirements

| Dependency | Version | Required | Notes |
|------------|---------|----------|-------|
| C++20 Compiler | GCC 13+ / Clang 17+ / Apple Clang 15+ / MSVC 2022+ | Yes | Verified on Ubuntu 24.04, macOS 15, Windows 2022 |
| CMake | 3.20+ | Yes | 3.28+ for C++20 modules |
| [common_system](https://github.com/kcenon/common_system) | latest | Yes | Foundation `Result<T>`, `IMonitor`, concepts |
| [thread_system](https://github.com/kcenon/thread_system) | latest | Yes | Thread pool and scheduling |
| [logger_system](https://github.com/kcenon/logger_system) | latest | Optional | Structured logging integration |
| [network_system](https://github.com/kcenon/network_system) | latest | Optional | Remote transport exporters |

### Installation via vcpkg

Configure the [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry) in `vcpkg-configuration.json`, then install:

```bash
vcpkg install kcenon-monitoring-system
```

In your `CMakeLists.txt` (works identically with `find_package`, `FetchContent`, or `add_subdirectory`):

```cmake
find_package(monitoring_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE monitoring_system::monitoring_system)
```

### Building from Source

```bash
git clone https://github.com/kcenon/monitoring_system.git
cd monitoring_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Basic Usage Example

```cpp
#include <kcenon/monitoring/core/performance_monitor.h>
#include <kcenon/monitoring/tracing/distributed_tracer.h>
#include <kcenon/monitoring/health/health_monitor.h>

#include <iostream>

using namespace kcenon::monitoring;

int main() {
    performance_monitor monitor("my_service");
    monitor.set_enabled(true);

    auto& tracer = global_tracer();
    auto span_result = tracer.start_span("main_operation", "my_service");
    if (!span_result) {
        std::cerr << "Failed to start trace: " << span_result.error().message << "\n";
        return 1;
    }
    auto span = span_result.value();
    span->tags["operation.type"] = "batch_processing";

    {
        auto timer = monitor.time_operation("processing");
        for (int i = 0; i < 1000; ++i) {
            monitor.record_counter("items_processed", 1.0);
        }
    }

    if (auto snapshot = monitor.collect(); snapshot.is_ok()) {
        if (auto count = snapshot.value().get_metric("items_processed")) {
            std::cout << "Processed: " << *count << "\n";
        }
    }

    tracer.finish_span(span);
    return 0;
}
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MONITORING_BUILD_TESTS` | `ON` | Build unit tests |
| `MONITORING_BUILD_INTEGRATION_TESTS` | `ON` | Build integration tests |
| `MONITORING_BUILD_EXAMPLES` | `ON` | Build example applications |
| `MONITORING_BUILD_BENCHMARKS` | `OFF` | Build benchmark targets |
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | Required `common_system` integration |
| `KCENON_WITH_THREAD_SYSTEM` | `ON` | `thread_system` executor integration |
| `KCENON_WITH_LOGGER_SYSTEM` | `OFF` | Optional `logger_system` integration |
| `KCENON_WITH_NETWORK_SYSTEM` | `OFF` | Optional `network_system` exporter integration |
| `MONITORING_WITH_GRPC` | `OFF` | Optional gRPC support for OTLP trace export |
| `MONITORING_ENABLE_MODULES` | `OFF` | Build experimental C++20 module target (`kcenon::monitoring_modules`) |
| `MONITORING_BUILD_HARDWARE_PLUGIN` | `OFF` | Build hardware monitoring plugin (`kcenon::monitoring_hardware_plugin`) |
| `MONITORING_BUILD_CONTAINER_PLUGIN` | `OFF` | Build container monitoring plugin (`kcenon::monitoring_container_plugin`) |
| `MONITORING_ENABLE_ASAN` / `MONITORING_ENABLE_TSAN` / `MONITORING_ENABLE_UBSAN` | `OFF` | Enable sanitizer instrumentation (ASan and TSan are mutually exclusive) |

## Ecosystem Integration

`monitoring_system` sits at **Tier 3** of the 14-repository kcenon C++20 ecosystem. It requires `common_system` (Tier 0) and `thread_system` (Tier 1), and optionally integrates `logger_system` (Tier 2) and `network_system` (Tier 4). Downstream optional consumers include `database_system`, `messaging_system`, `pacs_system`, `pacs_bridge`, and `dicom_viewer`.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/diagrams/ecosystem-self.svg">
  <img src="docs/assets/diagrams/ecosystem-self.svg" alt="kcenon 14-repository ecosystem topology highlighting monitoring_system">
</picture>

See [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) for the dependency matrix and [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md) for the full 14-repository catalog.

## API Stability

Version `2.0.0` is staged on `main` (untagged; latest published release is `v0.1.0`). Public factory constructors use `create()` returning `kcenon::common::Result<T>`, and `monitoring_system::monitoring_system` is the canonical CMake target.

## Documentation

| Document | Description |
|----------|-------------|
| [Getting Started](docs/GETTING_STARTED.md) | Setup, build options, and first metrics collector |
| [Architecture](docs/ARCHITECTURE.md) | Subsystem architecture and collector lifecycle |
| [API Reference](docs/API_REFERENCE.md) | Core, collector, alert, and exporter APIs |
| [Support Status](docs/SUPPORT_STATUS.md) | Collector support matrix and platform coverage |
| [Plugin Architecture](docs/plugin_architecture.md) | Hardware and container plugin development |
| [Benchmarks](docs/BENCHMARKS.md) | Reproducible benchmark suites and methodology |
| [Baseline Metrics](docs/performance/BASELINE.md) | Verified local Release/ASan/TSan performance baselines |
| [Known Issues](docs/KNOWN_ISSUES.md) | Current limitations and sanitizer notes |
| [SOUP Compliance](docs/SOUP.md) | IEC 62304 third-party software provenance |
| [Changelog](CHANGELOG.md) | Release history and staged `2.0.0` changes |
| [Documentation Index](docs/README.md) | Full documentation registry |

## Contributing & License

Contributions are welcome via Pull Request; see [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) and [GitHub Issues](https://github.com/kcenon/monitoring_system/issues).

Licensed under the Apache-2.0 WITH LLVM-exception license — see [LICENSE](LICENSE) for details.
