---
doc_id: "MON-GUID-014"
doc_title: "Monitoring System - 빠른 시작 가이드"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "GUID"
---

# Monitoring System - 빠른 시작 가이드

> **SSOT**: 이 문서는 [Quick Start Guide](QUICK_START.md)의 한국어 대응 가이드입니다.

> **Language:** [English](QUICK_START.md) | **한국어**

> **버전:** 1.0.0 (최신 태그: `v0.1.0`)
> **최종 업데이트:** 2026-12-20
> **소요 시간:** 5분

5분 만에 `monitoring_system`을 시작하세요. 이 가이드에서는 설치, 기본 메트릭 수집, 팩토리 및 어댑터 사용법, 알림 규칙, 분산 추적 구성을 다룹니다.

---

## 목차

1. [사전 요구사항](#사전-요구사항)
2. [설치](#설치)
3. [첫 번째 모니터링 프로그램](#첫-번째-모니터링-프로그램)
4. [기본 메트릭 및 저장소 팩토리](#기본-메트릭-및-저장소-팩토리)
5. [컬렉터 팩토리 (`metric_factory`)](#컬렉터-팩토리-metric_factory)
6. [알림 규칙 구성](#알림-규칙-구성)
7. [분산 추적](#분산-추적)
8. [다음 단계](#다음-단계)

---

## 사전 요구사항

### 필수 요구사항

| 의존성 | 버전 | 필수 | 설명 |
|--------|------|------|------|
| C++20 컴파일러 | GCC 13+ / Clang 17+ / Apple Clang 15+ / MSVC 2022+ | 예 | C++20 (`std::format`, Concepts) 필요 |
| CMake | 3.20+ (모듈 빌드 시 3.28+) | 예 | 빌드 시스템 |
| [common_system](https://github.com/kcenon/common_system) | latest | 예 | 공통 인터페이스(`IMonitor`, `ILogger`) 및 `Result<T>` |
| [thread_system](https://github.com/kcenon/thread_system) | latest | 예 | 스레드 풀 및 비동기 작업 |
| [logger_system](https://github.com/kcenon/logger_system) | latest | 선택 | 런타임 DI 기반 로그 상관관계 |
| [network_system](https://github.com/kcenon/network_system) | latest | 선택 | HTTP 전송 익스포터 |

### 검증된 플랫폼

- Linux: Ubuntu 24.04 (GCC 13+, Clang 17+)
- macOS: macOS 15 (Apple Clang 15+)
- Windows: Windows Server 2022 (MSVC 2022)

---

## 설치

### 방법 1: vcpkg 사용

[kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry)를 `vcpkg-configuration.json`에 설정한 뒤 설치합니다:

```bash
vcpkg install kcenon-monitoring-system
```

`CMakeLists.txt`에서 정규 타깃 `monitoring_system::monitoring_system`을 링크합니다:

```cmake
find_package(monitoring_system CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE monitoring_system::monitoring_system)
```

### 방법 2: 소스 클론 및 빌드 (형제 디렉터리 체크아웃)

```bash
# 필수 형제 의존성 클론
git clone https://github.com/kcenon/common_system.git
git clone https://github.com/kcenon/thread_system.git
git clone https://github.com/kcenon/monitoring_system.git

cd monitoring_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### 방법 3: CMake FetchContent

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_app CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
    monitoring_system
    GIT_REPOSITORY https://github.com/kcenon/monitoring_system.git
    GIT_TAG        v0.1.0 # 특정 릴리스 태그 고정 권장
)

FetchContent_MakeAvailable(monitoring_system)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE monitoring_system::monitoring_system)
```

---

## 첫 번째 모니터링 프로그램

`main.cpp`를 작성합니다:

```cpp
#include <kcenon/monitoring/core/performance_monitor.h>
#include <kcenon/monitoring/adapters/performance_monitor_adapter.h>
#include <kcenon/monitoring/tracing/distributed_tracer.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

using namespace kcenon::monitoring;

int main() {
    // 1. 성능 모니터 생성 및 활성화
    auto monitor = std::make_shared<performance_monitor>("my_service");
    monitor->set_enabled(true);

    // 2. common_system::IMonitor 어댑터 생성 (Result 반환)
    auto adapter_res = make_monitor_adapter(monitor);
    if (adapter_res.is_err()) {
        std::cerr << "Adapter creation failed: "
                  << adapter_res.error().message << "\n";
        return 1;
    }

    // 3. 분산 추적 스팬 시작
    auto& tracer = global_tracer();
    auto span_res = tracer.start_span("main_operation", "my_service");
    if (span_res.is_ok()) {
        auto span = span_res.value();
        span->tags["operation.type"] = "batch_processing";

        {
            auto timer = monitor->time_operation("request_processing");
            for (int i = 0; i < 100; ++i) {
                monitor->record_counter("requests_total", 1.0);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }

        tracer.finish_span(span);
    }

    // 4. 스냅샷 조회
    if (auto snapshot = monitor->collect(); snapshot.is_ok()) {
        if (auto count = snapshot.value().get_metric("requests_total")) {
            std::cout << "처리된 요청 수: " << *count << "\n";
        }
    }

    return 0;
}
```

**빌드 및 실행:**

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/my_app
```

---

## 기본 메트릭 및 저장소 팩토리

### Counter, Gauge, Histogram, Timer

```cpp
// 카운터 (단조 증가)
monitor->record_counter("http_requests_total", 1.0);
monitor->record_counter("api_requests_total", 1.0, {
    {"method", "POST"},
    {"status", "201"}
});

// 게이지 (특정 시점 값)
monitor->record_gauge("active_connections", 42.0);

// 히스토그램 (분포)
monitor->record_histogram("request_duration_ms", 12.4);

// RAII 스코프 타이머 (소멸 시 자동 기록)
{
    auto timer = monitor->time_operation("database_query");
    // ... 작업 수행 ...
}
```

### v1.0.0 정적 `::create()` 저장소 팩토리

v1.0.0부터 버퍼 및 저장소 타입은 예외를 던지는 생성자 대신 `common::Result`를 반환하는 정적 `create()` 팩토리를 제공합니다:

```cpp
#include <kcenon/monitoring/utils/metric_storage.h>
#include <kcenon/monitoring/utils/ring_buffer.h>
#include <kcenon/monitoring/utils/time_series_buffer.h>

auto rb_res = ring_buffer::create(ring_buffer_config{});
auto ms_res = metric_storage::create(metric_storage_config{});
auto ts_res = time_series_buffer<double>::create(time_series_buffer_config{});

if (rb_res.is_ok() && ms_res.is_ok() && ts_res.is_ok()) {
    auto& storage = ms_res.value();
    // storage 사용
}
```

---

## 컬렉터 팩토리 (`metric_factory`)

시스템, 프로세스, 네트워크, 플랫폼 등 내장 컬렉터(`include/kcenon/monitoring/collectors/` 16개 헤더)는 `metric_factory` 싱글톤을 통해 생성합니다:

```cpp
#include <kcenon/monitoring/factory/metric_factory.h>

auto& factory = metric_factory::instance();
config_map cfg = {{"enabled", "true"}};

// create()는 create_result(collector, success, error_message) 반환
auto res = factory.create("system_resource_collector", cfg);
if (res) {
    auto name = res.collector->get_name();
    auto types = res.collector->get_metric_types();
}

// 실패 시 nullptr을 반환하는 편의 오버로드
auto nullable = factory.create_or_null("process_metrics_collector", cfg);
```

---

## 알림 규칙 구성

```cpp
#include <kcenon/monitoring/alert/alert_manager.h>
#include <kcenon/monitoring/alert/alert_rule.h>
#include <kcenon/monitoring/alert/alert_triggers.h>

alert_rule rule("high_cpu");
rule.set_severity(alert_severity::critical)
    .set_summary("CPU usage is high")
    .set_description("CPU usage exceeded 80%")
    .add_label("team", "infrastructure")
    .set_for_duration(std::chrono::minutes(5))
    .set_trigger(threshold_trigger::above(80.0));
```

---

## 분산 추적

```cpp
#include <kcenon/monitoring/tracing/distributed_tracer.h>
#include <kcenon/monitoring/tracing/trace_context.h>

auto& tracer = global_tracer();
auto root_res = tracer.start_span("http_request", "gateway");
if (root_res.is_ok()) {
    auto root = root_res.value();
    auto child_res = tracer.start_child_span(*root, "db_query");
    if (child_res.is_ok()) {
        tracer.finish_span(child_res.value());
    }
    tracer.finish_span(root);
}
```

Jaeger 및 Zipkin protobuf 와이어 직렬화는 외부 `protobuf` 런타임 없이 내장 제로 의존성 인코더(`include/kcenon/monitoring/exporters/internal/{protobuf_wire,jaeger_proto,zipkin_proto}.h`)로 처리됩니다.

---

## 다음 단계

### 자세히 알아보기

- **[아키텍처 가이드](../ARCHITECTURE.kr.md)** - 모듈 계층, 파이프라인 및 어댑터 패턴
- **[API 레퍼런스](../API_REFERENCE.kr.md)** - 코어, 컬렉터, 알림 및 익스포터 API
- **[기준 성능 메트릭](../performance/BASELINE.kr.md)** - 검증된 성능 수치 및 새니타이저 현황
- **[FAQ](FAQ.md)** - 자주 묻는 질문
- **[모범 사례](BEST_PRACTICES.md)** - 운영 환경 적용 패턴
- **[문제 해결](TROUBLESHOOTING.kr.md)** - 일반적인 오류 및 해결 방법

### 예제

- **[튜토리얼](TUTORIAL.kr.md)** - 예제를 포함한 단계별 튜토리얼
- **[예제 디렉터리](../../examples/)** - 빌드 및 실행 가능한 예제 애플리케이션

---

### 메트릭 타입 요약

| 타입 | 용도 | 예시 |
|------|------|------|
| Counter | 누적 카운트 | `requests_total`, `errors_total` |
| Gauge | 특정 시점 값 | `memory_bytes`, `cpu_percent` |
| Histogram | 값 분포 | `request_duration_ms`, `response_size_bytes` |
| Timer | 작업 소요 시간 및 백분위수 | `api_latency_ms` (p50, p95, p99) |

---

**최종 업데이트:** 2026-12-20
**버전:** 1.0.0
