---
doc_id: "MON-PERF-005"
doc_title: "Baseline Performance Metrics (한국어)"
doc_version: "1.2.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "PERF"
---

# 기준 성능 메트릭

> **SSOT**: 이 문서는 [Baseline Performance Metrics](BASELINE.md)의 한국어 대응 문서이며, **기준 성능 메트릭**의 단일 진실 원천(SSOT)을 따릅니다.

> **Language:** [English](BASELINE.md) | **한국어**

**문서 버전**: 3.2
**작성일**: 2025-10-07
**최종 업데이트**: 2026-12-20
**시스템**: monitoring_system
**목적**: 회귀 탐지를 위한 기준 성능 메트릭 확립

---

## 개요

이 문서는 `monitoring_system`의 벤치마크 스위트와 성능 목표를 정의합니다. 실제 측정값은 CI 워크플로우(`performance-regression.yml`) 실행 시 기록되며, 결과는 `benchmark_results.json`에 저장됩니다.

**회귀 임계값**: 기준선 대비 >5% 성능 저하 시 원인 조사를 수행합니다.
**핵심 요구사항**: 모니터링 오버헤드는 측정 대상 연산 시간의 <1%를 유지해야 합니다.

---

## 테스트 환경

| 항목 | 값 |
|------|-----|
| **C++ 표준** | C++20 |
| **빌드 타입** | Release (`-O3 -DNDEBUG`) |
| **프레임워크** | Google Benchmark |
| **CMake 버전** | 3.20+ |

하드웨어 세부 정보는 Google Benchmark가 `benchmark_results.json`에 자동으로 기록합니다.

---

## 벤치마크 스위트

### 1. 메트릭 수집 -- `metric_collection_bench.cpp`

프로파일러 기록 및 조회 지연 시간을 측정합니다.

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_ProfilerRecording_Single` | 단일 프로파일링 항목 기록 | <100 ns |
| `BM_ProfilerRecording_Multiple` | 여러 프로파일링 항목 순차 기록 | <500 ns |
| `BM_ProfilerRetrieval_Single` | 단일 기록 프로파일 조회 | <200 ns |
| `BM_ProfilerRetrieval_All` | 전체 기록 프로파일 조회 | <1 us |
| `BM_ProfilerRecording_Concurrent` | 4개 스레드 동시 기록 | 선형 확장 |
| `BM_ScopedTimer_Overhead` | RAII 스코프 타이머 생성 + 소멸 | <50 ns |

### 2. 컬렉터 오버헤드 -- `collector_overhead_bench.cpp`

TLS 버퍼링, 중앙 수집 및 실제 워크로드 영향 등 모니터링 인프라 오버헤드를 측정합니다.

#### 2.1 TLS 버퍼 성능

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_TLSBuffer_Record_Single` | 스레드 로컬 버퍼에 단일 항목 기록 | <100 ns |
| `BM_TLSBuffer_Record_AutoFlush` | 자동 플러시를 유발하는 기록 | -- |
| `BM_TLSBuffer_Flush` | 중앙 컬렉터로 수동 버퍼 플러시 | <1 us |
| `BM_TLSBuffer_BufferSize` | 버퍼 크기 변형: 64, 128, 256, 512, 1024 | 준선형 증가 |

#### 2.2 중앙 컬렉터 성능

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_CentralCollector_ReceiveBatch` | 배치 수신: 64, 128, 256, 512 항목 | 선형 확장 |
| `BM_CentralCollector_SingleOperation` | 단일 연산 기록 및 수집 | <500 ns |
| `BM_CentralCollector_ManyOperations` | 10-500개 연산 기록 후 수집 | 선형 확장 |
| `BM_CentralCollector_GetProfile` | 수집된 프로파일 데이터 조회 | <1 us |

#### 2.3 모니터링 오버헤드 (워크로드 비교)

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_Workload_Baseline` | 모니터링 없는 연산 워크로드 | 기준 |
| `BM_Workload_WithMonitoring` | 모니터링 활성화된 동일 워크로드 | <1% 오버헤드 |
| `BM_IO_Workload_Baseline` | 모니터링 없는 I/O 워크로드 | 기준 |
| `BM_IO_Workload_WithMonitoring` | 모니터링 활성화된 동일 I/O 워크로드 | <1% 오버헤드 |

