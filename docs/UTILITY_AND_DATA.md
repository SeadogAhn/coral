# 유틸리티 및 구조화 데이터 매뉴얼 (`src/utility/`, `src/data/`)

본 문서는 문자열·인코딩·해시·시간·통계·난수/ID·CLI 파서(`src/utility/`)와 JSON·CSV·LRU 캐시(`src/data/`) 모듈의 상세 사용법을 안내합니다.

---

## 1. 문자열 및 포맷팅 유틸리티 (`utility.h`)

- **공백 제거**: `trim_string(s)`, `trim_string_left(s)`, `trim_string_right(s)` 및 무할당 뷰 반환 `trim_view(sv)`.
- **검색 및 치환**: `starts_with`, `ends_with`, `contains`, `equals_ignore_case`, `wildcard_match("*.csv", name)`, `replace_all(s, from, to)`, `pad_left`, `pad_right`, `repeat_string`.
- **분할 및 결합**: `split_string(s, ',')`, 무할당 `split_views(sv, ',')`, `join_strings(vec, "|")`.
- **동적 포맷팅**: 길이 제한이나 정적 버퍼 락 경합 없이 임의 길이 문자열을 생성하는 `format_string(fmt, ...)`.
- **고속 숫자 파싱**: `std::from_chars` 기반 무할당 정수 파싱 `try_parse_number<int64_t>("12345")` 및 레거시 호환 `string_to_number(s, out)`.

```cpp
#include <coral/utility/utility.h>

std::string clean = coral::trim_string("  hello coral  "); // "hello coral"
std::string msg   = coral::format_string("User %s logged in (%d ms)", "admin", 12);

if (auto port = coral::try_parse_number<uint16_t>("8080")) {
    // *port == 8080
}
```

---

## 2. 인코딩 및 체크섬 / 암호 해시 (`encoding.h`)

외부 암호화 라이브러리 의존성 없이 표준 인코딩과 무결성 해시를 자체 제공합니다.

| 분류 | 제공 함수 |
| --- | --- |
| **URL (RFC 3986)** | `url_encode(sv)`, `url_decode(sv)` |
| **Hexadecimal** | `hex_encode(data, len, uppercase)`, `hex_decode(sv)` |
| **Base64 (RFC 4648)** | `base64_encode(sv, url_safe)`, `base64_decode(sv)`, `base64_decode_string(sv)` |
| **고속 체크섬/해시** | `crc32(sv)` (IEEE 802.3), `fnv1a_64(sv)`, 스트리밍 `crc32_hasher` |
| **암호학적 해시** | `sha256_bytes(sv)`, `sha256_hex(sv)` (FIPS 180-4), 스트리밍 `sha256_hasher` |
| **대용량 파일 스트리밍 해시** | `compute_file_hashes(path, out_size, out_sha256, out_crc32)` (256 KiB 단일 패스, `O(1)` 메모리) |

```cpp
#include <coral/utility/encoding.h>

std::string token = coral::base64_encode("id:secret", /*url_safe=*/true);
std::string hash  = coral::sha256_hex("password_or_payload");
uint32_t    sum   = coral::crc32("packet_bytes");

// 수십 GiB 스트림 또는 대용량 파일 증분 해시 계산
coral::sha256_hasher stream_hasher;
stream_hasher.update(chunk_1_ptr, chunk_1_len);
stream_hasher.update(chunk_2_ptr, chunk_2_len);
std::string final_sha256 = stream_hasher.finalize_hex();
```

---

## 3. 날짜·시간·스톱워치·속도제한기 (`datetime.h`)

- **타임스탬프**: `datetime_now()`, `datetime_now_ms()`(`"YYYY-MM-DD HH:MM:SS.mmm"`), `datetime_iso8601_utc()`(`"YYYY-MM-DDTHH:MM:SS.mmmZ"`), `epoch_ms()`, `epoch_us()`, `epoch_ns()`.
- **스톱워치 (`elapsed_time` & `scoped_timer`)**: 단조 시계(`steady_clock`) 기반으로 시스템 시간 변경의 영향을 받지 않습니다.
- **토큰 버킷 속도 제한기 (`rate_limiter`)**: 초당 허용 호출량과 버스트 용량을 스레드 안전하게 제어합니다.

