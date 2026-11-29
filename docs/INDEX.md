# Coral v2.0 사용자 및 개발자 매뉴얼

**Coral (Core Library for Applications and Libraries)** 은 서버·데몬·CLI 도구·데이터 파이프라인 개발에 필요한 핵심 기능을 외부 필수 의존성 없이 제공하는 **크로스 플랫폼 C++17 범용 공용 라이브러리**입니다.

---

## 매뉴얼 목차

1. **[빌드 및 설치 가이드 (BUILD_AND_INSTALL.md)](./BUILD_AND_INSTALL.md)**  
   시스템 자동 감지 CMake 옵션, OS별(Linux / macOS / Windows) 빌드·설치·제거, 외부 프로젝트(`find_package`, `FetchContent`, `pkg-config`) 연동 방법
2. **[코어 및 타입 시스템 매뉴얼 (CORE_AND_TYPES.md)](./CORE_AND_TYPES.md)**  
   플랫폼 추상화, 버전/환경 경로, 예외 계층, `result<T, E>`, `scope_guard`(`CORAL_DEFER`), 기하(`point`, `rect`), 연속 메모리 행렬(`mat_2d`, `mat_3d`), 바이너리 직렬화(`byte_buffer`, `net_msg_t`)
3. **[유틸리티 및 구조화 데이터 매뉴얼 (UTILITY_AND_DATA.md)](./UTILITY_AND_DATA.md)**  
   문자열 가공, 인코딩 및 암호 해시(`URL`, `Hex`, `Base64`, `CRC32`, `FNV-1a`, `SHA-256`), 시간·스톱워치·`rate_limiter`, Welford 통계, 난수·`UUID v4`·`Snowflake ID`, `cli_parser`, `json`, `xml`, `csv`, `lru_cache`
4. **[동시성 및 병렬 처리 매뉴얼 (CONCURRENCY.md)](./CONCURRENCY.md)**  
   협력적 중지 `thread`, 락 전략(`thread_lock`, `rw_lock`, `spin_lock`, `synchronized<elem_t>`), `blocking_queue`, 세마포어·래치·배리어, 우선순위·병렬 `thread_pool`(`parallel_for`), `timer_scheduler`, `event_bus`, `object_pool`
5. **[시스템·파일 I/O·네트워크·DB 매뉴얼 (SYSTEM_IO_NET_DB.md)](./SYSTEM_IO_NET_DB.md)**  
   INI/환경변수 `config`, 로테이션·비동기 `log_manager`, 타임아웃 워치독(`alarm_controller`), `process_runner`, `sys_info`, `signal_handler`, 원자적 `file_object`, `file_watcher`, `file_trans`(libcurl), TCP `net_server`/`net_client`, 범용 `connection_pool`, `ora_dbm`/`vec_dbm`
6. **[마이그레이션 가이드 (MIGRATION_GUIDE.md)](./MIGRATION_GUIDE.md)**  
   기존 Coral v1.0(`Makefile`)에서 v2.0(`CMake`)으로 전환 시 변경점 및 해결된 주요 결함 정리

---

## 모듈 아키텍처

```mermaid
flowchart LR
    CORE["core\n(platform, result, scope_guard)"] --> TYPES["types\n(mat_2d/3d, byte_buffer)"]
    CORE --> CONC["concurrency\n(locks, thread_pool, queue, event_bus)"]
    TYPES & CONC --> UTIL["utility\n(string, sha256, datetime, cli)"]
    UTIL --> DATA["data\n(json, xml, csv, lru_cache)"]
    UTIL & CONC --> SYS["system\n(config, log, process, sys_info)"]
    SYS --> IO["io\n(file_object, watcher, curl)"]
    SYS & TYPES --> NET["net\n(net_server, net_client)"]
    SYS & TYPES --> DB["db\n(connection_pool, ora_dbm, vec_dbm)"]
```

---

## 5분 빠른 시작 (Quick Start)

### 1. 헤더 포함 방식
Coral은 프로젝트 취향과 기존 코드 호환성에 맞춰 세 가지 `#include` 스타일을 모두 지원합니다.

```cpp
// 1) 전체 통합 우산 헤더 (가장 간편함)
#include <coral/coral.h>

// 2) 필요한 모듈만 선택 포함 (컴파일 속도 최적화)
#include <coral/data/json.h>
#include <coral/concurrency/thread_pool.h>

// 3) 레거시 v1.0 호환 방식
#include "coral.h"
```

### 2. 기본 사용 예제

```cpp
#include <coral/coral.h>
#include <iostream>

int main() {
    coral::set_app_name("my_service");

    // 1. 무의존성 JSON 생성 및 SHA-256 해시 계산
    coral::json info = coral::json::object();
    info["id"] = coral::uuid_v4();
    info["checksum"] = coral::sha256_hex("hello coral");
    info["cores"] = static_cast<int>(coral::cpu_core_count());
    std::cout << info.dump(2) << "\n";

    // 2. 스레드풀 병렬 연산
    coral::thread_pool pool(4);
    std::vector<int> values = {1, 2, 3, 4, 5};
    auto doubled = pool.parallel_map(values, [](int v) { return v * 2; });

    CORAL_LOG_INFO("Service initialized with " + std::to_string(doubled.size()) + " items");
    return 0;
}
```