#### 2.4 동시성 및 메모리

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_Concurrent_TLSBuffer` | 1, 2, 4, 8 스레드 TLS 버퍼 기록 | 8T에서 >80% 확장성 |
| `BM_Concurrent_Flush` | 1, 2, 4, 8 스레드 동시 플러시 | 8T에서 >80% 확장성 |
| `BM_Memory_SampleSize` | 샘플 저장소 메모리 풋프린트 | 메트릭당 <1 KB |

### 3. 적응형 모니터 -- `adaptive_monitor_bench.cpp`

부하 수준별 설정 조회, 수집 및 적응 주기를 측정합니다.

#### 3.1 설정 조회

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_AdaptiveConfig_GetIntervalForLoad` | 부하 수준별 수집 간격 조회 | <10 ns |
| `BM_AdaptiveConfig_GetSamplingRateForLoad` | 부하 수준별 샘플링 비율 조회 | <10 ns |

#### 3.2 적응형 수집

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_AdaptiveCollector_Collect_Enabled` | 적응형 샘플링 활성화 수집 | <500 ns |
| `BM_AdaptiveCollector_Collect_Disabled` | 적응형 샘플링 비활성화 수집 | <300 ns |
| `BM_AdaptiveCollector_Adapt` | 단일 적응 주기 | <1 us |
| `BM_AdaptiveCollector_Adapt_LoadTransition` | 부하 수준 전이 시 적응 | <1 us |
| `BM_AdaptiveCollector_GetStats` | 통계 조회 | <500 ns |
| `BM_AdaptiveMonitor_RegisterCollector` | 새 컬렉터 등록 | -- |
| `BM_AdaptiveMonitor_GetAllStats` | 모든 컬렉터 통계 조회 | -- |

#### 3.3 동시 적응형 수집

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_AdaptiveCollector_Concurrent_Collect` | 4 스레드 동시 수집 | >90% 확장성 |
| `BM_AdaptiveCollector_Concurrent_CollectAndAdapt` | 4 스레드 동시 수집 + 적응 | >90% 확장성 |

