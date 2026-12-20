---
doc_id: "MON-PERF-001"
doc_title: "Monitoring System - 성능 벤치마크"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "PERF"
---

# Monitoring System - 성능 벤치마크

> **SSOT**: 이 문서는 [BENCHMARKS.md](BENCHMARKS.md)의 한국어 대응 문서이며, 실측 기준선은 [performance/BASELINE.kr.md](performance/BASELINE.kr.md) / [performance/BASELINE.md](performance/BASELINE.md)에서 관리합니다.

**언어:** [English](BENCHMARKS.md) | **한국어**

**버전**: 1.0.0
**최종 업데이트**: 2026-12-20
**플랫폼**: 8코어 macOS ARM64 호스트, Release (`-O3 -DNDEBUG`), Google Benchmark (`--benchmark_min_time=0.2s --benchmark_repetitions=3`, 중앙값 `cpu_time`)

---

## 요약

`monitoring_system`은 스레드 로컬 버퍼링 및 락프리/샤딩 최적화를 통해 저지연 핫 패스 기록과 서브 나노초 조회 성능을 제공합니다(`2026-12-20` [performance/BASELINE.kr.md](performance/BASELINE.kr.md) 검증):

**핵심 하이라이트 (2026-12-20 실측)**:
- **`BM_TLSBuffer_Record_Single`**: **5.72 ns** (격리 실행) / **17.11 ns** (전체 스위트)
- **`BM_Concurrent_TLSBuffer/threads:8`**: **22.62 ns** (최적화 전 `1024.45 ns` 대비 **-97.73%**)
- **`BM_CounterIncrement`** / **`BM_CounterValueRetrieval`**: **18.04 ns** / **0.48 ns**
- **`BM_GaugeSet`** / **`BM_GaugeGet`**: **18.14 ns** / **0.48 ns**
- **`BM_HistogramUpdate_HotPath`**: **4.77 ns**
- **`BM_TimerRecord`** / **`BM_TimerPercentile`**: **5.04 ns** / **1.50 ns**
- **`BM_AdaptiveConfig_GetIntervalForLoad`**: **0.32 ns**
- **CTest 검증**: Release (`1118/1123`), Debug ASan+UBSan (`1118/1123`, 결함 0건), Debug TSan (`1118/1123`, 결함 0건)

---

## 핵심 성능 메트릭 (2026-12-20 Google Benchmark 기준선)

| 벤치마크 | 측정값 (`cpu_time`) | 비고 |
|----------|---------------------|------|
| `BM_TLSBuffer_Record_Single` | 5.72 ns (격리) / 17.11 ns (전체) | 락프리 TLS 기록 |
| `BM_TLSBuffer_Record_AutoFlush` | 8.88 ns | 기준 대비 -80.42% |
| `BM_Concurrent_TLSBuffer/threads:1` | 7.29 ns | 기준 대비 -84.11% |
| `BM_Concurrent_TLSBuffer/threads:8` | 22.62 ns | 기준(`1024.45 ns`) 대비 -97.73% |
| `BM_Concurrent_Flush/threads:8` | 4200.02 ns | 기준(`73586.79 ns`) 대비 -94.44% |
| `BM_ProfilerRecording_Single` | 46.27 ns | 스레드 안전 샤딩 `shared_ptr` |
| `BM_ProfilerRecording_Concurrent/threads:4` | 47.94 ns | 기준(`284.83 ns`) 대비 -83.45% |
| `BM_CounterIncrement` | 18.04 ns | 코어 카운터 증가 |
| `BM_CounterValueRetrieval` | 0.48 ns | 락프리 원자적 읽기 |
| `BM_GaugeSet` / `BM_GaugeGet` | 18.14 ns / 0.48 ns | 코어 게이지 |
| `BM_HistogramUpdate_HotPath` | 4.77 ns | 핫 패스 히스토그램 업데이트 |
| `BM_TimerRecord` / `BM_TimerPercentile` | 5.04 ns / 1.50 ns | 원자적 acquire-load 정렬 플래그 |
| `BM_TimerScopeOverhead` | 44.66 ns | 스코프 타이머 오버헤드 |
| `BM_AdaptiveConfig_GetIntervalForLoad` | 0.32 ns | 부하 수준별 간격 조회 |
| `BM_Workload_WithMonitoring` | 59.29 ns | 기준(`97.79 ns`) 대비 -38.52% |

54개 전체 벤치마크 비교표 및 `thread_system`(`1e025c97`), `logger_system`(`aa67751`) 통합 재검증 세부 내용은 [performance/BASELINE.kr.md](performance/BASELINE.kr.md)를 참조하세요.

---

## 벤치마크 재현 방법

```bash
# Release 모드로 벤치마크 빌드
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMONITORING_BUILD_BENCHMARKS=ON
cmake --build build --target monitoring_benchmarks

# 실행
./build/benchmarks/monitoring_benchmarks

# JSON 출력 저장
./build/benchmarks/monitoring_benchmarks \
  --benchmark_format=json \
  --benchmark_out=benchmark_results.json
```

**참고**: 최신 태그 릴리스는 `v0.1.0`(`CMakeLists.txt` 버전 `1.0.0`)이며, 자동 회귀 검사는 [Performance Regression 워크플로우](../.github/workflows/performance-regression.yml)에서 수행됩니다.

---

## 관련 문서

- [기준 성능 메트릭](performance/BASELINE.kr.md) - 전체 기준선 및 회귀 임계값
- [아키텍처 가이드](ARCHITECTURE.kr.md) - 성능을 위한 시스템 설계
- [API 레퍼런스](API_REFERENCE.kr.md) - API 세부 레퍼런스
- [빠른 시작 가이드](guides/QUICK_START.kr.md) - 모니터링 시작하기
