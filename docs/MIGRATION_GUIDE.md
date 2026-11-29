# Coral v1.0 → v2.0 마이그레이션 가이드

본 문서는 기존 Makefile 기반 Coral v1.0에서 CMake 기반 Coral v2.0으로 업그레이드할 때의 구조적 개선 사항, 수정된 주요 버그, 호환성 안내를 다룹니다.

---

## 1. 하위 호환성 요약

기존 애플리케이션 코드가 수정 없이 그대로 빌드되도록 다음 호환 계층을 유지했습니다:
- `#include "coral.h"`, `#include "utility.h"`, `#include "thread_pool.h"` 등 기존 파일명 기반 `#include`가 그대로 동작합니다(신규 코드에서는 `#include <coral/coral.h>` 또는 `#include <coral/data/json.h>` 스타일을 권장합니다).
- `extlib::any`, `extlib::filesystem` 매크로 별칭이 `std`로 매핑되어 유지됩니다.
- **전역 `snake_case` 코딩 스타일 일원화**: 모든 클래스, 구조체, 타입 별칭(`vec_str`, `umap_str_str`, `mat_dbl` 등), 열거형(`rotate_angle::cw_90`, `file_status::created`, `time_string_format::number_date_1`, `log_level_inform` 등), 메서드(`coral::thread::run()`, `random::set_range()`, `random::exec_number_generate()`), 매개변수 및 상수(`invalid_socket`)를 C++ 표준 라이브러리 스타일의 일관된 `snake_case`로 통일했습니다.

---

## 2. 빌드 및 링크 변경 사항

| 구분 | v1.0 (기존) | v2.0 (현재) |
| --- | --- | --- |
| **빌드 도구** | 고정형 `Makefile` (`g++`, Linux 전용) | 크로스 플랫폼 `CMakeLists.txt` + `CMakePresets.json` |
| **전처리기 매크로** | 사용자가 `-D_BIGDATA`, `-D__GNU_MODERN_CPP_THREAD_SUPPORT__` 수동 지정 | 빌드 시 자동 생성되는 `coral_config.h`가 시스템 감지 결과를 자동 반영 |
| **`gv_app_name` 전역 변수** | 애플리케이션이 `std::string gv_app_name;`을 전역 정의하지 않으면 링크 실패 | 제거됨 (`coral::set_app_name("...")` 사용; 기존 코드에 변수가 남아 있어도 무해함) |
| **Oracle `occi.h` 의존성** | `types.h`가 무조건 포함하여 미설치 서버에서 전체 빌드 불가 | `ora_dbm.h`로 격리 및 CMake `AUTO` 감지 적용 |

---

## 3. v2.0에서 해결된 주요 버그 및 동작 정상화 목록

1. **환경변수 미설정 시 시작 즉시 크래시(`SIGSEGV`) 해결**: `CORAL_HOME` 미설정 시 `std::getenv` 널 포인터 역참조를 제거하고 `"."`로 안전 폴백합니다.
2. **스택 로컬 뮤텍스 레이스 컨디션 해결**: `CORAL_D_TRACE`, `print_string`, `append_string`, `log_manager::write`, `ora_dbm`에서 호출마다 지역 뮤텍스를 생성해 동기화가 무력화되던 결함을 수정했습니다.
3. **`trim_string` 오작동 수정**: `"  hello world  "` 입력 시 첫 공백에서 잘라 `"hello"`를 반환하던 버그를 `"hello world"`로 정상화했습니다.
4. **`elapsed_time::usec()` 단위 오차 수정**: `sec() * 100000`(`1e5`) 오타를 정확한 마이크로초 단위인 `sec() * 1e6`으로 수정했습니다.
5. **`log_manager` 배열 범위 초과(Out-of-Bounds) 수정**: `LOG_LEVEL`과 `LOG_DESC` 인덱스를 일치시켰습니다.
6. **`mat_2d` 컴파일 오류 및 `rect::ul()` 댕글링 참조 해결**: 미존재 메서드(`get_row_size`) 호출, 포인터 생성자의 첫 원소 중복 복사 버그, 비정방 행렬 90도 회전 시 범위 초과 버그를 모두 해결하고 단일 연속 메모리 버퍼로 최적화했습니다.
7. **`net_msg_t` 부동소수점 및 64비트 정수 손상 해결**: `float`를 `double`로 변환해 앞 4바이트만 전송하던 버그를 IEEE-754 네트워크 엔디안 직렬화로 수정하고 프레임 단위 단일 시스템콜 송수신을 적용했습니다.
8. **`alarm_controller` 비동기 시그널 예외 UB 제거**: `SIGALRM` 시그널 핸들러 내부에서 C++ 예외를 던지던 정의되지 않은 동작을 스레드 안전 타임아웃 워치독 및 `coral::run_with_timeout`으로 교체했습니다.
9. **`ora_dbm` 무한 재접속 루프 및 `vec_dbm` 비표준 VLA 제거**: 재접속 카운터 증가 누락을 수정하고 가변 길이 배열을 표준 `std::vector`로 교체했습니다.
