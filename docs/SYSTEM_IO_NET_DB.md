# 시스템·파일 I/O·네트워크·DB 매뉴얼 (`src/system/`, `src/io/`, `src/net/`, `src/db/`)

---

## 1. 설정 관리자 (`config.h`)

기존 평면 `KEY=VALUE` 형식과 `[section]` INI 형식, `${ENV_VAR}` 환경변수 치환, 인라인 주석(`#`)을 모두 지원하며 `std::shared_mutex`로 동시 조회 성능을 보장합니다.

```ini
# app.ini
[database]
host = ${DB_HOST}
port = 1521
pool_enabled = TRUE
```

```cpp
#include <coral/system/config.h>

coral::config::instance()->init("app.ini");
std::string host = coral::config::instance()->get_value("database.host", "127.0.0.1");
int port         = coral::config::instance()->get_int("database.port", 1521);
bool enabled     = coral::config::instance()->get_bool("database.pool_enabled", false);
```

---

## 2. 로깅 매니저 (`log_manager.h`)

- **파일 스트림 캐싱 및 디렉토리 자동 생성**: 매 로그 호출마다 파일을 다시 열지 않으며 로그 폴더가 없으면 자동 생성합니다.
- **크기 기반 자동 로테이션**: `log_manager::set_max_file_size(bytes)` 초과 시 타임스탬프 백업 파일(`.bak`)로 전환합니다.
- **비동기 로깅 모드**: `log_manager::enable_async_logging(true)` 호출 시 백그라운드 전용 큐에서 디스크 쓰기를 처리하여 호출 스레드 지연을 최소화합니다.

```cpp
#include <coral/system/log_manager.h>

coral::log_manager::set_log_directory("./logs");
coral::log_manager::set_max_file_size(20 * 1024 * 1024); // 20 MiB 로테이션
coral::log_manager::enable_async_logging(true);

CORAL_LOG_INFO("Server started successfully");
CORAL_LOG_ERROR("Connection refused");

coral::log_manager::flush();
```

---

## 3. 프로세스 실행·시스템 진단·우아한 종료 (`process_runner.h`, `sys_info.h`, `signal_handler.h`)

```cpp
#include <coral/coral.h>

// 1) 호스트 및 프로세스 메모리 진단
auto mem = coral::query_memory_stats();
std::cout << "Process RSS: " << (mem.process_rss_bytes / 1024) << " KiB\n";

// 2) 안전한 외부 프로세스 실행 (타임아웃 5초, 셸 인젝션 방지)
auto res = coral::run_process("git", {"status", "--short"}, 5000);
if (res.succeeded()) {
    std::cout << res.stdout_text;
}

// 3) 데몬 시그널(SIGINT/SIGTERM) 그레이스풀 셧다운 대기
coral::signal_handler::install();
coral::signal_handler::on_shutdown([]() {
    CORAL_LOG_INFO("Shutting down gracefully...");
});
```

---

## 4. 원자적 파일 I/O, 디렉토리 감시 및 대용량 파일 전송 (`file_object.h`, `file_watcher.h`, `file_trans.h`)

- `coral::file_object::write_atomic(...)`: 동일 디렉토리에 임시 파일을 기록·플러시한 뒤 원자적 `rename`을 수행하여 전원 차단이나 프로세스 크래시 시에도 파일 깨짐(부분 기록)을 방지합니다. `sha256()` 및 `crc32()`는 256 KiB 스트리밍 방식으로 수십~수백 GiB 파일도 `O(1)` 상수 메모리로 계산합니다.
- `coral::file_watcher`: `start_async(callback)`로 백그라운드에서 파일 생성(`file_status::created`)·수정(`file_status::modified`)·삭제(`file_status::erased`)를 감시하고 `stop()`으로 안전하게 종료합니다.

### 대용량 파일 안전·무결 전송 (`coral::file_trans`)
`libcurl` 기반 FTP/FTPS/SFTP 및 HTTP(S) 전송 엔진으로, 수십~수백 GiB 대용량 파일 전송 시 발생할 수 있는 장애와 손상을 종단간 방어합니다.

