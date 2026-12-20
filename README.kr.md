[![CI](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/coverage.yml)
[![Static Analysis](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/static-analysis.yml)
[![Documentation](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/monitoring_system/actions/workflows/build-Doxygen.yaml)

# Monitoring System

**Status: active** | **Latest published release:** [v0.1.0](https://github.com/kcenon/monitoring_system/releases/tag/v0.1.0) (version `1.0.0` staged, untagged)

> **Language:** [English](README.md) | **한국어**

## 개요

`monitoring_system`은 [kcenon](https://github.com/kcenon) 에코시스템의 C++20 관측성(Observability) 라이브러리입니다. 카디널리티 상한이 적용된 메트릭 수집(`#729`, `#732`), 분산 추적(W3C Trace Context / OpenTelemetry 내보내기), 헬스 모니터링, 알림 및 신뢰성 패턴(서킷 브레이커, 재시도)을 `Result<T>` 기반 오류 처리로 제공합니다.

벤치마크 스위트, 기준 성능 측정치 및 방법론은 [docs/BENCHMARKS.kr.md](docs/BENCHMARKS.kr.md) 및 [docs/performance/BASELINE.kr.md](docs/performance/BASELINE.kr.md)에서, 컬렉터 구현 현황은 [docs/SUPPORT_STATUS.md](docs/SUPPORT_STATUS.md)에서 관리합니다.

## 주요 기능

- **메트릭 및 컬렉터**: 플러그형 컬렉터 팩토리(`metric_factory`), 시스템/CPU/메모리/디스크/네트워크 컬렉터, `create()` 팩토리 및 카디널리티 제한이 적용된 링 버퍼/시계열 저장소, 선택적 하드웨어/컨테이너 플러그인.
- **분산 추적**: `distributed_tracer`(`global_tracer()`) 기반 W3C `traceparent` 컨텍스트 전파, 스팬 수명 주기 관리 및 선택적 OTLP/gRPC 내보내기(`MONITORING_WITH_GRPC=ON`).
- **헬스 및 신뢰성**: `health_monitor`, 알림 규칙 평가, 서킷 브레이커 및 `common_system` `IMonitor` 어댑터(`make_monitor_adapter()`가 `Result<std::shared_ptr<IMonitor>>` 반환).
- **Zero-Asio 네트워크 전송**: `network_system` v1.0.0 파사드 기반 전송으로 이전 완료(`#727`).
- **C++20 모듈 (실험적)**: 선택적 `kcenon::monitoring_modules` 타깃 (`MONITORING_ENABLE_MODULES=ON`, CMake 3.28+).

## 빠른 시작

### 요구사항

| 의존성 | 버전 | 필수 | 비고 |
|--------|------|------|------|
| C++20 컴파일러 | GCC 13+ / Clang 17+ / Apple Clang 15+ / MSVC 2022+ | 예 | Ubuntu 24.04, macOS 15, Windows 2022 검증 |
| CMake | 3.20+ | 예 | C++20 모듈 빌드 시 3.28+ |
| [common_system](https://github.com/kcenon/common_system) | latest | 예 | 기반 `Result<T>`, `IMonitor`, concepts |
| [thread_system](https://github.com/kcenon/thread_system) | latest | 예 | 스레드 풀 및 스케줄링 |
| [logger_system](https://github.com/kcenon/logger_system) | latest | 선택 | 구조화 로깅 통합 |
| [network_system](https://github.com/kcenon/network_system) | latest | 선택 | 원격 전송 익스포터 |

### vcpkg 설치

`vcpkg-configuration.json`에 [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry)를 설정한 뒤 설치합니다:

```bash
vcpkg install kcenon-monitoring-system
```

`CMakeLists.txt` 연동 (`find_package`, `FetchContent`, `add_subdirectory` 모두 동일):

```cmake
find_package(monitoring_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE monitoring_system::monitoring_system)
```

### 소스 빌드

```bash
git clone https://github.com/kcenon/monitoring_system.git
cd monitoring_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### 기본 사용 예제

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

## 빌드 옵션

| 옵션 | 기본값 | 설명 |
|------|--------|------|
| `MONITORING_BUILD_TESTS` | `ON` | 유닛 테스트 빌드 |
| `MONITORING_BUILD_INTEGRATION_TESTS` | `ON` | 통합 테스트 빌드 |
| `MONITORING_BUILD_EXAMPLES` | `ON` | 예제 애플리케이션 빌드 |
| `MONITORING_BUILD_BENCHMARKS` | `OFF` | 벤치마크 타깃 빌드 |
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | 필수 `common_system` 통합 |
| `KCENON_WITH_THREAD_SYSTEM` | `ON` | `thread_system` 실행기 통합 |
| `KCENON_WITH_LOGGER_SYSTEM` | `OFF` | 선택적 `logger_system` 통합 |
| `KCENON_WITH_NETWORK_SYSTEM` | `OFF` | 선택적 `network_system` 익스포터 통합 |
| `MONITORING_WITH_GRPC` | `OFF` | OTLP 트레이스 내보내기용 선택적 gRPC 지원 |
| `MONITORING_ENABLE_MODULES` | `OFF` | 실험적 C++20 모듈 타깃(`kcenon::monitoring_modules`) 빌드 |
| `MONITORING_BUILD_HARDWARE_PLUGIN` | `OFF` | 하드웨어 모니터링 플러그인(`kcenon::monitoring_hardware_plugin`) 빌드 |
| `MONITORING_BUILD_CONTAINER_PLUGIN` | `OFF` | 컨테이너 모니터링 플러그인(`kcenon::monitoring_container_plugin`) 빌드 |
| `MONITORING_ENABLE_ASAN` / `MONITORING_ENABLE_TSAN` / `MONITORING_ENABLE_UBSAN` | `OFF` | 새니타이저 계측 활성화 (ASan과 TSan은 동시 활성화 불가) |

## 에코시스템 통합

`monitoring_system`은 14개 저장소 kcenon C++20 에코시스템의 **Tier 3**에 위치합니다. `common_system`(Tier 0)과 `thread_system`(Tier 1)을 필수로 의존하며, `logger_system`(Tier 2) 및 `network_system`(Tier 4)과 선택적으로 연동합니다. 하위 선택 소비자로 `database_system`, `messaging_system`, `pacs_system`, `pacs_bridge`, `dicom_viewer`가 있습니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/diagrams/ecosystem-self.svg">
  <img src="docs/assets/diagrams/ecosystem-self.svg" alt="monitoring_system이 강조된 kcenon 14개 저장소 에코시스템 토폴로지">
</picture>

자세한 의존성 매트릭스는 [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md), 전체 14개 저장소 카탈로그는 [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)를 참조하세요.

## API 안정성

버전 `1.0.0`은 `main`에 스테이징되어 있습니다(미태그 상태이며 최신 공개 릴리스는 `v0.1.0`). 공개 팩토리 생성자는 `kcenon::common::Result<T>`를 반환하는 `create()`를 사용하며, 정규 CMake 타깃은 `monitoring_system::monitoring_system`입니다.

## 문서

| 문서 | 설명 |
|------|------|
| [시작 가이드](docs/GETTING_STARTED.md) | 환경 설정, 빌드 옵션 및 첫 메트릭 컬렉터 구성 |
| [아키텍처](docs/ARCHITECTURE.kr.md) | 서브시스템 아키텍처 및 컬렉터 수명 주기 |
| [API 레퍼런스](docs/API_REFERENCE.kr.md) | 코어, 컬렉터, 알림 및 익스포터 API |
| [지원 현황](docs/SUPPORT_STATUS.md) | 컬렉터 지원 매트릭스 및 플랫폼 커버리지 |
| [플러그인 아키텍처](docs/plugin_architecture.md) | 하드웨어/컨테이너 플러그인 개발 가이드 |
| [벤치마크](docs/BENCHMARKS.kr.md) | 재현 가능한 벤치마크 스위트 및 측정 방법론 |
| [기준 성능 메트릭](docs/performance/BASELINE.kr.md) | 검증된 로컬 Release/ASan/TSan 성능 기준선 |
| [알려진 이슈](docs/KNOWN_ISSUES.md) | 현재 제약 사항 및 새니타이저 참고 사항 |
| [SOUP 준수](docs/SOUP.md) | IEC 62304 서드파티 소프트웨어 출처 |
| [변경 이력](CHANGELOG.md) | 릴리스 이력 및 스테이징된 `1.0.0` 변경 사항 |
| [문서 색인](docs/README.kr.md) | 전체 문서 레지스트리 |

## 기여 및 라이선스

기여는 Pull Request로 환영하며, 가이드라인은 [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) 및 [GitHub Issues](https://github.com/kcenon/monitoring_system/issues)를 참조하세요.

Apache-2.0 WITH LLVM-exception — 자세한 내용은 [LICENSE](LICENSE) 파일을 참조하세요.