#### 3.4 전략 비교

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_AdaptiveCollector_Strategy_Conservative` | 보수적 적응 전략 | 적은 적응 횟수 |
| `BM_AdaptiveCollector_Strategy_Aggressive` | 공격적 적응 전략 | 빠른 응답성 |

#### 3.5 메모리 압박

| 벤치마크 | 설명 | 목표 |
|----------|------|------|
| `BM_AdaptiveCollector_HighMemoryPressure` | 높은 메모리 압박 하 수집 | 우아한 성능 저하 |

---

## 계획된 벤치마크

다음 영역은 추가 벤치마크 커버리지가 계획되어 있습니다:

- **핵심 메트릭 타입** (counter, gauge, histogram, summary, timer) -- [#476](https://github.com/kcenon/monitoring_system/issues/476) 참조
- **이벤트 버스 처리량** -- `event_bus_bench.cpp`는 현재 플레이스홀더 상태
- **시계열 삽입 및 조회 성능**
- **태그/레이블 메트릭 오버헤드**

---

## Tier 3 최적화 결과 (이슈 #746, #747, #748)

8코어 macOS ARM64 호스트에서 Release(`-O3 -DNDEBUG`) 및 Google Benchmark(`--benchmark_min_time=0.2s --benchmark_repetitions=3`, 중앙값 `cpu_time`)로 `origin/main`과 `perf/tier3-monitoring-optimizations`를 비교 측정한 결과입니다.

| 벤치마크 | 기준선 (`origin/main`) | 최적화 (`HEAD`) | 변화율 |
|----------|------------------------|-----------------|--------|
| `BM_ProfilerRecording_Single` | 43.02 ns | 47.20 ns | +9.73% |
| `BM_ProfilerRecording_Multiple` | 318.29 ns | 227.32 ns | -28.58% |
| `BM_ProfilerRetrieval_Single` | 1918.60 ns | 1039.48 ns | -45.82% |
| `BM_ProfilerRetrieval_All` | 2677.76 ns | 1997.56 ns | -25.40% |
| `BM_ProfilerRecording_Concurrent/threads:4` | 284.83 ns | 47.14 ns | -83.45% |
| `BM_ScopedTimer_Overhead` | 77.98 ns | 79.70 ns | +2.19% |
| `BM_TLSBuffer_Record_Single` | 5.73 ns | 5.87 ns | +2.57% |
| `BM_TLSBuffer_Record_AutoFlush` | 45.93 ns | 8.99 ns | -80.42% |
| `BM_TLSBuffer_Flush` | 11642.98 ns | 2150.12 ns | -81.53% |
| `BM_TLSBuffer_BufferSize/64` | 46.20 ns | 10.11 ns | -78.12% |
| `BM_TLSBuffer_BufferSize/1024` | 45.63 ns | 8.51 ns | -81.35% |
| `BM_CentralCollector_ReceiveBatch/64` | 3216.16 ns | 961.88 ns | -70.09% |
| `BM_CentralCollector_ReceiveBatch/512` | 25944.01 ns | 6006.74 ns | -76.85% |
| `BM_CentralCollector_SingleOperation` | 10887.72 ns | 1201.98 ns | -88.96% |
| `BM_CentralCollector_ManyOperations/10` | 13123.56 ns | 3112.37 ns | -76.28% |
| `BM_CentralCollector_ManyOperations/500` | 11495.46 ns | 6906.85 ns | -39.92% |
| `BM_CentralCollector_GetProfile` | 27.12 ns | 27.00 ns | -0.45% |
| `BM_Concurrent_TLSBuffer/threads:1` | 46.03 ns | 7.31 ns | -84.11% |
| `BM_Concurrent_TLSBuffer/threads:2` | 118.41 ns | 7.68 ns | -93.51% |
| `BM_Concurrent_TLSBuffer/threads:4` | 280.22 ns | 8.11 ns | -97.11% |
| `BM_Concurrent_TLSBuffer/threads:8` | 1024.45 ns | 23.29 ns | -97.73% |
| `BM_Concurrent_Flush/threads:1` | 2989.19 ns | 500.56 ns | -83.25% |
| `BM_Concurrent_Flush/threads:2` | 7342.95 ns | 709.32 ns | -90.34% |
| `BM_Concurrent_Flush/threads:4` | 19119.53 ns | 1004.48 ns | -94.75% |
| `BM_Concurrent_Flush/threads:8` | 73586.79 ns | 4089.04 ns | -94.44% |
| `BM_Workload_WithMonitoring` | 97.79 ns | 60.12 ns | -38.52% |
| `BM_TimerRecord` | 7.32 ns | 5.02 ns | -31.41% |
| `BM_TimerRecord_ReservoirFull` | 7.28 ns | 5.08 ns | -30.21% |
| `BM_TimerPercentile` | 1.15 ns | 1.50 ns | +30.22% |
| `BM_TimerSnapshot` | 872.61 ns | 876.39 ns | +0.43% |

참고:
- `BM_ProfilerRecording_Single` (+4.18 ns)는 동시 clear 시 원시 포인터 use-after-free를 제거하기 위해 샤딩된 버킷에 `std::shared_ptr<profile_data>`를 저장하고 반환한 결과이며, 4스레드 동시 기록은 83.45%(`284.83 -> 47.14 ns`) 개선되었습니다.
- `BM_TimerPercentile` (+0.35 ns)는 기존 `const_cast` 데이터 레이스를 제거하기 위해 `timer_data::ensure_sorted()`에 `std::atomic<bool>` acquire-load 동기화(ARM64 `ldarb`)를 적용한 결과이며, `BM_TimerRecord`는 31.41%(`7.32 -> 5.02 ns`) 단축되었습니다.
- `ring_buffer`(Vyukov MPMC 슬롯 시퀀스 동기화 및 캐시 라인 분리), `metric_storage::flush()` 전체 드레이닝, `time_series::query()` O(N) 투 포인터 스윕, `event_bus` 락프리 스냅샷 디스패치, `distributed_tracer` 내보내기 락 분리, `thread_context` ID 생성은 Release, ASan, TSan 전체 단위/스레드 안전성/통합 테스트 스위트(`1117/1122` 통과; 5건은 macOS 샌드박스 하드웨어/네트워크 프로브 사전 실패)에서 검증되었습니다.

---

## `thread_system` P0-P3 (`1e025c97`) / Tier 2 갱신 이후 재검증

업데이트된 Tier 0-2 `main` 체크아웃(`common_system` `31978e90`, `thread_system` `1e025c97`, `logger_system` `aa67751`)을 대상으로 8코어 macOS ARM64 호스트에서 Release(`-O3 -DNDEBUG`) 및 Google Benchmark(`--benchmark_min_time=0.2s --benchmark_repetitions=3`, 중앙값 `cpu_time`)로 `monitoring_system`(`d73cddef`)을 아웃오브트리 재검증했습니다.

### 통합 요약

- `monitoring_system`은 형제 디렉터리 `add_subdirectory`(`MONITORING_HAS_THREAD_SYSTEM`)를 통해 `thread_system`(`1e025c97`, 타깃 `utilities`)을 링크하고, `common_system`(`31978e90`) 인터페이스(`IMonitor`, `IMonitorable`, `ILogger`, 전송 인터페이스)를 사용합니다.
- `thread_to_monitoring_adapter`는 `kcenon::thread::service_container::global()`에서 `kcenon::common::interfaces::IMonitorable`을 해석하며, `logger_system`(`aa67751`)은 `common::interfaces::ILogger`를 통한 런타임 바인딩을 유지합니다(`KCENON_WITH_LOGGER_SYSTEM=OFF` 기본값).
- 핵심 모니터링 핫 패스(`performance_profiler`, `thread_local_buffer`, `central_collector`, `event_bus`, `metric_storage`, `distributed_tracer`, `ring_buffer`, `timer_data`)는 `thread_system::thread_pool`에 작업을 제출하지 않고 전용 내부 동기화 및 워커를 사용하므로 `thread_system` P0-P3 변경으로 인한 성능 회귀가 없습니다.

### 코어 기준선 비교 (전체 스위트)

| 벤치마크 | 이전 빌드 (`d73cddef`) | Tier 0-2 재빌드 (`1e025c97` / `aa67751`) | 변화율 |
|----------|------------------------|------------------------------------------|--------|
| `BM_ProfilerRecording_Single` | 48.75 ns | 46.27 ns | -5.09% |
| `BM_ProfilerRecording_Multiple` | 226.34 ns | 225.77 ns | -0.25% |
| `BM_ProfilerRetrieval_Single` | 1042.68 ns | 1004.00 ns | -3.71% |
| `BM_ProfilerRetrieval_All` | 1999.57 ns | 1984.27 ns | -0.77% |
| `BM_ProfilerRecording_Concurrent/threads:4` | 47.37 ns | 47.94 ns | +1.21% |
| `BM_ScopedTimer_Overhead` | 152.62 ns | 150.53 ns | -1.37% |
| `BM_TLSBuffer_Record_Single` | 17.25 ns | 17.11 ns | -0.84% |
| `BM_TLSBuffer_Record_AutoFlush` | 8.93 ns | 8.88 ns | -0.59% |
| `BM_TLSBuffer_Flush` | 2117.64 ns | 2121.66 ns | +0.19% |
| `BM_TLSBuffer_BufferSize/64` | 10.10 ns | 10.11 ns | +0.06% |
| `BM_TLSBuffer_BufferSize/1024` | 8.54 ns | 8.55 ns | +0.01% |
| `BM_CentralCollector_ReceiveBatch/64` | 954.75 ns | 947.67 ns | -0.74% |
| `BM_CentralCollector_ReceiveBatch/512` | 6156.88 ns | 5979.20 ns | -2.89% |
| `BM_CentralCollector_SingleOperation` | 1199.17 ns | 1203.58 ns | +0.37% |
| `BM_CentralCollector_ManyOperations/10` | 3115.85 ns | 3125.70 ns | +0.32% |
| `BM_CentralCollector_ManyOperations/500` | 6981.65 ns | 7013.47 ns | +0.46% |
| `BM_CentralCollector_GetProfile` | 27.36 ns | 26.97 ns | -1.41% |
| `BM_Concurrent_TLSBuffer/threads:1` | 7.34 ns | 7.29 ns | -0.67% |
| `BM_Concurrent_TLSBuffer/threads:2` | 7.68 ns | 7.67 ns | -0.12% |
| `BM_Concurrent_TLSBuffer/threads:4` | 8.09 ns | 8.13 ns | +0.43% |
| `BM_Concurrent_TLSBuffer/threads:8` | 21.88 ns | 22.62 ns | +3.37% |
| `BM_Concurrent_Flush/threads:1` | 503.53 ns | 503.74 ns | +0.04% |
| `BM_Concurrent_Flush/threads:2` | 693.32 ns | 697.20 ns | +0.56% |
| `BM_Concurrent_Flush/threads:4` | 999.77 ns | 1003.24 ns | +0.35% |
| `BM_Concurrent_Flush/threads:8` | 4214.57 ns | 4200.02 ns | -0.35% |
| `BM_Workload_WithMonitoring` | 59.88 ns | 59.29 ns | -0.99% |
| `BM_TimerRecord` | 5.05 ns | 5.04 ns | -0.02% |
| `BM_TimerRecord_ReservoirFull` | 5.12 ns | 5.11 ns | -0.19% |
| `BM_TimerPercentile` | 1.50 ns | 1.50 ns | -0.13% |
| `BM_TimerSnapshot` | 870.42 ns | 870.73 ns | +0.04% |

### 적응형 및 코어 메트릭 벤치마크 (전체 스위트)

| 벤치마크 | 이전 빌드 (`d73cddef`) | Tier 0-2 재빌드 (`1e025c97` / `aa67751`) | 변화율 |
|----------|------------------------|------------------------------------------|--------|
| `BM_AdaptiveConfig_GetIntervalForLoad` | 0.31 ns | 0.32 ns | +0.42% |
| `BM_AdaptiveConfig_GetSamplingRateForLoad` | 0.32 ns | 0.32 ns | -1.90% |
| `BM_AdaptiveCollector_Collect_Enabled` | 99.41 ns | 97.05 ns | -2.38% |
| `BM_AdaptiveCollector_Collect_Disabled` | 87.37 ns | 86.38 ns | -1.14% |
| `BM_AdaptiveCollector_Adapt` | 14.76 ns | 14.69 ns | -0.51% |
| `BM_AdaptiveCollector_Adapt_LoadTransition` | 29.34 ns | 29.23 ns | -0.38% |
| `BM_AdaptiveCollector_GetStats` | 21.67 ns | 21.65 ns | -0.10% |
| `BM_AdaptiveCollector_Concurrent_Collect/threads:4` | 112.83 ns | 114.01 ns | +1.05% |
| `BM_AdaptiveCollector_Concurrent_CollectAndAdapt/threads:4` | 108.59 ns | 109.82 ns | +1.13% |
| `BM_AdaptiveMonitor_RegisterCollector` | 161.93 ns | 158.68 ns | -2.01% |
| `BM_AdaptiveMonitor_GetAllStats` | 390.90 ns | 391.13 ns | +0.06% |
| `BM_CounterIncrement` | 18.04 ns | 18.04 ns | -0.02% |
| `BM_CounterValueRetrieval` | 0.47 ns | 0.48 ns | +0.30% |
| `BM_GaugeSet` | 18.23 ns | 18.14 ns | -0.49% |
| `BM_GaugeGet` | 0.48 ns | 0.48 ns | -0.52% |
| `BM_HistogramUpdate` | 6.20 ns | 5.98 ns | -3.58% |
| `BM_HistogramUpdate_HotPath` | 4.80 ns | 4.77 ns | -0.81% |
| `BM_TimerScopeOverhead` | 44.91 ns | 44.66 ns | -0.57% |
| `BM_MetricBatchAdd/10` | 242.27 ns | 240.13 ns | -0.88% |
| `BM_MetricBatchAdd/1000` | 20823.05 ns | 20919.55 ns | +0.46% |
| `BM_MetricNameHash` | 0.34 ns | 0.31 ns | -6.74% |
| `BM_Workload_Baseline` | 0.32 ns | 0.32 ns | -0.46% |
| `BM_IO_Workload_Baseline` | 1435.48 ns | 1408.63 ns | -1.87% |
| `BM_IO_Workload_WithMonitoring` | 1461.31 ns | 1455.14 ns | -0.42% |

참고:
- 동일 Tier 0-2 재빌드의 격리된 `--benchmark_filter` 실행에서 `BM_TLSBuffer_Record_Single`은 `5.72 ns`(이전 `5.87 ns`), `BM_ScopedTimer_Overhead`는 `79.2 ns`(이전 `79.70 ns`)로 측정되었습니다. 전체 스위트 실행에서는 선행 멀티스레드 및 `PauseTiming` 벤치마크 이후 macOS CPU/열 상태 변화가 두 바이너리에 동일하게 반영됩니다(`17.25 -> 17.11 ns` 및 `152.62 -> 150.53 ns`).
- 단위, 스레드 안전성 및 통합 테스트 스위트(총 `1123` CTest 케이스)는 Release(`1118/1123`), Debug ASan+UBSan(`1118/1123`, 비계측 Homebrew `libgtest.a`용 `ASAN_OPTIONS=detect_container_overflow=0`, ASan/UBSan 결함 0건), Debug TSan(`1118/1123`, TSan 결함 0건)에서 통과합니다. `TimerMetricsTest.*`(`16/16`), `MonitoringThreadSafetyTest.*`(`7/7`), `PerformanceProfilerThreadSafetyTest.*`(`3/3`), `PerformanceMonitorThreadSafetyTest.*`(`2/2`) 모두 통과하며, 나머지 5건(`BatteryCollectorTest.CanBeDisabled`, `BatteryCollectorTest.MetricsHaveCorrectTags`, `BatteryCollectorTest.TimeEstimatesAreReasonable`, `NetworkInfoCollectorTest.HasTcpConnectionsOnUnix`, `MetricsProviderTest.TemperatureAvailabilityCheck`)은 macOS 샌드박스 하드웨어/네트워크 프로브의 사전 존재 실패입니다.

---

## 벤치마크 실행 방법

```bash
# 빌드
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMONITORING_BUILD_BENCHMARKS=ON
cmake --build build --target monitoring_benchmarks

