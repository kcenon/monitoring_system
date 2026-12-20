---
doc_id: "MON-ARCH-001"
doc_title: "Architecture (한국어)"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "ARCH"
---

# 아키텍처 개요

> **Language:** [English](ARCHITECTURE.md) | **한국어**

**버전**: 1.0.0
**최종 업데이트**: 2026-12-20

## 목적

> **교차 참조**:
> [API 레퍼런스](./API_REFERENCE.kr.md) — 컬렉터, 트레이서 및 알림 API
> [벤치마크](./BENCHMARKS.kr.md) — 메트릭 수집 성능 데이터
> [기준 성능 메트릭](./performance/BASELINE.kr.md) — 검증된 Release/ASan/TSan 기준선

> **에코시스템 참조**:
> [common_system API](https://github.com/kcenon/common_system/blob/main/docs/API_REFERENCE.md) — `IMonitor` 인터페이스 및 `Result<T>` 패턴
> [thread_system Architecture](https://github.com/kcenon/thread_system/blob/main/docs/ARCHITECTURE.md) — 비동기 메트릭 수집을 위한 스레드 풀
> [logger_system Architecture](https://github.com/kcenon/logger_system/blob/main/docs/ARCHITECTURE.md) — 진단 로깅 통합

`monitoring_system`은 C++20 서비스를 위한 메트릭 수집, 저장, 분석, 상태 점검 및 이벤트 기반 관측성을 제공합니다. 인터페이스 우선 설계를 따르며 독립 실행하거나 `thread_system`, `logger_system`, `network_system`과 통합하여 사용할 수 있습니다.

## 목차

1. [시스템 아키텍처 다이어그램](#1-시스템-아키텍처-다이어그램)
2. [코어 파이프라인 아키텍처](#2-코어-파이프라인-아키텍처)
3. [스레딩 모델](#3-스레딩-모델)
4. [플러그인 아키텍처](#4-플러그인-아키텍처)
5. [스토리지 계층](#5-스토리지-계층)
6. [어댑터 및 인터페이스 계층](#6-어댑터-및-인터페이스-계층)
7. [설계 결정](#7-설계-결정)
8. [모듈 레퍼런스](#8-모듈-레퍼런스)

---

## 1. 시스템 아키텍처 다이어그램

### 모듈 의존성 계층

시스템은 계층형 아키텍처로 구성된 15개 이상의 모듈로 이루어집니다. 의존성은 하향식으로만 흐르며, 상위 계층은 하위 계층에 의존하지만 역방향 의존성은 없습니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/module-dependency-layers-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/module-dependency-layers.svg">
  <img src="./assets/diagrams/module-dependency-layers.svg" alt="애플리케이션 계층에서 인터페이스, 지원 모듈, 익스포터 및 어댑터로 이어지는 monitoring_system 모듈 의존성 계층">
</picture>

### 데이터 흐름: 수집에서 내보내기까지

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/telemetry-collection-pipeline-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/telemetry-collection-pipeline.svg">
  <img src="./assets/diagrams/telemetry-collection-pipeline.svg" alt="스레드 로컬 버퍼에서 중앙 컬렉터, 이벤트 버스 및 싱크 내보내기로 이어지는 텔레메트리 수집 파이프라인">
</picture>

### 이벤트 버스 Pub/Sub 토폴로지

```
발행자 (Publishers):                    구독자 (Subscribers):
┌──────────────┐                    ┌──────────────────┐
│ Collectors   │──publish()────►    │ Storage backends │
│ Health checks│                    │ Alert pipeline   │
│ Adapters     │  event_bus         │ Exporters        │
│ User code    │  (우선순위 큐,     │ Health monitor   │
└──────────────┘   워커 스레드)     │ Adaptive monitor │
                                    └──────────────────┘

이벤트 우선순위: critical > high > normal > low
배압(Back-pressure): 설정 가능한 임계값 (기본값 8000/10000)
```

---

## 2. 코어 파이프라인 아키텍처

### 중앙 컬렉터(Central Collector) 흐름

코어 파이프라인은 락프리(lock-free) 핫 패스 성능을 위해 스레드 로컬 버퍼링을 결합한 **생산자-소비자(producer-consumer)** 패턴을 따릅니다.

**핵심 클래스:**

| 클래스 | 파일 | 역할 |
|--------|------|------|
| `thread_local_buffer` | `core/thread_local_buffer.h` | 스레드별 락프리 샘플 기록 |
| `central_collector` | `core/central_collector.h` | LRU 축출을 지원하는 배치 집계기 |
| `metric_sample` | `core/thread_local_buffer.h` | 샘플 데이터: 연산 이름, 소요 시간, 성공 여부, 타임스탬프 |
| `performance_profile` | `core/performance_types.h` | 집계 프로파일: 횟수, 평균, 최소, 최대, p50, p95, p99 |

### 이벤트 버스 라우팅

`event_bus`는 타입 소거(type-erased) 발행-구독 메커니즘으로 모니터링 컴포넌트 간의 결합을 분리합니다.

```cpp
// std::type_index + std::any 기반 타입 안전 pub/sub
event_bus_config config;
config.max_queue_size = 10000;
config.worker_thread_count = 2;
config.enable_back_pressure = true;

auto bus = std::make_shared<event_bus>(config);
bus->start();

// 우선순위를 지정하여 구독
auto token = bus->subscribe_event<alert_event>(
    [](const alert_event& e) { handle_alert(e); },
    event_priority::high
);

// 비동기 큐 발행
bus->publish_event(alert_event{"CPU threshold exceeded"});
```

**내부 동작:**
- 이벤트는 타입 인덱스, 우선순위, 타임스탬프, 고유 ID를 포함한 `event_envelope`로 래핑됩니다.
- 우선순위 큐는 우선순위 순, 동일 우선순위 내에서는 도착 시간 순(FIFO)으로 정렬합니다.
- 워커 스레드는 우선순위 큐에서 10개 단위 배치로 이벤트를 처리합니다.
- 핸들러는 각 이벤트 타입 내에서 우선순위 순으로 정렬되어 결정론적으로 디스패치됩니다.

### 안전 이벤트 디스패처 (`safe_event_dispatcher`)

`safe_event_dispatcher`는 `event_bus`를 래핑하여 운영 환경의 안전성을 강화합니다:
- **예외 격리**: 한 핸들러의 실패가 다른 핸들러에 영향을 주지 않습니다.
- **서킷 브레이커**: 반복적으로 실패하는 핸들러를 비활성화합니다(임계값 설정 가능).
- **데드 레터 큐(DLQ)**: 실패한 이벤트를 추후 복구를 위해 보관합니다.
- **오류 메트릭**: 총 예외 수 및 핸들러별 실패 횟수를 추적합니다.

### 성능 모니터 오케스트레이션 (`performance_monitor`)

`performance_monitor`는 최상위 오케스트레이터로서 파이프라인을 연결합니다:
- `central_collector` 소유
- 스레드별 `thread_local_buffer` 접근 제공
- 카운터, 게이지, 히스토그램, 타이머를 지원하는 `metrics_snapshot` 노출
- 수명 주기 관리(`configure`, `start`, `stop`, `collect_now`)를 위한 `monitorable_interface` 구현

### 오류 처리 흐름

```cpp
// 예외 없이 조합 가능한 오류 처리 예제
auto result = collector.get_profile("db_query")
    .and_then([](auto& profile) { return validate(profile); })
    .map([](auto& valid) { return format_report(valid); });
```

`core/result_types.h`와 `core/error_codes.h`는 `common::Result<T>` / `common::VoidResult` 및 `monitoring_error_code` 열거형을 통해 일관된 모나딕 오류 전파를 제공합니다.

---

## 3. 스레딩 모델

### 스레드 로컬 버퍼 설계

각 스레드는 자체 `thread_local_buffer`(기본 용량 256 샘플)를 소유합니다. 샘플 기록은 락이나 원자적 경합 없이 직접 배열 쓰기로 동작합니다(단일 기록 기준 5.72 ns, 8스레드 22.62 ns).

**설계 근거**: 스레드 로컬 버퍼는 핫 패스 경합을 제거합니다. 유일한 동기화 지점은 `flush()` 호출이며, 배치 단위로 전송하여 `central_collector`의 `shared_mutex` 쓰기 락 비용을 분할 상환합니다.

### 스레드 컨텍스트 관리

`context/thread_context.h`는 스레드 로컬 컨텍스트 전파를 제공합니다:
- **상관관계 ID**: 스레드 경계를 넘는 요청 추적을 위한 고유 식별자
- **컨텍스트 스태킹**: 중첩 연산을 위한 컨텍스트 push/pop
- **자동 정리**: RAII 기반 컨텍스트 스코핑

### 락프리 큐 (`optimization/lockfree_queue.h`)

고처리량 시나리오를 위해 MPSC(다중 생산자, 단일 소비자) 락프리 큐가 스레드 로컬 버퍼를 보완합니다:
- 거짓 공유(false sharing)를 방지하기 위한 캐시 라인 정렬 head/tail 인덱스
- Push 연산에 원자적 CAS(Compare-And-Swap) 적용
- Push/pop 시도, 성공, 실패, 경합 통계 추적

### 동시성 요약

| 컴포넌트 | 전략 | 경합 수준 |
|----------|------|-----------|
| `thread_local_buffer` | 무동기화 (TLS) | 없음 |
| `central_collector` | `shared_mutex` (다중 읽기 / 단일 쓰기) | 낮음 (배치 쓰기) |
| `event_bus` | 세분화된 뮤텍스 + `condition_variable` | 낮음 (워커 스레드) |
| `lockfree_queue` | 원자적 CAS, 캐시 라인 패딩 | 최소 |
| `performance_monitor` | 메트릭용 원자적 카운터 | 없음 (relaxed 순서) |

---

## 4. 플러그인 아키텍처

플러그인 시스템은 코어 코드를 수정하지 않고 선택적 컬렉터를 등록할 수 있게 합니다:

- **하드웨어 플러그인 (`MONITORING_BUILD_HARDWARE_PLUGIN=ON`)**: `battery_collector`, `power_collector`, `temperature_collector`, `gpu_collector` (macOS IOKit, Linux RAPL, Windows WMI, NVML/ROCm)
- **컨테이너 플러그인 (`MONITORING_BUILD_CONTAINER_PLUGIN=ON`)**: `container_collector`, `smart_collector` (cgroups v1/v2, Docker API, `/dev/sd*` S.M.A.R.T.)

### CRTP 컬렉터 기본 패턴

모든 컬렉터는 정적 다형성을 위해 `collector_base<Derived>`를 상속합니다:

```cpp
template <typename Derived>
class collector_base {
public:
    bool initialize(const config_map& config) {
        return derived().do_initialize(config);
    }

    std::vector<metric> collect() {
        if (!enabled_) return {};
        auto metrics = derived().do_collect();
        ++collection_count_;
        return metrics;
    }

private:
    Derived& derived() { return static_cast<Derived&>(*this); }
};
```

**이점**: 가상 함수 호출 오버헤드가 없으며 컴파일러가 `do_collect()` 호출을 직접 인라인합니다.

### 코어 컬렉터 (기본 내장 4종)

| 컬렉터 | 메트릭 | 플랫폼 |
|--------|--------|--------|
| `system_resource_collector` | CPU, 메모리, 디스크 사용량 | Linux, macOS, Windows |
| `network_metrics_collector` | TCP 상태, 소켓 버퍼 | Linux, macOS |
| `process_metrics_collector` | FD 수, inode, 컨텍스트 스위치 | Linux, macOS |
| `platform_metrics_collector` | 플랫폼별 메트릭 (Strategy 패턴) | 전체 |

### 팩토리 및 플러그인 레지스트리

- `metric_factory::instance()` (`factory/metric_factory.h`): `register_collector<T>(name)`, `create(name, config)` (`create_result` 반환), `create_or_null(name, config)` (`unique_ptr<collector_interface>` 반환)
- `collector_registry`: 플러그인 팩토리의 런타임 등록
- `plugin_loader`: 동적 공유 라이브러리 플러그인 탐색 및 인스턴스화 (`dlopen` / `LoadLibraryA`)
- `plugin_api.h`: 플러그인 작성자를 위한 안정적인 C++ 및 C ABI 표면

---

## 5. 스토리지 계층

모든 스토리지 백엔드는 `snapshot_storage_backend` 추상 인터페이스를 구현하며, 인메모리 링 버퍼/시계열 저장소(`ring_buffer::create()`, `metric_storage::create()`, `time_series_buffer::create()`)는 예외 대신 `common::Result`를 반환하는 정적 팩토리를 제공합니다.

| 분류 | 백엔드 타입 | 주요 특성 |
|------|-------------|-----------|
| **메모리** | `memory_buffer` | 유계 덱(deque), 최고 속도, 휘발성 |
| **파일** | `file_json`, `file_binary`, `file_csv` | JSON / 컴팩트 바이너리 / CSV 직렬화 (실험적) |
| **데이터베이스** | `database_sqlite`, `database_postgresql`, `database_mysql` | 임베디드 및 RDBMS 어댑터 (실험적) |
| **클라우드** | `cloud_s3`, `cloud_gcs`, `cloud_azure_blob` | 객체 스토리지 어댑터 (실험적) |

```cpp
storage_config config;
config.type = storage_backend_type::file_json;
config.path = "/var/monitoring/data";
config.max_capacity = 10000;
config.compression = compression_algorithm::zstd;
config.auto_flush = true;
config.flush_interval = std::chrono::seconds(5);

auto backend = storage_backend_factory::create_backend(config);
```

---

## 6. 어댑터 및 인터페이스 계층

### 코어 인터페이스

| 인터페이스 | 파일 | 계약 |
|------------|------|------|
| `monitoring_core` | `interfaces/monitoring_core.h` | `metrics_snapshot` 기반 중앙 모니터링 추상화 |
| `metric_collector_interface` | `interfaces/metric_collector_interface.h` | `collect()`, `get_name()`, `is_healthy()` |
| `monitorable_interface` | `interfaces/monitorable_interface.h` | `configure()`, `start()`, `stop()`, `collect_now()` |
| `interface_event_bus` | `interfaces/event_bus_interface.h` | `publish_event()`, `subscribe_event()` |
| `observer_interface` | `interfaces/observer_interface.h` | `on_update()` 알림 |

### 시스템 간 통합을 위한 어댑터 패턴

```
┌────────────────────┐      ┌────────────────────────┐
│  thread_system     │      │  logger_system         │
│  (Tier 1)          │      │  (Tier 2, 선택)        │
└────────┬───────────┘      └────────┬───────────────┘
         │                           │
         ▼                           ▼
┌────────────────────────────┐ ┌────────────────────────────┐
│thread_to_monitoring_adapter│ │logger_to_monitoring_adapter│
│                            │ │                            │
│thread::service_container로 │ │common::interfaces::ILogger │
│IMonitorable 해석           │ │런타임 DI 바인딩           │
│                            │ │                            │
│미존재 시 우아한 폴백       │ │미존재 시 우아한 폴백       │
└────────┬───────────────────┘ └────────┬───────────────────┘
         │                              │
         └───────────────┬──────────────┘
                         ▼
            ┌───────────────────────────┐
            │    monitoring_system      │
            │    (Tier 3)               │
            └───────────────────────────┘
```

**제공 어댑터 (`include/kcenon/monitoring/adapters/`):**

| 어댑터 | 헤더 | 용도 |
|--------|------|------|
| `thread_to_monitoring_adapter` | `adapters/thread_to_monitoring_adapter.h` | 스레드 풀 `IMonitorable` 메트릭을 모니터링 메트릭으로 변환 |
| `logger_to_monitoring_adapter` | `adapters/logger_to_monitoring_adapter.h` | 런타임 바인딩된 `common::interfaces::ILogger` 메트릭 수집 |
| `common_system_monitor_adapter` | `adapters/common_to_monitoring_adapter.h` | `monitoring_interface`를 `common::interfaces::IMonitor`로 노출 |
| `monitor_adapter` | `adapters/monitoring_to_common_adapter.h` | `monitor` / `metrics_collector`를 `IMonitor`로 노출 |
| `performance_monitor_adapter` | `adapters/performance_monitor_adapter.h` | `IMonitor` 브리지 (`create()` 및 `make_monitor_adapter()`가 `Result` 반환) |

통합 헤더 `common_adapters.h`, `thread_adapters.h`, `logger_adapters.h`는 양방향 어댑터 포함을 간소화합니다.

### 의존성 주입 및 C++20 Concepts

- `di/service_registration.h`: 싱글톤/트랜지언트 수명 주기 및 타입 안전 서비스 등록/해석 지원
- `concepts/monitoring_concepts.h`: 컴파일 타임 인터페이스 검증을 위한 14개 C++20 콘셉트(`MetricValue`, `MetricType`, `MetricSourceLike`, `MetricCollectorLike`, `ObserverLike`, `MonitoringEventType`, `MonitoringEventHandler<E>`, `MetricFilterPredicate<M>`, `MetricTransformer<M>`, `ConfigValidatable`, `StorageBackendLike`, `ExporterLike`, `HealthCheckable`, `TracingContextLike`) 정의

---

## 7. 설계 결정

- **디커플링된 이벤트 버스**: 컬렉터, 스토리지, 익스포터, 알림 간 직접 의존성을 제거하고 우선순위 큐 및 배압 제어를 제공합니다.
- **스레드 로컬 버퍼링**: 핫 패스 락 경합을 제거하고 256샘플 배치 플러시로 쓰기 락 비용을 분할 상환합니다.
- **CRTP 기반 컬렉터 (`collector_base<Derived>`)**: 가상 디스패치 오버헤드를 없애고 파생 컬렉터 구현을 인라인합니다.
- **선택적 하드웨어/컨테이너 플러그인**: 코어 라이브러리를 경량으로 유지하면서 `MONITORING_BUILD_HARDWARE_PLUGIN` / `MONITORING_BUILD_CONTAINER_PLUGIN`으로 확장합니다.
- **예외 없는 `Result<T>` 패턴**: 숨겨진 제어 흐름 없이 `and_then()`, `map()`, `or_else()`로 명시적 오류를 전파합니다.
- **제로 의존성 프로토버프 와이어 인코더**: `exporters/internal/{protobuf_wire,jaeger_proto,zipkin_proto}.h`는 외부 `protobuf` 런타임 없이 Jaeger `Batch`/`Span` 및 Zipkin `ListOfSpans`/`Span` 와이어 직렬화를 제공합니다.

---

## 에코시스템 의존성

`monitoring_system`은 14개 저장소 kcenon 에코시스템의 **Tier 3**에서 관측성을 담당합니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/ecosystem-self.svg">
  <img src="./assets/diagrams/ecosystem-self.svg" alt="monitoring_system이 강조된 kcenon 14개 저장소 에코시스템 토폴로지">
</picture>

> **에코시스템 참조**:
> [common_system](https://github.com/kcenon/common_system) — Tier 0: `IMonitor`, `ILogger`, 이벤트 버스, `Result<T>`
> [thread_system](https://github.com/kcenon/thread_system) — Tier 1: 비동기 수집용 스레드 풀
> [logger_system](https://github.com/kcenon/logger_system) — Tier 2: 로깅 통합 (선택, 런타임 DI)
> [network_system](https://github.com/kcenon/network_system) — Tier 4: HTTP 익스포터 전송 (선택)

---

## 8. 모듈 레퍼런스

### 디렉터리 구조

```
include/kcenon/monitoring/
├── core/                    # 코어 파이프라인 (9 headers)
├── interfaces/              # 추상 계약 (6 headers)
├── concepts/                # C++20 concepts (1 header)
├── collectors/              # 메트릭 컬렉터 (16 headers)
├── plugins/                 # 선택적 플러그인 (6 headers)
│   ├── hardware/            # 배터리, 전원, 온도, GPU
│   └── container/           # Docker, SMART
├── storage/                 # 스토리지 백엔드 (1 header, 5 backends)
├── exporters/               # 데이터 내보내기 (7 headers + 3 internal/ wire codecs)
├── adapters/                # 시스템 간 어댑터 (9 headers)
├── reliability/             # 장애 허용 (7 headers)
├── alert/                   # 알림 파이프라인 (7 headers)
├── tracing/                 # 분산 추적 (2 headers)
├── health/                  # 상태 모니터링 (1 header)
├── optimization/            # 성능 최적화 (3 headers)
├── adaptive/                # 적응형 모니터링 (1 header)
├── context/                 # 스레드 컨텍스트 (1 header)
├── di/                      # 의존성 주입 (1 header)
├── factory/                 # 팩토리 패턴 (3 headers)
├── config/                  # 기능 플래그 (1 header)
├── utils/                   # 유틸리티 (10 headers)
└── forward.h                # 전방 선언
```

### 빌드 및 옵션

- **표준**: C++20 (CMake 3.20+, `MONITORING_ENABLE_MODULES` 사용 시 3.28+)
- **필수 의존성**: `common_system` (`KCENON_WITH_COMMON_SYSTEM=ON`), `thread_system` (`KCENON_WITH_THREAD_SYSTEM=ON`)
- **선택 의존성**: `logger_system` (`KCENON_WITH_LOGGER_SYSTEM=OFF`), `network_system` (`KCENON_WITH_NETWORK_SYSTEM=OFF`), gRPC (`MONITORING_WITH_GRPC=OFF`)
- **선택 플러그인**: `MONITORING_BUILD_HARDWARE_PLUGIN=OFF`, `MONITORING_BUILD_CONTAINER_PLUGIN=OFF`
- **플랫폼**: Linux, macOS, Windows (크로스 플랫폼 CI 검증)
- **새니타이저**: `MONITORING_ENABLE_ASAN`, `MONITORING_ENABLE_TSAN`, `MONITORING_ENABLE_UBSAN` (ASan과 TSan은 동시 활성화 불가)

### 설계 원칙

- **인터페이스 분리**: 생산자, 전송, 싱크를 분리
- **배압(Back-pressure) 지원**: 유계 큐 및 설정 가능한 임계값
- **Result 패턴**: 모듈 경계를 넘는 예외 없는 명시적 오류 보고
- **제로 비용 추상화**: CRTP, 컴파일 타임 콘셉트, 락프리 핫 패스
- **우아한 성능 저하**: 의존성 부재 시 어댑터가 빈 결과 집합 반환

---

*Last Updated: 2026-12-20*
