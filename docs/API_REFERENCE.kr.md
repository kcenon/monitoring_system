---
doc_id: "MON-API-001"
doc_title: "Monitoring System API 레퍼런스"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "monitoring_system"
category: "API"
---

# Monitoring System API 레퍼런스

> **SSOT**: This document is the single source of truth for **Monitoring System API 레퍼런스**.

> **Language:** [English](API_REFERENCE.md) | **한국어**

**버전**: 1.0.0
**최종 업데이트**: 2026-12-20

이 문서는 `monitoring_system` v1.0.0의 핵심 API와 인터페이스를 설명합니다. 전체 영문 레퍼런스는 [API_REFERENCE.md](API_REFERENCE.md), [API_REFERENCE_CORE.md](API_REFERENCE_CORE.md), [API_REFERENCE_COLLECTORS.md](API_REFERENCE_COLLECTORS.md), [API_REFERENCE_ALERTS_EXPORT.md](API_REFERENCE_ALERTS_EXPORT.md)를 참조하세요.

## v1.0.0 팩토리 및 Result API 요약

- **컬렉터 팩토리 (`include/kcenon/monitoring/factory/metric_factory.h`)**:
  - `metric_factory::instance().create(name, config)`는 `create_result`(`collector`, `success`, `error_message`, `operator bool()`)를 반환합니다.
  - `metric_factory::instance().create_or_null(name, config)`는 `std::unique_ptr<collector_interface>`(실패 시 `nullptr`)를 반환합니다.
- **정적 `::create()` 팩토리 (`common::Result` 반환)**:
  - `ring_buffer::create(config)` (`include/kcenon/monitoring/utils/ring_buffer.h`)
  - `metric_storage::create(config)` (`include/kcenon/monitoring/utils/metric_storage.h`)
  - `time_series_buffer<T>::create(config)` (`include/kcenon/monitoring/utils/time_series_buffer.h`)
  - `performance_monitor_adapter::create(monitor)` (`include/kcenon/monitoring/adapters/performance_monitor_adapter.h`)
- **어댑터 헬퍼**: `make_monitor_adapter(monitor)`는 `common::Result<std::shared_ptr<common::interfaces::IMonitor>>`를 반환합니다.

## 목차