```cpp
#include <coral/utility/datetime.h>

{
    coral::scoped_timer timer([](double ms) {
        std::cout << "Query took " << ms << " ms\n";
    });
    // 측정 대상 작업 수행
}

coral::rate_limiter limiter(/*tokens_per_sec=*/100.0, /*burst=*/20.0);
if (limiter.try_acquire()) {
    // API 호출 허용
}
```

---

## 4. 난수, UUID v4, Snowflake ID, 통계 (`id_generator.h`, `utility.h`)

- **ID 생성**:
  - `coral::uuid_v4()`: RFC 4122 표준 36자 UUID 문자열.
  - `coral::snowflake_generator`: 노드 ID(0~1023)를 포함한 시간순 정렬 64비트 고유 정수 ID 생성기.
- **수치 안정 통계**:
  - 단일 패스 **Welford 알고리즘** 기반 `mean_var(c, sum, mean, var)` 및 `stddev(c)`.
  - `std::nth_element` 기반 `O(N)` `median(c)`, `percentile(c, 95.0)`, `min_max(c)`.

---

## 5. 커맨드라인 파서 (`cli_parser.h`)

```cpp
#include <coral/utility/cli_parser.h>

int main(int argc, char* argv[]) {
    coral::cli_parser cli("my_daemon", "High-performance data worker");
    cli.add_flag("d", "daemon", "Run in background mode")
       .add_option("c", "config", "Config file path", "config/app.ini", /*required=*/false)
       .add_option("p", "port", "Listen port", "9000");

    cli.parse(argc, argv);
    if (cli.help_requested()) {
        std::cout << cli.help_text();
        return 0;
    }
    int port = cli.get_int("port");
}
```

---

## 6. 구조화 데이터 및 캐시 (`json.h`, `xml.h`, `csv.h`, `lru_cache.h`)

### `coral::json`
유니코드 서러게이트 페어(`\uXXXX`)까지 완벽히 처리하는 RFC 8259 표준 JSON DOM 파서/빌더입니다.

```cpp
#include <coral/data/json.h>

coral::json cfg = coral::json::parse(R"({"host":"127.0.0.1","ports":[80,443]})");
std::string host = cfg["host"].as_string("0.0.0.0");
int tls_port     = static_cast<int>(cfg["ports"][1].as_int());

cfg["updated"] = true;
std::string pretty = cfg.dump(2);
```

### `coral::xml_document` & `coral::xml_node`
외부 의존성 없이 XML 1.0 표준(선언문, 네임스페이스, CDATA, 주석, 표준·수치 유니코드 엔티티, XXE/최대 깊이 방어)을 지원하며, XPath-lite 경로 질의(`find_first`, `find_all`, `path_text`)와 `coral::json` 직접 변환(`to_json()`)을 제공합니다.

```cpp
#include <coral/data/xml.h>

// 1) XML 파싱 및 XPath-lite 경로·속성 필터 질의
auto doc = coral::xml_document::parse(R"(
    <?xml version="1.0" encoding="UTF-8"?>
    <services>
        <service id="auth" enabled="true"><port>8443</port></service>
        <service id="api"  enabled="true"><port>9443</port></service>
    </services>
)");

std::string api_port = doc.path_text("service[@id='api']/port", "8080"); // "9443"
for (const coral::xml_node* svc : doc.find_all("//service[@enabled='true']")) {
    std::string id = svc->attr("id");
}

// 2) DOM 빌더, 원자적 파일 저장 및 JSON 변환
coral::xml_node root("report");
root.set_attr("version", 1).add_element("summary", "정상 동작");
coral::xml_document out_doc(std::move(root));
out_doc.save_file("report.xml");
coral::json as_json = out_doc.to_json();
```

### `coral::csv_document`
따옴표로 감싸진 개행·쉼표 필드(RFC 4180)를 정확히 파싱하며 `coral::db_data_set_t`와 직접 상호 변환됩니다.

```cpp
#include <coral/data/csv.h>

auto doc = coral::csv_document::load_file("report.csv");
std::string val = doc.cell(0, "column_name");
coral::db_data_set_t dataset = doc.to_dataset();
```

### `coral::lru_cache<key_t, value_t>`
스레드 안전한 `O(1)` LRU 캐시로 선택적 TTL(만료 시간)을 지원합니다.

```cpp
#include <coral/data/lru_cache.h>

coral::lru_cache<std::string, std::string> session_cache(
    /*capacity=*/10000, std::chrono::milliseconds(60000));

session_cache.put("token_123", "user_42");
if (auto user = session_cache.get("token_123")) {
    // 캐시 히트 (*user == "user_42")
}
```
