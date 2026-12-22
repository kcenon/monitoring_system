---
doc_id: "MON-INTR-005"
doc_title: "Ecosystem Integration"
doc_version: "1.0.0"
doc_date: "2026-12-22"
doc_status: "Released"
project: "monitoring_system"
category: "INTR"
---

# Ecosystem Integration

## Position in kcenon Ecosystem

- **Tier:** 3 (Observability)
- **Lifecycle Status:** `active`
- **Role:** Modern C++20 observability platform providing metrics collection, distributed tracing, health monitoring, and reliability patterns.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/ecosystem-self.svg">
  <img src="./assets/diagrams/ecosystem-self.svg" alt="kcenon 14-repository ecosystem topology highlighting monitoring_system">
</picture>

## Dependencies

| System | Requirement | Purpose |
|--------|-------------|---------|
| [common_system](https://github.com/kcenon/common_system) | Required | `IMonitor`, event bus, `Result<T>` error handling |
| [thread_system](https://github.com/kcenon/thread_system) | Required | Thread pool for async metric collection and background tasks |
| [logger_system](https://github.com/kcenon/logger_system) | Optional | Structured logging integration (`MONITORING_WITH_LOGGER_SYSTEM`) |
| [network_system](https://github.com/kcenon/network_system) | Optional | HTTP transport for metric/trace exporters (`MONITORING_WITH_NETWORK_SYSTEM`) |

## Dependent Systems

| System | Relationship | How It Uses `monitoring_system` |
|--------|--------------|---------------------------------|
| [database_system](https://github.com/kcenon/database_system) | Optional | Query latency, connection pool, and health metrics |
| [messaging_system](https://github.com/kcenon/messaging_system) | Optional | Broker throughput, queue depth, and delivery tracing |
| [pacs_system](https://github.com/kcenon/pacs_system) | Optional | DICOM operation metrics, tracing, and health checks |
| [pacs_bridge](https://github.com/kcenon/pacs_bridge) | Optional | HL7/FHIR gateway metrics and health monitoring (default ON in integrated mode) |
| [dicom_viewer](https://github.com/kcenon/dicom_viewer) | Optional | Observability metrics and tracing (via `pacs_system`) |

## All Ecosystem Systems

| Tier | System | Status | Description | Repository |
|------|--------|--------|-------------|------------|
| 0 | common_system | `active` | C++20: Result<T>, IExecutor, ILogger, IMonitor, DI, EventBus | [Repo](https://github.com/kcenon/common_system) |
| 1 | thread_system | `active` | C++20: Thread pools, DAG scheduler, MPMC lock-free queues | [Repo](https://github.com/kcenon/thread_system) |
| 1 | container_system | `active` | C++20: Value containers, Binary/JSON/XML/MsgPack codecs | [Repo](https://github.com/kcenon/container_system) |
| 2 | logger_system | `active` | C++20: Async logging, encrypted rotating sinks, OTLP | [Repo](https://github.com/kcenon/logger_system) |
| 3 | **monitoring_system** *(Current)* | `active` | C++20: metric_factory, TLS buffers, tracing, health alerts | [Repo](https://github.com/kcenon/monitoring_system) |
| 3 | database_system | `active` | C++20: Unified DAL (PostgreSQL/SQLite/Mongo/Redis), pool | [Repo](https://github.com/kcenon/database_system) |
| 4 | network_system | `active` | C++20: Zero-Asio I/O, OpenSSL 3.5+ TLS, HTTP1-3/QUIC/gRPC | [Repo](https://github.com/kcenon/network_system) |
| 5 | messaging_system | `experimental` | C++20: Pub/sub, task queues, topic routing (ILogger DI) | [Repo](https://github.com/kcenon/messaging_system) |
| 5 | file_trans_system | `active` | C++20: Chunked transfer, LZ4, AES-256-GCM, sliding window | [Repo](https://github.com/kcenon/file_trans_system) |
| 5 | pacs_system | `active` | C++20: DICOM DIMSE, DICOMweb, codecs, WAL storage, XDS | [Repo](https://github.com/kcenon/pacs_system) |
| 6 | pacs_bridge | `active` | C++23: HL7 v2 MLLP / FHIR R4 (Subscription) to MWL/MPPS | [Repo](https://github.com/kcenon/pacs_bridge) |
| 6 | dicom_viewer | `active` | C++23: Crow REST/WS + React 18 viewer, RenderSessionManager | [Repo](https://github.com/kcenon/dicom_viewer) |
| Infra | vcpkg-registry | `active` | C++20: Public custom registry for Core 8 kcenon ports | [Repo](https://github.com/kcenon/vcpkg-registry) |
| Infra | dcmtk-docker | `active` | C++17: Debian trixie + DCMTK 3.6.9 5-service PACS peer | [Repo](https://github.com/kcenon/dcmtk-docker) |

## Ecosystem Overview

See [ECOSYSTEM_OVERVIEW.md](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md) for the complete dependency graph, version compatibility matrix, and vcpkg baseline guide.