1. **64비트 오프셋 처리 (`> 2 GiB` / `> 4 GiB`)**: Windows(`_fseeki64`/`_ftelli64`)와 POSIX(`_FILE_OFFSET_BITS=64` `fseeko`/`ftello`) 64비트 파일 시크와 `CURLOPT_INFILESIZE_LARGE` / `CURLOPT_RESUME_FROM_LARGE`를 사용하여 32비트 `long` 오버플로를 원천 차단합니다.
2. **자동 이어받기(Resume) 및 Range 미지원 서버 보호**: 네트워크 단절 시 지수 백오프(Exponential Backoff) 후 중단된 바이트 오프셋부터 이어받거나 이어올립니다(`CURLOPT_APPEND`). HTTP 서버가 `Range` 헤더를 무시하고 `200 OK`를 반환하면 `.part` 파일을 자동으로 오프셋 `0`부터 초기화하여 중복 병합 손상을 방지합니다.
3. **스톨(Stall) 감지 및 TCP Keep-Alive**: 고정 전체 시간 제한 대신 저속 정체 구간(`low_speed_limit_bps` / `low_speed_time_sec`)만 감지하여 수 시간 소요되는 정상 대용량 전송이 조기 종료되지 않습니다.
4. **원자적 `.part` 스테이징 + `fsync` + `SHA-256`/`CRC-32` 검증**: 다운로드 중에는 `<local_file>.part`에만 기록하며, 완료 후 OS 디스크 동기화(`fsync`/`_commit`), 64비트 크기 대조, 스트리밍 `SHA-256`/`CRC-32` 무결성 검증을 모두 통과한 경우에만 최종 파일명으로 원자적 교체합니다(불일치 시 `.part` 자동 폐기 및 기존 정상 파일 보존).

```cpp
#include <coral/io/file_trans.h>

coral::file_trans_options_t opts;
opts.max_retries          = 5;
opts.low_speed_time_sec   = 60;          // 60초 동안 1 KiB/s 미만일 때만 스톨로 판단하여 재시도
opts.buffer_size          = 256 * 1024;  // 256 KiB 소켓·디스크 버퍼
opts.atomic_download      = true;        // .part 기록 -> fsync -> 해시 검증 -> 원자적 rename
opts.atomic_remote_upload = true;        // FTP/SFTP 원격 .part 업로드 후 완료 시 rename
opts.expected_sha256      = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
opts.on_progress = [](int64_t done_bytes, int64_t total_bytes) -> bool {
    // false 반환 시 즉시 안전하게 전송 취소
    return true;
};

// 1) 대용량 다운로드 + 종단간 무결성 검증
auto dl = coral::file_trans::download_large(
    "https://mirror.example.com/datasets/archive_80gb.tar.zst",
    "/data/archive_80gb.tar.zst",
    opts);
if (dl) {
    // dl.bytes_transferred, dl.resumed_from_offset, dl.sha256, dl.crc32 확인 가능
}

// 2) 대용량 업로드 (사전 원본 해시 검증 + 64비트 이어올리기 + 원격 크기 대조)
auto ul = coral::file_trans::upload_large(
    "sftp://deploy:secret@storage.example.com/incoming/archive_80gb.tar.zst",
    "/data/archive_80gb.tar.zst",
    opts);
```

---

## 5. 크로스 플랫폼 TCP 네트워크 (`net_server.h`, `net_client.h`)

Windows(`WinSock2`)와 Linux/macOS(`POSIX Socket`)에서 동일한 API로 동작합니다.

```cpp
// 커스텀 서버 구현 예시
class api_server : public coral::net_server {
protected:
    void thread_method(const coral::client_info_t& client) override {
        CORAL_DEFER({
            coral::close_native_socket(client.socket);
            client_count_.fetch_sub(1);
        });
        coral::net_msg_t msg;
        while (msg.read_from_network(client.socket) > 0 && msg.cmd != -1) {
            msg.set("status", std::string("OK"));
            msg.write_to_network(client.socket);
        }
    }
};
```

---

## 6. 범용 커넥션 풀 및 외부 DBMS 어댑터 (`connection_pool.h`, `ora_dbm.h`, `vec_dbm.h`)

### `coral::connection_pool<conn_t>`
Oracle(`ora_dbm`), Actian Vector(`vec_dbm`), 또는 임의의 소켓/DB 클라이언트에 적용할 수 있는 스레드 안전 커넥션 풀입니다.

```cpp
#include <coral/db/connection_pool.h>

coral::connection_pool<my_db_client> db_pool(
    /*min_size=*/2,
    /*max_size=*/16,
    []() { return std::make_unique<my_db_client>("conn_str"); },
    [](my_db_client& conn) { return conn.ping(); } // 유효하지 않은 연결 자동 폐기 및 재생성
);

{
    auto conn = db_pool.acquire(std::chrono::milliseconds(3000));
    conn->execute("SELECT 1");
} // 스코프 종료 시 자동으로 풀에 반환됨
```

- **Oracle OCCI (`ora_dbm`)**: 시스템에 Oracle Instant Client가 감지되면(`CORAL_HAS_ORACLE == 1`) 자동 활성화됩니다.
- **Actian Vector (`vec_dbm`)**: 시스템에 Ingres/Vector IIAPI가 감지되면(`CORAL_HAS_VECTORDB == 1`) 자동 활성화됩니다.
- **libcurl 전송 (`file_trans`)**: `libcurl`이 감지되면(`CORAL_HAS_CURL == 1`) FTP/SFTP 업·다운로드와 `http_get`/`http_post`가 자동 활성화됩니다.
