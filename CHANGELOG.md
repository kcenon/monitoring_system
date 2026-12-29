# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [2.0.0] - 2026-12-26

### Changed

- Unify ecosystem baseline version to `2.0.0` across `VERSION`, `CMakeLists.txt`, `vcpkg.json`, and `Doxyfile`, reset `port-version` to `0`, and add release workflow ([#768](https://github.com/kcenon/monitoring_system/pull/768)).
- Relicense `monitoring_system` to `Apache-2.0 WITH LLVM-exception` ([#740](https://github.com/kcenon/monitoring_system/pull/740)).
- Modernize active documentation to v1.0.0 SSOT (`metric_factory`, `::create()` factories, `make_monitor_adapter()`, 16 collector headers, zero-dependency protobuf wire encoders, mutually exclusive ASan/TSan sanitizer flags, and Apple Clang 15+ requirement), resolve merge conflict markers in `docs/performance/BASELINE.kr.md`, and sync benchmarks and Doxygen configuration.
- Migrate Mermaid and key ASCII architecture/state/pipeline diagrams to light/dark declarative SVG pairs in `docs/assets/diagrams/`, update `scripts/readme_lint.py` for local diagram SVGs, archive superseded documentation under `docs/archive/`, and synchronize `docs/README.md` ([#755](https://github.com/kcenon/monitoring_system/pull/755)).
- Enforce `UBSAN_OPTIONS=halt_on_error=1` in sanitizer CI and replace legacy `bin/*_unit` binary discovery in `ci.yml` with `ctest` execution (Refs [#698](https://github.com/kcenon/monitoring_system/issues/698)).
- Run macOS PR verification in isolated local runners (`local-macos.yml`, [#773](https://github.com/kcenon/monitoring_system/pull/773)) and align performance regression CI with Phase 1 standard ([#766](https://github.com/kcenon/monitoring_system/pull/766)).

### Fixed

- Guard `std::memcpy` in `protobuf_wire::left_pad` with `!in.empty()` to eliminate UBSan null-pointer diagnostics when padding empty byte vectors (Refs [#698](https://github.com/kcenon/monitoring_system/issues/698)).
- Drain in-flight callbacks before `event_bus::unsubscribe` returns ([#761](https://github.com/kcenon/monitoring_system/pull/761)) and optimize monitoring hot paths while resolving concurrency races ([#749](https://github.com/kcenon/monitoring_system/pull/749)).

## [1.0.0] - 2026-12-15

### Added

- Enforce metric cardinality cap across single and batch metric storage paths and add diagnostic soak CI workflow with blocking scheduled mode ([#729](https://github.com/kcenon/monitoring_system/pull/729), [#732](https://github.com/kcenon/monitoring_system/pull/732), [#733](https://github.com/kcenon/monitoring_system/pull/733)).
- Adopt shared interleaved A/B performance regression CI workflow ([#728](https://github.com/kcenon/monitoring_system/pull/728)).
- Result-based static factory methods (`create()`) for `ring_buffer`, `metric_storage`, `time_series_buffer`, and `performance_monitor_adapter` to eliminate `throw` in public API construction paths ([#667](https://github.com/kcenon/monitoring_system/issues/667))
- Add reusable GitHub Actions workflow for automated vcpkg registry synchronization ([#607](https://github.com/kcenon/monitoring_system/issues/607))
- Define in-tree `monitoring_system::monitoring_system` CMake `ALIAS` target so `FetchContent` and `find_package` consumers link identically ([#698](https://github.com/kcenon/monitoring_system/issues/698)).

### Changed

- Bump version to 1.0.0 — public API freeze ([#667](https://github.com/kcenon/monitoring_system/issues/667), [#698](https://github.com/kcenon/monitoring_system/issues/698))
- Migrate `network_system` transports to v1.0.0 facades and macOS CI runner to `macos-15` ([#727](https://github.com/kcenon/monitoring_system/pull/727)).
- Synchronize ecosystem integration documentation and 14-repository dependency graph ([#735](https://github.com/kcenon/monitoring_system/pull/735)).
- Remove dead duplicate `src/utils/metric_storage.h` ([#734](https://github.com/kcenon/monitoring_system/pull/734)).
- Align `README.md` / `README.kr.md` Quick Start APIs, CMake options, tags, target names, and static-analysis statements, pin `aquasecurity/trivy-action` to full commit SHA (`v0.36.0`), and migrate `soak-config.json` to `schema_version: 1` ([#698](https://github.com/kcenon/monitoring_system/issues/698), [#709](https://github.com/kcenon/monitoring_system/issues/709), [#731](https://github.com/kcenon/monitoring_system/pull/731)).
- CMake export target `monitoring_system::monitoring_system` is now the stable public target name
- `make_monitor_adapter()` now returns `Result<shared_ptr<IMonitor>>` instead of `shared_ptr<IMonitor>` (breaking change from v0.x)
- Consolidate 8 bidirectional adapter files into 3 umbrella headers with backward-compatible includes ([#599](https://github.com/kcenon/monitoring_system/issues/599))
- `docs/SUPPORT_STATUS.md` now records zero `test-only` collectors after the
  resolution of the three stub collectors ([#690](https://github.com/kcenon/monitoring_system/issues/690))

### Deprecated

- Throwing constructors in `ring_buffer`, `metric_storage`, `time_series_buffer`, and `performance_monitor_adapter` — use `create()` static factory methods instead

### Removed

- Remove the `test-only` `logger_system_collector` and `thread_system_collector`
  headers, which declared a full collector API with no compiled implementation,
  no test, and no factory registration. No concrete data source produced their
  declared statistics, so they were deleted rather than implemented ([#690](https://github.com/kcenon/monitoring_system/issues/690))
- Remove the unimplemented `plugin_metric_collector` manager class and
  `plugin_factory` from `collectors/plugin_metric_collector.h`; the header now
  retains only the production `metric_collector_plugin` interface ([#690](https://github.com/kcenon/monitoring_system/issues/690))

## [0.1.0] - 2026-03-11

### Added
- Pluggable metric collector architecture with factory pattern
- System resource collectors (CPU, memory, disk, network)
- Distributed tracing with OpenTelemetry-compatible context propagation
- Alert system with configurable thresholds and circuit breakers
- Custom Doxygen ALIASES (@thread_safety, @performance)
- Ecosystem integration adapters (thread_system, logger_system, container_system)
- C++20 concepts for collector validation
- gRPC transport for OTLP trace export
- Plugin system (built-in and dynamic shared library plugins)
- Dependabot and OSV-Scanner vulnerability monitoring (#501)
- SBOM generation and CVE scanning workflows (#500)
- IEC 62304 SOUP compliance documentation (#492)
- vcpkg overlay ports for ecosystem dependencies

### Infrastructure
- GitHub Actions CI/CD with sanitizer testing
- Doxygen documentation workflow
- vcpkg manifest with optional features (grpc, logging)
- Cross-platform support (Linux, macOS, Windows)

[Unreleased]: https://github.com/kcenon/monitoring_system/compare/v2.0.0...HEAD
[2.0.0]: https://github.com/kcenon/monitoring_system/compare/v1.0.0...v2.0.0
[1.0.0]: https://github.com/kcenon/monitoring_system/compare/v0.1.0...v1.0.0