1. [핵심 컴포넌트](#핵심-컴포넌트)
2. [모니터링 인터페이스](#모니터링-인터페이스)
3. [성능 모니터링](#성능-모니터링)
4. [분산 추적](#분산-추적)
5. [사용 예제](#사용-예제)
6. [현재 구현 상태](#현재-구현-상태)
7. [추가 자료](#추가-자료)

---

## 핵심 컴포넌트

### Result 타입 ✅ **완전 구현**
**헤더:** `include/kcenon/monitoring/core/result_types.h`

> **⚠️ 마이그레이션 안내**: monitoring 전용 result 타입들은 common_system의 `common::Result<T>`로 대체되어 deprecated 되었습니다. 기존 코드는 계속 작동하지만, 새 코드는 common_system 타입을 직접 사용해야 합니다.

#### 마이그레이션 가이드

| Deprecated | 대체 |
|------------|------|
| `result<T>` | `common::Result<T>` |
| `result_void` | `common::VoidResult` |
| `make_success<T>(value)` | `common::ok(value)` |
| `make_error<T>(code, msg)` | `common::make_error<T>(code, msg, module)` |
| `make_void_success()` | `common::ok()` |
| `make_void_error(code, msg)` | `common::VoidResult::err(error_info)` |
| `MONITORING_TRY(expr)` | `COMMON_RETURN_IF_ERROR(expr)` |
| `MONITORING_TRY_ASSIGN(var, expr)` | `COMMON_ASSIGN_OR_RETURN(var, expr)` |

자세한 마이그레이션 예제는 `result_types.h`를 참조하세요.

#### `result<T>` *(Deprecated)*
예외 없이 오류 처리를 위한 모나딕 result 타입. **13개의 통과 테스트로 완전히 테스트됨.**

```cpp
template<typename T>
class result {
public:
    // 생성자
    result(const T& value);
    result(T&& value);
    result(const error_info& error);

    // 값 포함 여부 확인
    bool has_value() const;
    bool is_ok() const;
    bool is_error() const;
    explicit operator bool() const;

    // 값 접근
    T& value();
    const T& value() const;
    T value_or(const T& default_value) const;

    // 오류 접근
    error_info get_error() const;

    // 모나딕 연산
    template<typename F>
    auto map(F&& f) const;

    template<typename F>
    auto and_then(F&& f) const;
};
```

#### `result_void` *(Deprecated)*
값을 반환하지 않는 연산을 위한 특수화된 result 타입.

```cpp
class result_void {
public:
    static result_void success();
    static result_void error(const error_info& error);

    bool is_ok() const;
    bool is_error() const;
    error_info get_error() const;
};
```

**사용 예제:**
```cpp
result<int> divide(int a, int b) {
    if (b == 0) {
        return result<int>(error_info{
            .code = monitoring_error_code::invalid_argument,
            .message = "Division by zero"
        });
    }
    return result<int>(a / b);
}

// 연산 체이닝
auto result = divide(10, 2)
    .map([](int x) { return x * 2; })
    .and_then([](int x) { return divide(x, 3); });
```

### 스레드 컨텍스트 ✅ **완전 구현**
**헤더:** `include/kcenon/monitoring/context/thread_context.h`

#### `thread_context`
상관관계 및 추적을 위한 스레드 로컬 컨텍스트를 관리합니다. **6개의 통과 테스트로 완전히 테스트됨.**

```cpp
class thread_context {
public:
    // 현재 스레드 컨텍스트 가져오기
    static context_metadata& current();

    // 선택적 요청 ID로 새 컨텍스트 생성
    static context_metadata& create(const std::string& request_id = "");

    // 현재 컨텍스트 삭제
    static void clear();

    // 고유 ID 생성
    static std::string generate_request_id();
    static std::string generate_correlation_id();

    // 컨텍스트 존재 여부 확인
    static bool has_current();
};
```

#### `context_metadata`
추적 및 상관관계를 위한 스레드 로컬 컨텍스트 정보.

```cpp
struct context_metadata {
    std::string request_id;
    std::string correlation_id;
    std::string trace_id;
    std::string span_id;
    std::chrono::system_clock::time_point created_at;
    std::unordered_map<std::string, std::string> baggage;
};
```

### 의존성 주입 등록
**헤더:** `include/kcenon/monitoring/di/service_registration.h`

#### `di_container`
서비스 인스턴스 관리를 위한 경량 의존성 주입 컨테이너. **9개의 통과 테스트로 완전히 테스트됨.**

```cpp
class di_container {
public:
    // 서비스 등록
    template<typename T>
    void register_transient(std::function<std::shared_ptr<T>()> factory);

    template<typename T>
    void register_singleton(std::function<std::shared_ptr<T>()> factory);

    template<typename T>
    void register_singleton_instance(std::shared_ptr<T> instance);

    // 이름이 지정된 서비스 등록
    template<typename T>
    void register_named(const std::string& name,
                       std::function<std::shared_ptr<T>()> factory);

    // 서비스 해석
    template<typename T>
    std::shared_ptr<T> resolve();

    template<typename T>
    std::shared_ptr<T> resolve_named(const std::string& name);

    // 유틸리티
    void clear();
    bool has_service(const std::string& type_name) const;
    size_t service_count() const;
};
```

**사용 예제:**
```cpp
di_container container;

// 서비스 등록
container.register_singleton<database_service>([]() {
    return std::make_shared<sqlite_database>();
});

container.register_transient<user_service>([&]() {
    auto db = container.resolve<database_service>();
    return std::make_shared<user_service>(db);
});

// 서비스 해석
auto user_svc = container.resolve<user_service>();
```

---

## 모니터링 인터페이스

### 모니터링 인터페이스
**헤더:** `include/kcenon/monitoring/interfaces/monitoring_core.h`

> **참고:** 이 헤더는 `common_system`의 `monitoring_interface.h` (IMonitor 인터페이스 정의)와의
> 이름 충돌을 피하기 위해 `monitoring_interface.h`에서 이름이 변경되었습니다. deprecated된
> forwarding 헤더는 제거되었습니다.

#### `metrics_collector`
모든 메트릭 수집기를 위한 기본 인터페이스.

```cpp
class metrics_collector {
public:
    virtual std::string get_name() const = 0;
    virtual bool is_enabled() const = 0;
    virtual result_void set_enabled(bool enable) = 0;
    virtual result_void initialize() = 0;
    virtual result_void cleanup() = 0;
    virtual result<metrics_snapshot> collect() = 0;
};
```

#### `monitorable`
모니터링될 수 있는 객체를 위한 인터페이스.

```cpp
class monitorable {
public:
    virtual std::string get_name() const = 0;
    virtual result<metrics_snapshot> get_metrics() const = 0;
    virtual result_void reset_metrics() = 0;
    virtual result<std::string> get_status() const = 0;
};
```

---

## 성능 모니터링

### Performance Monitor
**헤더:** `include/kcenon/monitoring/core/performance_monitor.h`

#### `performance_monitor`
시스템 및 애플리케이션 성능 메트릭을 모니터링합니다.

```cpp
class performance_monitor : public metrics_collector {
public:
    explicit performance_monitor(const std::string& name = "performance_monitor");

    // 범위가 지정된 타이머 생성
    scoped_timer time_operation(const std::string& operation_name);

    // 프로파일러 가져오기
    performance_profiler& get_profiler();

    // 시스템 모니터 가져오기
    system_monitor& get_system_monitor();

    // 임계값 설정
    void set_cpu_threshold(double threshold);
    void set_memory_threshold(double threshold);
    void set_latency_threshold(std::chrono::milliseconds threshold);
};
```

#### `scoped_timer`
작업 기간 측정을 위한 RAII 타이머.

```cpp
class scoped_timer {
public:
    scoped_timer(performance_profiler* profiler, const std::string& operation_name);
    ~scoped_timer();

    void mark_failed();
    void complete();
    std::chrono::nanoseconds elapsed() const;
};
```

### Adaptive Monitor
**헤더:** `include/kcenon/monitoring/adaptive/adaptive_monitor.h`

#### `adaptive_optimizer`
시스템 부하에 따라 모니터링 매개변수를 동적으로 최적화합니다.

```cpp
class adaptive_optimizer {
public:
    struct optimization_config {
        double cpu_threshold = 80.0;
        double memory_threshold = 90.0;
        double target_overhead = 5.0;
        std::chrono::seconds adaptation_interval{60};
    };

    explicit adaptive_optimizer(const optimization_config& config = {});

    result<bool> start();
    result<bool> stop();
    result<optimization_decision> analyze_and_optimize();
    result<bool> apply_optimization(const optimization_decision& decision);
};
```

---

## 분산 추적

### Distributed Tracer
**헤더:** `include/kcenon/monitoring/tracing/distributed_tracer.h`

#### `distributed_tracer`
서비스 간 분산 추적을 관리합니다.

```cpp
class distributed_tracer {
public:
    // 스팬 시작
    result<std::shared_ptr<trace_span>> start_span(
        const std::string& operation_name,
        const std::string& service_name = "monitoring_system");

    result<std::shared_ptr<trace_span>> start_child_span(
        const trace_span& parent,
        const std::string& operation_name);

    // 컨텍스트 전파
    trace_context extract_context(const trace_span& span) const;

    template<typename Carrier>
    void inject_context(const trace_context& context, Carrier& carrier);

    template<typename Carrier>
    result<trace_context> extract_context_from_carrier(const Carrier& carrier);

    // 스팬 완료
    result<bool> finish_span(std::shared_ptr<trace_span> span);
};
```

#### `trace_span`
분산 추적에서 작업 단위를 나타냅니다.

```cpp
struct trace_span {
    std::string trace_id;
    std::string span_id;
    std::string parent_span_id;
    std::string operation_name;
    std::string service_name;

    std::chrono::system_clock::time_point start_time;
    std::chrono::system_clock::time_point end_time;

    std::unordered_map<std::string, std::string> tags;
    std::unordered_map<std::string, std::string> baggage;

    enum class status_code { unset, ok, error };
    status_code status;
    std::string status_message;
};
```

---

## 사용 예제

### 기본 모니터링 설정

```cpp
// 모니터링 인스턴스 생성
monitoring_builder builder;
auto monitoring = builder
    .with_history_size(1000)
    .with_collection_interval(1s)
    .add_collector(std::make_unique<performance_monitor>())
    .with_storage(std::make_unique<sqlite_storage_backend>(config))
    .enable_compression(true)
    .build();

// 모니터링 시작
monitoring.value()->start();
```

### 헬스 체크 설정

```cpp
// 헬스 모니터 생성
health_monitor monitor;

// 헬스 체크 등록
monitor.register_check("database",
    health_check_builder()
        .with_name("database_check")
        .with_type(health_check_type::readiness)
        .with_check([]() { return check_database(); })
        .build()
);

// 의존성 추가
monitor.add_dependency("api", "database");

// 모니터링 시작
monitor.start();
```

### 분산 추적

```cpp
// 추적 시작
distributed_tracer& tracer = global_tracer();
auto span = tracer.start_span("process_request");

// 태그 추가
span.value()->tags["user_id"] = "12345";
span.value()->tags["endpoint"] = "/api/users";

// 자식 스팬 생성
auto child_span = tracer.start_child_span(*span.value(), "database_query");

// 스팬 완료
tracer.finish_span(child_span.value());
tracer.finish_span(span.value());
```

---

## 현재 구현 상태

컴포넌트별 코드 검증 지원 수준(`production`, `experimental`)은 [SUPPORT_STATUS.md](SUPPORT_STATUS.md)를 참조하세요.

- **코어 파이프라인 및 팩토리**: `performance_monitor`, `central_collector`, `thread_local_buffer`, `event_bus`, `metric_factory`, `::create()` 정적 팩토리 완전 구현.
- **컬렉터 및 플러그인**: `include/kcenon/monitoring/collectors/` 16개 헤더(15개 컬렉터 + `collector_base.h`), 하드웨어/컨테이너 플러그인 구현.
- **분산 추적 및 와이어 인코더**: `distributed_tracer`, W3C `trace_context`, `exporters/internal/{protobuf_wire,jaeger_proto,zipkin_proto}.h` 제로 의존성 와이어 직렬화 지원.
- **어댑터**: `thread_to_monitoring_adapter`, `logger_to_monitoring_adapter`, `common_system_monitor_adapter`, `performance_monitor_adapter`, `make_monitor_adapter()` 지원.

## 추가 자료

- [아키텍처 가이드](ARCHITECTURE.kr.md) - 시스템 설계 및 패턴
- [지원 현황](SUPPORT_STATUS.md) - 컴포넌트 지원 수준 매트릭스
- [예제](../examples/) - 작동하는 코드 예제
- [변경 로그](../CHANGELOG.md) - 버전 기록 및 변경 사항

---

*Last Updated: 2026-12-20*
