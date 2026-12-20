---
doc_id: "MON-GUID-002"
doc_title: "Monitoring System 문서"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "monitoring_system"
category: "GUID"
---

# Monitoring System 문서

> **SSOT**: 전체 문서 레지스트리의 단일 진실 원천(SSOT)은 [docs/README.md](README.md)입니다. 이 문서는 한국어 탐색 진입점입니다.

> **Language:** [English](README.md) | **한국어**

`monitoring_system` v1.0.0 — C++20 서비스용 관측성(Observability) 및 신뢰성 플랫폼 문서 안내입니다.

## 📚 문서 구조

### 핵심 문서
- **[README.kr.md](../README.kr.md)** - 프로젝트 개요, 주요 기능 및 빠른 시작
- **[ARCHITECTURE.kr.md](ARCHITECTURE.kr.md)** - 시스템 아키텍처, 모듈 계층, 파이프라인 및 어댑터
- **[API_REFERENCE.kr.md](API_REFERENCE.kr.md)** - 코어, 컬렉터, 알림, 익스포터 API 레퍼런스
- **[FEATURES.kr.md](FEATURES.kr.md)** - 상세 기능 안내
- **[SUPPORT_STATUS.md](SUPPORT_STATUS.md)** - 코드 검증 기반 컴포넌트 지원 수준 매트릭스
- **[CHANGELOG.md](../CHANGELOG.md)** - 릴리스 이력 및 v1.0.0 변경 사항
- **[CONTRIBUTING.kr.md](contributing/CONTRIBUTING.kr.md)** - 기여 가이드라인 및 개발 환경
- **[SECURITY.kr.md](guides/SECURITY.kr.md)** - 보안 정책 및 취약점 보고

### 성능 및 품질
- **[BASELINE.kr.md](performance/BASELINE.kr.md)** - 검증된 기준 성능 메트릭 (2026-12-20)
- **[BENCHMARKS.kr.md](BENCHMARKS.kr.md)** - 벤치마크 스위트 및 측정 방법론
- **[PRODUCTION_QUALITY.kr.md](PRODUCTION_QUALITY.kr.md)** - 품질 메트릭, 새니타이저 및 정적 분석
- **[PERFORMANCE_TUNING.kr.md](performance/PERFORMANCE_TUNING.kr.md)** - 성능 최적화 가이드
- **[KNOWN_ISSUES.md](KNOWN_ISSUES.md)** - 알려진 제한 사항 및 플랫폼별 참고 사항

### 사용자 가이드 (`docs/guides/`)
- **[QUICK_START.kr.md](guides/QUICK_START.kr.md)** - 5분 빠른 시작 가이드
- **[TUTORIAL.kr.md](guides/TUTORIAL.kr.md)** - 단계별 튜토리얼 및 예제
- **[TROUBLESHOOTING.kr.md](guides/TROUBLESHOOTING.kr.md)** - 일반적인 문제 해결
- **[NAMESPACE_MIGRATION.kr.md](guides/NAMESPACE_MIGRATION.kr.md)** - 네임스페이스 마이그레이션 가이드
- **[OTEL_COLLECTOR_SIDECAR.kr.md](guides/OTEL_COLLECTOR_SIDECAR.kr.md)** - OpenTelemetry Collector 사이드카 패턴

## 🚀 빠른 탐색

### 신규 사용자
1. 프로젝트 개요 및 빌드 옵션 확인: **[README.kr.md](../README.kr.md)**
2. 빠른 시작 및 첫 프로그램 작성: **[QUICK_START.kr.md](guides/QUICK_START.kr.md)**
3. 실습 튜토리얼 및 상세 API 확인: **[TUTORIAL.kr.md](guides/TUTORIAL.kr.md)**, **[API_REFERENCE.kr.md](API_REFERENCE.kr.md)**

