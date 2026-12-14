[![CI](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml)
[![Static Analysis](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml)
[![codecov](https://codecov.io/gh/kcenon/monitoring_system/branch/main/graph/badge.svg)](https://codecov.io/gh/kcenon/monitoring_system)
[![Documentation](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml)
[![License](https://img.shields.io/github/license/kcenon/monitoring_system)](https://github.com/kcenon/monitoring_system/blob/main/LICENSE)

# Monitoring System

**Status: active** | **Latest published release:** [v0.1.0](https://github.com/kcenon/monitoring_system/releases/tag/v0.1.0) (version `1.0.0` staged, untagged)

> **Language:** **English** | [한국어](README.kr.md)

## Table of Contents

- [Overview](#overview)
- [Requirements](#requirements)
- [Ecosystem Integration](#ecosystem-integration)
- [Quick Start](#quick-start)
- [Core Features](#core-features)
- [Performance Highlights](#performance-highlights)
- [Collector Factory](#collector-factory)
- [Architecture Overview](#architecture-overview)
- [Examples](#examples)
- [Platform Support](#platform-support)
- [C++20 Module Support](#c20-module-support)
- [Documentation](#documentation)
- [CMake Integration](#cmake-integration)
- [Configuration](#configuration)
- [Testing](#testing)
- [API Stability (v1.0)](#api-stability-v10)
- [Production Quality](#production-quality)
- [Support & Contributing](#support--contributing)
- [License](#license)

## Overview

Modern C++20 observability platform with comprehensive monitoring, distributed tracing, and reliability capabilities for high-performance applications. Built with a modular, interface-based architecture for seamless ecosystem integration.

**Key Value Proposition**:
- **Performance Excellence**: 10M+ metric operations/sec, <50ns context propagation
- **Reliable Design**: Thread-safe design, comprehensive error handling, circuit breakers
- **Developer Productivity**: Intuitive API, rich telemetry, modular components
- **Enterprise-Ready**: Distributed tracing, health monitoring, reliability patterns

**Latest Status**: ✅ All CI/CD pipelines green, 1,118 test cases across 55 suites passing (100% pass rate)

---

## Requirements

| Dependency | Version | Required | Description |
|------------|---------|----------|-------------|
| C++20 Compiler | GCC 13+ / Clang 17+ / MSVC 2022+ / Apple Clang 14+ | Yes | Higher requirements due to thread_system dependency |
| CMake | 3.20+ | Yes | Build system |
| [common_system](https://github.com/kcenon/common_system) | 0.2.0 via overlay/vcpkg port, or exact source tag/commit recorded in SBOM | Yes | Common interfaces (IMonitor, Result<T>) |
| [thread_system](https://github.com/kcenon/thread_system) | 0.3.0 via overlay/vcpkg port, or exact source tag/commit recorded in SBOM | Yes | Thread pool and async operations |
| [logger_system](https://github.com/kcenon/logger_system) | 0.1.0 when `logging` is enabled, or exact source tag/commit recorded in SBOM | Optional | Logging capabilities |

> **Note**: Although monitoring_system itself only requires C++20, the minimum compiler versions are GCC 13+ / Clang 17+ due to a transitive dependency on [thread_system](https://github.com/kcenon/thread_system), which requires these versions. See [common_system#454](https://github.com/kcenon/common_system/issues/454) for details.

### Dependency Flow

```
monitoring_system
├── common_system (required)
├── thread_system (required)
│   └── common_system
└── logger_system (optional)
    └── common_system
```

### Feature and Build-Path Provenance

| Path | Activation | Dependencies | Provenance Rule |
|------|------------|--------------|-----------------|
| Default root package | `vcpkg install kcenon-monitoring-system` | `kcenon-common-system`, `kcenon-thread-system` | Resolve through the pinned vcpkg baseline `c4af3593e1f1aa9e14a560a09e45ea2cb0dfd74d` and the package versions documented in `docs/guides/VCPKG_OVERLAY_PORTS.md` |
| Logging integration | `kcenon-monitoring-system[logging]` or `-DMONITORING_WITH_LOGGER_SYSTEM=ON` | `kcenon-logger-system` | Use port version `0.1.0` when installed from vcpkg/overlay; for source builds record the exact git tag or commit SHA in the SBOM |
| gRPC transport | `kcenon-monitoring-system[grpc]` or `-DMONITORING_WITH_GRPC=ON` | `grpc`, `protobuf` | Use `vcpkg.json` override versions (`grpc` `1.51.1`, `protobuf` `3.21.12`) |
| Network export path | `-DMONITORING_WITH_NETWORK_SYSTEM=ON` | `network_system` | Source-resolved integration only; release SBOMs must record the exact git tag or commit SHA because the root manifest does not pin a package version |

### Building with Dependencies

```bash
# Clone all dependencies
git clone https://github.com/kcenon/common_system.git
git clone https://github.com/kcenon/thread_system.git
git clone https://github.com/kcenon/logger_system.git
git clone https://github.com/kcenon/monitoring_system.git

# Build monitoring_system
cd monitoring_system
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

📖 **[Quick Start Guide →](docs/guides/QUICK_START.md)** | **[빠른 시작 가이드 →](docs/guides/QUICK_START.kr.md)**

---

## 🔗 Ecosystem Integration

Part of a modular C++ ecosystem with clean interface boundaries:

**Dependencies**:
- **[common_system](https://github.com/kcenon/common_system)**: Core interfaces (IMonitor, ILogger, Result<T>), provenance `0.2.0` or exact source revision
- **[thread_system](https://github.com/kcenon/thread_system)**: Threading primitives (required), provenance `0.3.0` or exact source revision
- **[logger_system](https://github.com/kcenon/logger_system)**: Logging capabilities (optional), provenance `0.1.0` or exact source revision
- **[network_system](https://github.com/kcenon/network_system)**: HTTP transport backend for exporter paths enabled via `MONITORING_WITH_NETWORK_SYSTEM`, source revision must be captured in SBOM

**Integration Pattern**:
```
common_system (interfaces) ← monitoring_system implements IMonitor
                          ↖ optional: inject ILogger at runtime
```

**Benefits**: Interface-only dependencies, independent compilation, runtime DI, clean separation

📖 [Complete Ecosystem Integration Guide →](docs/ECOSYSTEM.md) | [kcenon Ecosystem Overview →](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)

---

## Quick Start

### Installation

```bash
# Clone the repository
git clone https://github.com/kcenon/monitoring_system.git
cd monitoring_system

# Configure and build
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

# Run tests
./build/tests/monitoring_system_tests

# Run examples
./build/examples/basic_monitoring_example
```

### Basic Usage

```cpp
#include <kcenon/monitoring/core/performance_monitor.h>
#include <kcenon/monitoring/tracing/distributed_tracer.h>
#include <kcenon/monitoring/health/health_monitor.h>

using namespace monitoring_system;

int main() {
    // 1. Create monitoring components
    performance_monitor monitor("my_service");
    auto& tracer = global_tracer();
    health_monitor health;

    // 2. Enable metrics collection
    monitor.enable_collection(true);

    // 3. Start distributed trace
    auto span_result = tracer.start_span("main_operation", "service");
    if (!span_result) {
        std::cerr << "Failed to start trace: " << span_result.error().message << "\n";
        return -1;
    }
    auto span = span_result.value();
    span->set_tag("operation.type", "batch_processing");

    // 4. Monitor operations
    auto timer = monitor.start_timer("processing");
    for (int i = 0; i < 1000; ++i) {
        monitor.increment_counter("items_processed");
        // ... your processing logic ...
    }

    // 5. Collect metrics
    auto snapshot = monitor.collect();
    if (snapshot) {
        std::cout << "CPU: " << snapshot.value().get_metric("cpu_usage") << "%\n";
        std::cout << "Processed: " << snapshot.value().get_metric("items_processed") << "\n";
    }

    // 6. Finish trace
    tracer.finish_span(span);
    tracer.export_traces();

    return 0;
}
```

📖 [Complete Quick Start Guide →](docs/guides/QUICK_START.md)

---

## Core Features

- **Performance Monitoring**: Real-time metrics (counters, gauges, histograms) - 10M+ ops/sec
- **Distributed Tracing**: Request flow tracking across services - 2.5M spans/sec
- **Health Monitoring**: Service health checks and dependency validation - 500K checks/sec
- **Alert Pipeline**: Threshold, rate-of-change, and anomaly-based alerting with flexible notification routing
- **Error Handling**: Robust Result<T> pattern for type-safe error management
- **Dependency Injection**: Complete DI container with lifecycle management
- **Circuit Breakers**: Automatic failure detection and recovery
- **Storage Backends**: Memory, file, and time-series storage options
- **Thread-Safe**: Concurrent operations with atomic counters and locks

📚 [Detailed Features →](docs/FEATURES.md)

---

## Performance Highlights

*Benchmarked on Apple M1 (8-core) @ 3.2GHz, 16GB RAM, macOS Sonoma*

| Operation | Throughput | Latency (P95) | Memory |
|-----------|------------|---------------|--------|
| **Counter Operations** | 10.5M ops/sec | 120 ns | <1MB |
| **Span Creation** | 2.5M spans/sec | 580 ns | 384 bytes/span |
| **Health Checks** | 520K checks/sec | 2.85 μs | <3MB |
| **Context Propagation** | 15M ops/sec | <50 ns | Thread-local |

**Platform**: Apple M1 @ 3.2GHz

### Industry Comparison

| Solution | Counter Ops/sec | Memory | Features |
|----------|-----------------|--------|----------|
| **Monitoring System** | 10.5M | <5MB | Full observability |
| Prometheus Client | 2.5M | 15MB | Metrics only |
| OpenTelemetry | 1.8M | 25MB | Complex API |

⚡ [Full Benchmarks →](docs/BENCHMARKS.md)

---

## Collector Factory

The monitoring system includes a unified **MetricFactory** for standardized collector creation and configuration:

```cpp
#include <kcenon/monitoring/factory/builtin_collectors.h>

// Register all built-in collectors (call once at startup)
kcenon::monitoring::register_builtin_collectors();

// Create collectors via factory
auto& factory = kcenon::monitoring::metric_factory::instance();
auto result = factory.create("system_resource_collector", {{"enabled", "true"}});

if (result) {
    auto& collector = result.collector;
    // Use collector...
}

// Register custom collectors
factory.register_collector("my_collector", []() {
    return std::make_unique<my_custom_collector>();
});
```

**Features**:
- Type-safe configuration parsing via `config_parser`:
  - Basic types: `get<bool>`, `get<int>`, `get<double>`, `get<std::string>`
  - Validation: `get_clamped`, `get_enum`, `get_matching`, `get_validated`
  - Advanced: `get_duration` (with ms/s/m/h suffixes), `get_list` (comma-separated)
- Thread-safe singleton factory pattern
- Support for plugin, CRTP, and standalone collector types
- Consistent error handling and initialization

📖 [Factory API Reference →](docs/API_REFERENCE.md#metric-factory)

> **Support status**: Not every collector, plugin, or exporter is production-ready.
> Before integrating a component, check the code-verified classification in
> [Component Support Status](docs/SUPPORT_STATUS.md) — it distinguishes
> `production`, `experimental`, and `test-only` components.

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────────┐
│                     Monitoring System                           │
├─────────────────────────────────────────────────────────────────┤
│ Core Components                                                 │
├─────────────────────┬───────────────────┬───────────────────────┤
│ Performance Monitor │ Distributed Tracer │ Health Monitor        │
│ • Metrics Collection│ • Span Management  │ • Service Checks      │
│ • Profiling Data    │ • Context Propagation│ • Dependency Tracking│
│ • Aggregation       │ • Trace Export     │ • Recovery Policies   │
└─────────────────────┴───────────────────┴───────────────────────┘
```

**Key Characteristics**:
- **Interface-Driven Design**: Clean separation via abstract interfaces
- **Modular Components**: Pluggable storage, tracers, and health checkers
- **Zero Circular Dependencies**: Interface-only dependencies via common_system
- **Production Grade**: 100% test pass rate, <10% overhead

🏗️ [Architecture Guide →](docs/ARCHITECTURE.md)

---

## Examples

### Sample Applications

| Example | Description |
|---------|-------------|
| [basic_monitoring_example](examples/basic_monitoring_example.cpp) | Basic metric collection and reporting |
| [alert_pipeline_example](examples/alert_pipeline_example.cpp) | Alert trigger and notification pipeline |
| [custom_metric_types_example](examples/custom_metric_types_example.cpp) | Defining custom metric types |
| [distributed_tracing_example](examples/distributed_tracing_example.cpp) | Distributed tracing integration |
| [platform_metrics_example](examples/platform_metrics_example.cpp) | Platform-specific metric collection |
| [production_monitoring_example](examples/production_monitoring_example.cpp) | Production-ready monitoring setup |
| [otlp_export_example](examples/otlp_export_example.cpp) | OpenTelemetry Protocol export |
| [plugin_example](examples/plugin_example/) | Custom collector plugin development |

### Running Examples

```bash
cmake -B build -DMONITORING_BUILD_EXAMPLES=ON
cmake --build build
./build/examples/basic_monitoring_example
```

---

## Platform Support

### Supported Platforms

| Platform | Compilers | Status |
|----------|-----------|--------|
| **Linux** | GCC 13+, Clang 17+ | ✅ Fully supported |
| **macOS** | Apple Clang 14+ | ✅ Fully supported |
| **Windows** | MSVC 2022+ | ✅ Fully supported |

### Architecture Support

| Architecture | Status |
|--------------|--------|
| x86-64 | ✅ Fully supported |
| ARM64 (Apple Silicon) | ✅ Fully supported |

---

## C++20 Module Support

Monitoring System provides C++20 module support as an alternative to the header-based interface.

### Requirements for Modules

- **CMake 3.28+**
- **Clang 16+, GCC 14+, or MSVC 2022 17.4+**
- **common_system** with module support

### Building with Modules

```bash
cmake -B build -DMONITORING_ENABLE_MODULES=ON
cmake --build build
```

### Using Modules

```cpp
import kcenon.monitoring;

int main() {
    // Use monitoring components directly
    auto monitor = kcenon::monitoring::create_monitor();
    monitor->collect_metrics();
}
```

### Module Structure

| Module | Contents |
|--------|----------|
| `kcenon.monitoring` | Primary module (imports all sub-modules) |
| `kcenon.monitoring.core` | Core monitoring infrastructure |
| `kcenon.monitoring.collectors` | Metric collector implementations |
| `kcenon.monitoring.adaptive` | Adaptive monitoring strategies |

> **Note**: C++20 modules are experimental. The header-based interface remains the primary API.

---

## Documentation

### Getting Started
- 📖 [Quick Start Guide](docs/guides/QUICK_START.md) - Comprehensive usage guide
- 🚀 [Quick Start Examples](examples/) - Working code examples
- 🔧 [Integration Guide](docs/guides/INTEGRATION.md) - Ecosystem integration

### Core Documentation
- 📘 [API Reference](docs/API_REFERENCE.md) - Complete API documentation
- 📚 [Features](docs/FEATURES.md) - Detailed feature descriptions
- ⚡ [Benchmarks](docs/BENCHMARKS.md) - Performance metrics and comparisons
- 🏗️ [Architecture](docs/ARCHITECTURE.md) - System design and patterns
- 📦 [Project Structure](docs/PROJECT_STRUCTURE.md) - File organization

### Advanced Topics
- ✅ [Best Practices](docs/guides/BEST_PRACTICES.md) - Usage recommendations
- 🔍 [Troubleshooting](docs/guides/TROUBLESHOOTING.md) - Common issues and solutions
- 📋 [FAQ](docs/guides/FAQ.md) - Frequently asked questions
- 🔄 [Migration Guide](docs/advanced/MIGRATION_GUIDE_V2.md) - Version migration

### Development
- 🤝 [Contributing](docs/contributing/CONTRIBUTING.md) - Contribution guidelines
- 🏆 [Production Quality](docs/PRODUCTION_QUALITY.md) - CI/CD and quality metrics
- 📊 [Performance Baselines](docs/performance/BASELINE.md) - Regression thresholds
- 📜 [Changelog](CHANGELOG.md) - Version history
- 🔒 [Security Policy](SECURITY.md) - Security reporting
- 📏 [Code of Conduct](CODE_OF_CONDUCT.md) - Community guidelines
- 📑 [Traceability](docs/TRACEABILITY.md) - Feature-Test-Module mapping

### Compliance
- 📋 [ISO/IEC 27001 and 20000 Mapping](docs/compliance/iso-mapping.md) - Which features help satisfy which clauses (and what remains the operator's responsibility)

---

## CMake Integration

### Add as Subdirectory

```cmake
# Add monitoring system
add_subdirectory(monitoring_system)
target_link_libraries(your_target PRIVATE monitoring_system::monitoring_system)

# Optional: Add ecosystem integration
add_subdirectory(thread_system)
add_subdirectory(logger_system)

target_link_libraries(your_target PRIVATE
    monitoring_system
    thread_system::interfaces
    logger_system
)
```

### Using FetchContent

```cmake
include(FetchContent)

FetchContent_Declare(
    monitoring_system
    GIT_REPOSITORY https://github.com/kcenon/monitoring_system.git
    GIT_TAG v0.1.0 # Pin to a specific release tag; do NOT use main
)

FetchContent_MakeAvailable(monitoring_system)

target_link_libraries(your_target PRIVATE monitoring_system::monitoring_system)
```

### Build Options

```bash
# Build with tests and examples
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DMONITORING_BUILD_TESTS=ON \
  -DMONITORING_BUILD_EXAMPLES=ON \
  -DMONITORING_BUILD_BENCHMARKS=OFF

# Enable ecosystem integration
cmake -B build \
  -DMONITORING_WITH_COMMON_SYSTEM=ON \
  -DMONITORING_WITH_THREAD_SYSTEM=ON \
  -DMONITORING_WITH_LOGGER_SYSTEM=ON
```

---

## Configuration

### Runtime Configuration

```cpp
// Configure monitoring
monitoring_config config;
config.enable_performance_monitoring = true;
config.enable_distributed_tracing = true;
config.sampling_rate = 0.1;  // 10% sampling
config.max_trace_duration = std::chrono::seconds(30);

// Configure storage
auto storage = std::make_unique<memory_storage>(memory_storage_config{
    .max_entries = 10000,
    .retention_period = std::chrono::hours(1)
});

// Create monitor with config
auto monitor = create_monitor(config, std::move(storage));
```

---

## Testing

```bash
# Run all tests
cmake --build build --target monitoring_system_tests
./build/tests/monitoring_system_tests

# Run specific test suites
./build/tests/monitoring_system_tests --gtest_filter="*DI*"
./build/tests/monitoring_system_tests --gtest_filter="*Performance*"

# Generate coverage report
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DMONITORING_ENABLE_COVERAGE=ON
cmake --build build
./build/tests/monitoring_system_tests
make coverage
```

**Test Status**: ✅ 1,118 test cases across 55 suites passing (100% pass rate)

**Test Coverage**:
- Line Coverage: 87.3%
- Function Coverage: 92.1%
- Branch Coverage: 78.5%

---

## API Stability

The public API targets [Semantic Versioning](https://semver.org/) stabilization for the upcoming `v1.0.0` release (latest tagged release: `v0.1.0`):

- **Patch releases** (1.0.x): Bug fixes only, no API changes.
- **Minor releases** (1.x.0): Backward-compatible additions; existing code continues to compile.
- **Major releases** (2.0.0): Reserved for breaking changes, with a deprecation cycle in the prior minor series.

### Stable Public Interfaces

| Component | Header | Guarantee |
|-----------|--------|-----------|
| `performance_monitor` | `core/performance_monitor.h` | Stable |
| `distributed_tracer` | `tracing/distributed_tracer.h` | Stable |
| `central_collector` | `core/central_collector.h` | Stable |
| `metric_factory` | `factory/metric_factory.h` | Stable |
| `health_monitor` | `health/health_monitor.h` | Stable |
| `circuit_breaker` | `reliability/circuit_breaker.h` | Stable |
| `ring_buffer` | `utils/ring_buffer.h` | Stable |
| `metric_storage` | `utils/metric_storage.h` | Stable |
| `time_series_buffer` | `utils/time_series_buffer.h` | Stable |

### Construction API

Public utility types now provide `create()` static factory methods that return `Result<T>` instead of throwing on invalid arguments. The throwing constructors are **deprecated** and will be removed in a future major release.

```cpp
// Preferred (v1.0+)
ring_buffer_config cfg;
cfg.capacity = 1024;
auto result = ring_buffer<double>::create(cfg);
if (result.is_err()) { /* handle error */ }

// Deprecated — still works but will be removed in v2.0
ring_buffer<double> buf(cfg); // may throw
```

### CMake Target

The stable CMake export target is `monitoring_system::monitoring_system`.

---

## Production Quality

### Quality Grades

| Aspect | Grade | Status |
|--------|-------|--------|
| **Thread Safety** | A- | ✅ TSan clean, 0 data races |
| **Resource Management** | A | ✅ ASan clean, 0 leaks |
| **Error Handling** | A- | ✅ Result<T> pattern, 95% complete |
| **Test Coverage** | A | ✅ 1,118 test cases, 100% pass rate |
| **CI/CD** | A | ✅ Multi-platform, all green |

### CI/CD Validation

**Platforms Tested**:
- Linux (Ubuntu 22.04): GCC 13+, Clang 17+
- macOS (macOS 12+): Apple Clang 14+
- Windows (Server 2022): MSVC 2022+

**Sanitizers**:
- ✅ AddressSanitizer: 0 leaks, 0 errors
- ✅ ThreadSanitizer: 0 data races
- ✅ UndefinedBehaviorSanitizer: 0 issues

**Static Analysis**:
- `clang-tidy` and `cppcheck` run in baseline-collection mode; the current warning count is published in `docs/performance/STATIC_ANALYSIS_BASELINE.md`.

🏆 [Production Quality Metrics →](docs/PRODUCTION_QUALITY.md)

---

## Real-World Use Cases

**Ideal Applications**:
- **Microservices**: Distributed tracing and service health monitoring
- **High-Frequency Trading**: Ultra-low latency performance monitoring
- **Real-Time Systems**: Continuous health checks and circuit breaker protection
- **Web Applications**: Request tracing and bottleneck identification
- **IoT Platforms**: Resource usage monitoring and reliability patterns

---

## Ecosystem Integration

### Ecosystem Dependency Map

Solid arrows = required ecosystem dependencies; dashed arrows = optional or integration-mode dependencies.

```mermaid
graph TD
    common["Tier 0: common_system"]
    thread["Tier 1: thread_system"]
    container["Tier 1: container_system"]
    logger["Tier 2: logger_system"]
    monitoring["Tier 3: monitoring_system"]
    database["Tier 3: database_system"]
    network["Tier 4: network_system (Zero-Asio)"]
    messaging["Tier 5: messaging_system (experimental)"]
    file_trans["Tier 5: file_trans_system"]
    pacs["Tier 5: pacs_system"]
    bridge["Tier 6: pacs_bridge"]
    viewer["Tier 6: dicom_viewer"]

    thread --> common
    container --> common
    logger --> common
    logger -.-> thread
    monitoring --> common
    monitoring --> thread
    monitoring -.-> logger
    monitoring -.-> network
    database --> common
    database -.-> thread
    database -.-> container
    database -.-> logger
    database -.-> monitoring
    network --> common
    network --> thread
    messaging --> common
    messaging --> thread
    messaging --> container
    messaging -.-> network
    messaging -.-> logger
    messaging -.-> monitoring
    messaging -.-> database
    file_trans --> common
    file_trans --> thread
    file_trans --> container
    file_trans --> network
    file_trans -.-> logger
    pacs --> common
    pacs --> thread
    pacs --> container
    pacs --> logger
    pacs --> network
    pacs -.-> database
    pacs -.-> monitoring
    bridge -.-> pacs
    bridge -.-> messaging
    bridge -.-> network
    viewer --> pacs
```

> **Ecosystem reference**:
> - [common_system](https://github.com/kcenon/common_system) — Tier 0: `IMonitor` interface and `Result<T>` pattern (required dependency)
> - [thread_system](https://github.com/kcenon/thread_system) — Tier 1: Thread pool for async metric collection (required dependency)
> - [logger_system](https://github.com/kcenon/logger_system) — Tier 2: Logging integration (optional dependency)
> - [network_system](https://github.com/kcenon/network_system) — Tier 4: HTTP transport for exporters (optional dependency)
> - Optional consumers: [database_system](https://github.com/kcenon/database_system), [messaging_system](https://github.com/kcenon/messaging_system), [pacs_system](https://github.com/kcenon/pacs_system), [pacs_bridge](https://github.com/kcenon/pacs_bridge), [dicom_viewer](https://github.com/kcenon/dicom_viewer)
> - Full ecosystem documentation: [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) | [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)

This monitoring system integrates seamlessly with other KCENON systems:

```cpp
// With thread_system integration
#include <thread_system/thread_pool.h>
auto collector = create_threaded_collector(thread_pool);

// With logger_system integration
#include <logger_system/logger.h>
monitoring_system::set_logger(logger_system::get_logger());
```

---

## Support & Contributing

### Get Help
- 🐛 [Issue Tracker](https://github.com/kcenon/monitoring_system/issues) - Report bugs
- 📧 Email: kcenon@naver.com

### Contribute
We welcome contributions! See our [Contributing Guide](docs/contributing/CONTRIBUTING.md) for details.

**Quick Start**:
1. Fork the repository
2. Create your feature branch (`git checkout -b feature/amazing-feature`)
3. Commit your changes (`git commit -m 'Add some amazing feature'`)
4. Push to the branch (`git push origin feature/amazing-feature`)
5. Open a Pull Request

---

## License

This project is licensed under the BSD 3-Clause License - see the [LICENSE](LICENSE) file for details.

---

## Acknowledgments

- Inspired by modern observability platforms and best practices
- Built with C++20 features (GCC 13+, Clang 17+, MSVC 2022+) for maximum performance and safety
- Maintained by kcenon@naver.com

---

<p align="center">
  Made with ❤️ by 🍀☀🌕🌥 🌊
</p>
