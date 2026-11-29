# Coral - C++17 Cross-Platform Common Core Library (v2.0)

**Coral**은 애플리케이션과 서버·시스템 라이브러리 개발에 공통으로 요구되는 기반 기능들을 외부 필수 의존성 없이 제공하는 **크로스 플랫폼(Linux / macOS / Windows) C++17 공용 코어 라이브러리**입니다.

---

## 주요 특징

- **설치 시스템 맞춤형 CMake 빌드**: 호스트 OS, 컴파일러(`GCC`, `Clang`, `MSVC`), CPU 아키텍처, LTO(Link-Time Optimization) 지원 여부 및 선택적 외부 SDK(`libcurl`, `zlib`, `bzip2`, `Oracle OCCI`, `Actian Vector IIAPI`) 설치 여부를 자동 감지(`AUTO`)하여 최적 컴파일합니다.
- **`src/` 통합 도메인 아키텍처**: 모든 헤더(`.h`)와 구현(`.cpp`)을 9개 핵심 도메인(`core`, `types`, `utility`, `data`, `io`, `concurrency`, `system`, `net`, `db`)으로 체계화했습니다.
- **풍부한 내장 공용 컴포넌트**:
  - **Core & Types**: `result<value_t, error_t>`, `scope_guard`(`CORAL_DEFER`), 연속 메모리 `mat_2d`/`mat_3d`, 엔디안 안전 `byte_buffer`, 프레임 기반 `net_msg_t`
  - **Utility & Data**: 무할당 `string_view` 가공, `Base64`/`Hex`/`URL` 인코딩, 자체 내장 `SHA-256`/`CRC32`/`FNV-1a`, Welford 통계, `UUID v4` & `Snowflake ID`, `rate_limiter`, `cli_parser`, 표준 `json` · `xml` · `csv` 파서/직렬화기, TTL 지원 `lru_cache`
  - **Concurrency**: `rw_lock`, TTAS `spin_lock`, `synchronized<elem_t>`, 협력적 `thread`, MPMC `blocking_queue`, 세마포어/래치/배리어, 우선순위 & `parallel_for` 지원 `thread_pool`, `timer_scheduler`, `event_bus`, `object_pool`
  - **System, IO, Net & DB**: INI/`${ENV}` 치환 `config`, 크기 로테이션·비동기 `log_manager`, `process_runner`, `sys_info`, `signal_handler`, 원자적 쓰기 `file_object`, `file_watcher`, 크로스 플랫폼 TCP `net_server`/`net_client`, 범용 `connection_pool` 및 `ora_dbm`/`vec_dbm`/`file_trans`

---

## 디렉토리 구조

| 경로 | 설명 |
| --- | --- |
| `src/` | 모든 라이브러리 헤더(`.h`) 및 소스(`.cpp`) 파일 (9개 도메인 디렉토리 + `coral.h`) |
| `cmake/` | 시스템/컴파일러 옵션, 외부 SDK 탐지 모듈, `coralConfig.cmake` 및 `pkg-config` 템플릿 |
| `config/` | 기본 런타임 설정 샘플 (`config_coral.txt`) |
| `tests/` | CTest 기반 단위 및 통합 자동화 테스트 스위트 |
| `examples/` | 도메인별 실전 실행 예제 프로그램 |
| `docs/` | **상세 한국어 개발자/사용자 매뉴얼 ([docs/INDEX.md](./docs/INDEX.md))** |

---

## 빠른 빌드 및 테스트

### Linux / macOS
```bash
cmake --preset linux-release
cmake --build --preset linux-release -j
ctest --preset linux-release --output-on-failure
sudo cmake --install build/linux-release
```

### Windows (Visual Studio / MSVC)
```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release -j
ctest --preset windows-msvc-release --output-on-failure
cmake --install build/windows-msvc-release --config Release --prefix C:/coral
```

---

## 상세 매뉴얼

설치 옵션, 외부 CMake 프로젝트 연동(`find_package(coral)`), 각 모듈의 상세 API 및 코드 예제는 **[docs/INDEX.md](./docs/INDEX.md)** 를 참조하세요.

- [빌드 및 설치 가이드](./docs/BUILD_AND_INSTALL.md)
- [코어 및 타입 시스템 매뉴얼](./docs/CORE_AND_TYPES.md)
- [유틸리티 및 구조화 데이터 매뉴얼](./docs/UTILITY_AND_DATA.md)
- [동시성 및 병렬 처리 매뉴얼](./docs/CONCURRENCY.md)
- [시스템·파일 I/O·네트워크·DB 매뉴얼](./docs/SYSTEM_IO_NET_DB.md)
- [v1.0 → v2.0 마이그레이션 가이드](./docs/MIGRATION_GUIDE.md)
