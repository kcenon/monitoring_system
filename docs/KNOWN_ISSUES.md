---
doc_id: "MON-GUID-001"
doc_title: "Known Issues and Limitations"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "monitoring_system"
category: "GUID"
---

# Known Issues and Limitations

> **SSOT**: This document is the single source of truth for **Known Issues and Limitations**.

**Version**: 1.0.0
**Last Updated**: 2026-12-20

This document lists known issues, platform limitations, and optional/experimental components in the monitoring system. See [SUPPORT_STATUS.md](SUPPORT_STATUS.md) for the full code-verified component classification.

---

## Component & Transport Status

All core collectors (`16` headers under `include/kcenon/monitoring/collectors/`), plugins, and trace exporters are implemented:

| Component | File | Status | Notes |
|-----------|------|--------|-------|
| CircuitBreaker | `reliability/circuit_breaker.h` | **Implemented** | Wraps `common::resilience::circuit_breaker` |
| Jaeger / Zipkin HTTP Transport | `exporters/trace_exporters.h` | **Implemented** | Real HTTP via `KCENON_WITH_NETWORK_SYSTEM=ON` (`MONITORING_WITH_NETWORK_SYSTEM`) |
| Jaeger / Zipkin Protobuf Wire Codecs | `exporters/internal/{protobuf_wire,jaeger_proto,zipkin_proto}.h` | **Implemented** | Built-in zero-dependency protobuf3 wire encoders (no external `protobuf` runtime needed) |
| OTLP Exporter (gRPC transport) | `exporters/otlp_grpc_exporter.h` | **Implemented** | Real gRPC via `MONITORING_WITH_GRPC=ON` |

### Trace Exporters & Transports

- Jaeger (`Batch`/`Span`) and Zipkin (`ListOfSpans`/`Span`) protobuf wire formats are serialized via the zero-dependency encoders in `include/kcenon/monitoring/exporters/internal/{protobuf_wire,jaeger_proto,zipkin_proto}.h`.
- Real HTTP transport requires `KCENON_WITH_NETWORK_SYSTEM=ON`; OTLP gRPC transport requires `MONITORING_WITH_GRPC=ON`. Without those optional backends, transport factories fall back to `stub_*_transport` testing seams (marked `experimental` in `SUPPORT_STATUS.md`).
- Full end-to-end Docker integration tests against `jaegertracing/all-in-one` and `openzipkin/zipkin` containers remain an optional follow-up.

**Usage:**
```cmake
# Enable real HTTP transport
cmake -DKCENON_WITH_NETWORK_SYSTEM=ON ..

# Enable gRPC transport for OTLP
cmake -DMONITORING_WITH_GRPC=ON ..
```

**Alternative:** Use OpenTelemetry Collector as sidecar. See [OTel Collector Sidecar Guide](guides/OTEL_COLLECTOR_SIDECAR.md).

---

## Platform Support

| Platform | Metrics Collection | Status |
|----------|-------------------|--------|
| macOS | Full | Supported |
| Linux | Full | Supported |
| Windows | Full | Supported |

All platforms have complete implementations for:
- CPU usage (via platform-specific APIs)
- Memory usage
- Thread count

---

## Test Coverage

As recorded in [performance/BASELINE.md](performance/BASELINE.md) (`2026-12-20`), the CTest suite (`1123` cases across unit, thread-safety, and integration suites) passes across Release (`1118/1123`), Debug ASan+UBSan (`1118/1123`, `0` sanitizer findings), and Debug TSan (`1118/1123`, `0` TSan findings).

- All unit, thread-safety, stream-aggregation, optimization, storage, reliability, health, exporter, and E2E test suites are active in `tests/CMakeLists.txt` (via recursive `GLOB_RECURSE` of `tests/test_*.cpp`, excluding only 3 superseded/internal-header files).
- **Known macOS Sandbox Failures (5/1123)**: `BatteryCollectorTest.CanBeDisabled`, `BatteryCollectorTest.MetricsHaveCorrectTags`, `BatteryCollectorTest.TimeEstimatesAreReasonable`, `NetworkInfoCollectorTest.HasTcpConnectionsOnUnix`, and `MetricsProviderTest.TemperatureAvailabilityCheck` fail in sandboxed macOS environments where hardware/network probes are restricted.
- **Platform Notes**: Hardware/container plugins are `OFF` by default (`MONITORING_BUILD_HARDWARE_PLUGIN`, `MONITORING_BUILD_CONTAINER_PLUGIN`); Kubernetes metrics provider is a stub; Windows paths for GPU/interrupt/PDH collectors are documented platform limitations; UWP/Xbox are unsupported.

---

## CMake Configuration

### ~~MON-007: Option Naming~~ (Resolved)

All CMake options use `KCENON_WITH_*` (with `MONITORING_WITH_*` compatibility aliases) and `MONITORING_*` prefixes:
- `MONITORING_BUILD_TESTS` (`ON`)
- `MONITORING_BUILD_INTEGRATION_TESTS` (`ON`)
- `MONITORING_BUILD_EXAMPLES` (`ON`)
- `MONITORING_BUILD_BENCHMARKS` (`OFF`)
- `KCENON_WITH_COMMON_SYSTEM` (`ON`, required)
- `KCENON_WITH_THREAD_SYSTEM` (`ON`, required)
- `KCENON_WITH_LOGGER_SYSTEM` (`OFF`, optional)
- `KCENON_WITH_NETWORK_SYSTEM` (`OFF`, optional)
- `MONITORING_ENABLE_ASAN` (`OFF`, cannot be combined with `MONITORING_ENABLE_TSAN`)
- `MONITORING_ENABLE_TSAN` (`OFF`, cannot be combined with `MONITORING_ENABLE_ASAN`)
- `MONITORING_ENABLE_UBSAN` (`OFF`)
- `MONITORING_ENABLE_COVERAGE` (`OFF`)

**Backward Compatibility:** Legacy option names (e.g., `BUILD_TESTS`) have been removed. Use the new `MONITORING_*` prefixed options instead

---

## API Stability

| Component | Stability |
|-----------|-----------|
| Core metrics types | Stable |
| Result types | Stable |
| Tracing interfaces | Stable |
| Exporter interfaces | Beta |
| CircuitBreaker | Stable |
| Error Boundary | Stable |
| Graceful Degradation | Stable |
| Health Monitor | Stable |
| Data Consistency | Stable |

---

## Reporting Issues

Please report issues at the project repository with:
1. Version information
2. Platform details
3. Minimal reproduction steps
4. Expected vs actual behavior
