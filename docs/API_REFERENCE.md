---
doc_id: "MON-API-002"
doc_title: "Monitoring System API Reference Index"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "monitoring_system"
category: "API"
---

# Monitoring System API Reference

> **SSOT**: This document is the index page for the monitoring system API reference, split across three sub-documents for easier navigation.

> **Language:** **English** | [한국어](API_REFERENCE.kr.md)

**Version**: 1.0.0
**Last Updated**: 2026-12-20

## Sub-Documents

The API reference is organized into three focused documents:

- **[API_REFERENCE_CORE.md](API_REFERENCE_CORE.md)** - Core components (result types, thread context, DI container), monitoring interfaces, performance monitor, adaptive optimizer, C++20 concepts, error codes, thread safety, best practices, migration guide, and test coverage.
- **[API_REFERENCE_COLLECTORS.md](API_REFERENCE_COLLECTORS.md)** - Class, struct, and enum references for all built-in collectors: SMART, FD, inode, TCP state, interrupt, power, GPU, socket buffer, security, container, temperature, context switch, uptime, battery, and VM collectors.
- **[API_REFERENCE_ALERTS_EXPORT.md](API_REFERENCE_ALERTS_EXPORT.md)** - Health monitoring, distributed tracer, storage backends, stream processing, reliability features (circuit breaker, retry policy, error boundaries), OpenTelemetry integration, and trace/metric exporter APIs.

## Quick Links by Topic

| I want to... | See |
|--------------|-----|
| Use `Result<T>` for error handling | [API_REFERENCE_CORE.md - Result Types](API_REFERENCE_CORE.md#result-types-fully-implemented) |
| Implement a custom metric collector | [API_REFERENCE_CORE.md - Monitoring Interfaces](API_REFERENCE_CORE.md#monitoring-interfaces) |
| Use the DI container | [API_REFERENCE_CORE.md - Service Registration and Dependency Injection](API_REFERENCE_CORE.md#service-registration-and-dependency-injection-fully-implemented) |
| Profile operations with scoped timer | [API_REFERENCE_CORE.md - Performance Monitor](API_REFERENCE_CORE.md#performance-monitor) |
| Use a specific collector (GPU, TCP, etc.) | [API_REFERENCE_COLLECTORS.md](API_REFERENCE_COLLECTORS.md) |
| Start distributed traces | [API_REFERENCE_ALERTS_EXPORT.md - Distributed Tracing](API_REFERENCE_ALERTS_EXPORT.md#distributed-tracing) |
| Set up health checks | [API_REFERENCE_ALERTS_EXPORT.md - Health Monitoring](API_REFERENCE_ALERTS_EXPORT.md#health-monitoring) |
| Use circuit breaker and retry policies | [API_REFERENCE_ALERTS_EXPORT.md - Reliability Features](API_REFERENCE_ALERTS_EXPORT.md#reliability-features) |
| Pick a storage backend | [API_REFERENCE_ALERTS_EXPORT.md - Storage Backends](API_REFERENCE_ALERTS_EXPORT.md#storage-backends) |
| Export to Prometheus/Jaeger/Zipkin/OTLP | [API_REFERENCE_ALERTS_EXPORT.md - OpenTelemetry Integration](API_REFERENCE_ALERTS_EXPORT.md#opentelemetry-integration) |

## v1.0.0 Factory & Result APIs

Version `1.0.0` standardizes fallible construction on `common::Result<T>` and `create_result` (eliminating throwing public factory paths):

- **Collector Factory (`include/kcenon/monitoring/factory/metric_factory.h`)**:
  - `metric_factory::instance().create(name, config)` returns `create_result` (`std::unique_ptr<collector_interface> collector`, `bool success`, `std::string error_message`, `explicit operator bool()`).
  - `metric_factory::instance().create_or_null(name, config)` returns `std::unique_ptr<collector_interface>` (`nullptr` on failure).
- **Static `::create()` Factories**:
  - `ring_buffer::create(config)` (`include/kcenon/monitoring/utils/ring_buffer.h`) -> `common::Result<std::unique_ptr<ring_buffer>>`
  - `metric_storage::create(config)` (`include/kcenon/monitoring/utils/metric_storage.h`) -> `common::Result<std::unique_ptr<metric_storage>>`
  - `time_series_buffer<T>::create(config)` (`include/kcenon/monitoring/utils/time_series_buffer.h`) -> `common::Result<std::unique_ptr<time_series_buffer<T>>>`
  - `performance_monitor_adapter::create(monitor)` (`include/kcenon/monitoring/adapters/performance_monitor_adapter.h`) -> `common::Result<std::shared_ptr<performance_monitor_adapter>>`
- **Adapter Helper (`include/kcenon/monitoring/adapters/performance_monitor_adapter.h`)**:
  - `make_monitor_adapter(monitor)` returns `common::Result<std::shared_ptr<common::interfaces::IMonitor>>`.

## Further Reading

- [FEATURES.md](FEATURES.md) - Feature documentation index
- [Architecture Guide](ARCHITECTURE.md) - System design, module layers, and adapter patterns
- [Examples](../examples/) - Working code examples
- [Changelog](../CHANGELOG.md) - Version history and changes

---

*Last Updated: 2026-12-20*