# 실행 (콘솔 출력)
./build/benchmarks/monitoring_benchmarks

# 실행 (CI 비교용 JSON 출력)
./build/benchmarks/monitoring_benchmarks \
  --benchmark_format=json \
  --benchmark_out=benchmark_results.json
```

---

## 회귀 탐지

### 핵심 성능 요구사항

| 요구사항 | 임계값 |
|----------|--------|
| 모니터링 오버헤드 | 측정 연산 시간의 <1% |
| 프로파일러 기록 | <100 ns |
| 스코프 타이머 오버헤드 | <50 ns |
| 스레드 확장 효율 | 8 스레드에서 >80% |
| 메트릭당 메모리 | <1 KB |
| 적응형 설정 조회 | <10 ns |
| 직접 호출 대비 적응형 오버헤드 | <20% |

### CI 워크플로우

`performance-regression.yml` 워크플로우는 다음을 수행합니다:
1. Release 모드로 벤치마크 빌드
2. JSON 출력으로 전체 스위트 실행
3. 이전 기준선과 비교
4. >5% 회귀 발생 시 플래그 지정

---

## 변경 이력

| 날짜 | 버전 | 변경 사항 |
|------|------|-----------|
| 2025-10-07 | 1.0 | 초기 기준선 문서 생성 |
| 2025-11-26 | 2.0 | 사용자 친화적 및 기술 벤치마크 통합 |
| 2026-02-12 | 3.0 | 미측정 플레이스홀더 66개 제거 및 실제 벤치마크 중심 재구성 |
| 2026-12-20 | 3.1 | `origin/main` 대비 Tier 3 (#746, #747, #748) 벤치마크 비교 기록 |
| 2026-12-20 | 3.2 | 업데이트된 Tier 0-2 main(`thread_system` P0-P3 `1e025c97`, `logger_system` `aa67751`) 대비 Release/ASan+UBSan/TSan 및 기준선 재검증 |
