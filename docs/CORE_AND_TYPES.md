# 코어 및 타입 시스템 매뉴얼 (`src/core/`, `src/types/`)

본 문서는 Coral의 기반 계층(`platform`, `version`, `variables`, `exception`, `result`, `scope_guard`)과 수치·직렬화 타입(`point`, `rect`, `mat_2d`, `mat_3d`, `byte_buffer`, `net_msg_t`)을 설명합니다.

---

## 1. 버전 및 런타임 경로 (`version.h`, `variables.h`)

- `coral::version_string()`: `"2.0.0"` 형태의 버전 문자열 반환.
- `coral::build_info()`: OS, CPU 아키텍처, 컴파일러, 활성화된 선택 모듈(`curl`, `zlib`, `oracle` 등) 요약 문자열 반환.
- 환경변수 `CORAL_HOME`이 설정되어 있으면 해당 디렉토리를 기본 루트로 사용하며, 설정되어 있지 않더라도 크래시 없이 안전하게 `"."`(현재 경로)로 폴백합니다.

```cpp
#include <coral/coral.h>

coral::set_app_name("order_engine");
coral::set_main_dir("/var/lib/order_engine");

std::string log_dir = coral::dir_log();       // "/var/lib/order_engine/log/"
std::string cfg_dir = coral::dir_config();    // "/var/lib/order_engine/config/"
```

---

## 2. 예외 처리 및 `result<T, E>` (`exception.h`, `result.h`)

### 예외 계층 (`coral::exception`)
모든 예외는 `std::exception`을 상속하는 `coral::exception`에서 파생되며 에러 코드(`code()`)를 함께 보유합니다.
- 주요 파생 클래스: `domain_error`, `timeout_error`, `memory_alloc_error`, `data_init_error`, `data_find_error`, `database_error`, `container_empty_error`, `process_error`, `instance_init_error`, `stream_error`, `network_error`, `thread_error`, `parse_error`.
- `CORAL_THROW(coral::domain_error, "invalid id")` 매크로를 사용하면 발생 파일명·라인·함수명이 메시지에 자동 기록됩니다.

### 무예외 모나딕 결과 (`coral::result<T, E>`)
핫 패스(Hot-path)나 파싱 루틴에서 예외 비용 없이 성공 값 또는 에러를 전달할 수 있습니다.

```cpp
#include <coral/core/result.h>

coral::result<int> parse_port(int raw) {
    if (raw <= 0 || raw > 65535) {
        return coral::make_error("Port out of range", 100);
    }
    return raw;
}

auto res = parse_port(8080).map([](int p) { return p + 1; });
if (res) {
    int port = res.value(); // 8081
} else {
    std::cerr << res.error().message << "\n";
}
```

---

## 3. RAII 스코프 가드 (`scope_guard.h`)

리소스 정리 누락과 롤백 처리를 안전하게 자동화합니다.

| 가드 종류 | 실행 조건 | 주요 용도 |
| --- | --- | --- |
| `scope_exit` / `CORAL_DEFER(...)` | 스코프 탈출 시 무조건 실행 | 파일 핸들, C API 메모리/소켓 해제 |
| `scope_fail` | 예외가 발생하여 탈출할 때만 실행 | 트랜잭션 롤백, 임시 상태 복구 |
| `scope_success` | 예외 없이 정상 반환될 때만 실행 | 커밋 확정 로그, 통계 카운터 반영 |

```cpp
void process_transaction() {
    FILE* fp = std::fopen("data.bin", "rb");
    CORAL_DEFER(if (fp) std::fclose(fp));

    auto rollback = coral::make_scope_fail([&]() {
        // 작업 도중 예외 발생 시에만 자동 호출됨
    });
}
```

---

## 4. 기하 및 연속 메모리 행렬 (`types.h`)

### `point<T>` & `rect<T>`
- `constexpr` 연산과 유클리드 거리(`distance()`, `distance_to()`), 영역 넓이(`area()`), 점 포함 여부(`contains()`)를 지원합니다.

### `mat_2d<T>` & `mat_3d<T>`
- 단일 연속 힙 메모리(`std::unique_ptr<T[]>`)로 구현되어 기존 `T**`/`T***` 대비 할당 오버헤드가 최소화되고 CPU 캐시 적중률이 대폭 향상되었습니다(`mat_2d<bool>` 완벽 지원).
- 이동 생성자/대입(`noexcept`), 경계 검사 `at()`, 전치(`transpose()`), 회전(`rotate(CW90/CCW90/HALF/FLIPHORIZONTAL/FLIPVERTICAL)`), 캐시 친화적 `i-k-j` 행렬 곱셈(`operator*`)을 제공합니다.

```cpp
coral::mat_2d<double> mat_a(2.0, 64, 128);
coral::mat_2d<double> mat_b(0.5, 128, 32);

auto mat_c  = mat_a * mat_b;         // 64 x 32 행렬 곱셈
auto mat_ct = mat_c.transpose();     // 32 x 64 전치 행렬
mat_ct.rotate(coral::rotate_angle::cw_90);
```

---

## 5. 바이너리 직렬화 버퍼 및 네트워크 메시지 (`byte_buffer.h`, `types.h`)

### `coral::byte_buffer`
엔디안(`big_endian` 기본값 / `little_endian`)을 자동 처리하는 바이너리 패킷 빌더·리더입니다.

```cpp
coral::byte_buffer buf;
buf.write_u32(0x12345678);
buf.write_f64(3.1415926535);
buf.write_string("payload");

std::cout << buf.to_hex_dump(); // 16바이트 정렬 Hex + ASCII 덤프 출력

buf.rewind();
uint32_t magic = buf.read_u32();
double pi      = buf.read_f64();
std::string s  = buf.read_string();
```

### `coral::net_msg_t`
키-값(`std::string` -> `std::any`) 기반 TCP 통신 메시지 객체로, 내부적으로 `byte_buffer`를 통해 4바이트 프레임 길이 헤더와 함께 **단일 송수신 호출**로 직렬화됩니다.

```cpp
coral::net_msg_t msg;
msg.cmd = 200;
msg.set("symbol", std::string("CORAL"));
msg.set("price", 152.75f);
msg.set("volume", 10000LL);

float price = msg.get<float>("price");
int retry   = msg.get_or<int>("retry", 3); // 키가 없으면 기본값 3 반환
```