### 운영자 및 성능 분석
1. 실측 기준선 및 벤치마크 확인: **[BASELINE.kr.md](performance/BASELINE.kr.md)**, **[BENCHMARKS.kr.md](BENCHMARKS.kr.md)**
2. 성능 튜닝 전략 검토: **[PERFORMANCE_TUNING.kr.md](performance/PERFORMANCE_TUNING.kr.md)**
3. 문제 해결 및 보안 정책 확인: **[TROUBLESHOOTING.kr.md](guides/TROUBLESHOOTING.kr.md)**, **[SECURITY.kr.md](guides/SECURITY.kr.md)**

### 기여자 및 통합 개발자
1. 기여 가이드라인 확인: **[CONTRIBUTING.kr.md](contributing/CONTRIBUTING.kr.md)**
2. 아키텍처 및 어댑터 패턴 학습: **[ARCHITECTURE.kr.md](ARCHITECTURE.kr.md)**
3. 에코시스템 연동 및 통합 가이드 확인: **[ECOSYSTEM.md](ECOSYSTEM.md)**, **[INTEGRATION.md](guides/INTEGRATION.md)**
4. 최근 변경 이력 검토: **[CHANGELOG.md](../CHANGELOG.md)**

## 🏗️ 시스템 개요

`monitoring_system`은 `common_system`(Tier 0) 및 `thread_system`(Tier 1)을 기반으로 동작하는 **Tier 3** 관측성 라이브러리입니다:

- **메트릭 수집 및 팩토리**: `metric_factory` 싱글톤, 16개 컬렉터 헤더(15개 컬렉터 + CRTP `collector_base`), 선택적 하드웨어/컨테이너 플러그인
- **저지연 버퍼링 및 저장소**: 스레드 로컬 버퍼(`thread_local_buffer`), `central_collector`, 정적 `::create()` 팩토리를 제공하는 `ring_buffer` / `metric_storage` / `time_series_buffer`
- **분산 추적 및 제로 의존성 와이어 코덱**: W3C Trace Context(`traceparent`) 지원 `distributed_tracer` 및 `exporters/internal/` 내장 protobuf 와이어 인코더(`protobuf_wire.h`, `jaeger_proto.h`, `zipkin_proto.h`)
- **알림, 상태 모니터링 및 신뢰성**: `alert_manager` / 규칙 파이프라인, `health_monitor`, `circuit_breaker`, `retry_policy`, `error_boundary`
- **에코시스템 어댑터**: `thread_to_monitoring_adapter`, `logger_to_monitoring_adapter`, `common_system_monitor_adapter`, `performance_monitor_adapter` (`make_monitor_adapter()`)

## 📖 역할별 학습 경로

#### **최종 사용자** (메트릭 및 추적 적용)
```
README.kr.md → QUICK_START.kr.md → TUTORIAL.kr.md → API_REFERENCE.kr.md
```

#### **시스템 운영자** (성능 검증 및 유지 관리)
```
README.kr.md → ARCHITECTURE.kr.md → BASELINE.kr.md → PERFORMANCE_TUNING.kr.md → TROUBLESHOOTING.kr.md
```

#### **기여자 및 통합 개발자**
```
README.kr.md → ARCHITECTURE.kr.md → CONTRIBUTING.kr.md → API_REFERENCE.kr.md → ../CHANGELOG.md
```

## 🔗 외부 리소스

- **[GitHub Repository](https://github.com/kcenon/monitoring_system)** - 소스 코드 및 이슈
- **[GitHub Discussions](https://github.com/kcenon/monitoring_system/discussions)** - 질의응답 및 논의
- **[GitHub Actions](https://github.com/kcenon/monitoring_system/actions)** - CI/CD 및 새니타이저 워크플로우
- **[Releases](https://github.com/kcenon/monitoring_system/releases)** - 배포 릴리스 목록

## 🆘 도움 받기

- **이슈 보고**: [GitHub Issues](https://github.com/kcenon/monitoring_system/issues)
- **질문하기**: [GitHub Discussions](https://github.com/kcenon/monitoring_system/discussions)
- **보안 취약점**: [SECURITY.kr.md](guides/SECURITY.kr.md) 가이드라인 참조
- **이메일**: kcenon@naver.com

---

*Last Updated: 2026-12-20*
