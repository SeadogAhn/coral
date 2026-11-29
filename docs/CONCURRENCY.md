# 동시성 및 병렬 처리 매뉴얼 (`src/concurrency/`)

Coral의 동시성 계층은 저수준 락부터 고수준 데이터 병렬화, 메시지 큐, 타이머 스케줄러, 이벤트 버스, 객체 풀까지 실무 서버 개발에 필요한 모든 동시성 패턴을 포괄합니다.

---

## 1. 상황에 맞는 락(Lock) 선택 가이드 (`thread_lock.h`)

| 타입 | 기반 메커니즘 | 권장 사용 시나리오 |
| --- | --- | --- |
| `fast_lock` / `fast_locker` | `std::mutex` | 일반적인 상호 배제 임계 구역 (비재귀, 가장 표준적) |
| `thread_lock` / `thread_locker` | `std::recursive_mutex` | 동일 스레드가 중첩 호출로 같은 락을 재획득해야 하는 레거시/재귀 구조 |
| `rw_lock` / `read_locker` / `write_locker` | `std::shared_mutex` | 읽기 빈도가 높고 쓰기 빈도가 낮은 설정·라우팅 테이블 등 |
| `spin_lock` / `spin_locker` | `std::atomic` + CPU Pause | 수십 나노초 이내에 끝나는 극단적으로 짧은 메모리 연산 |
| `synchronized<elem_t>` | 데이터 + `std::shared_mutex` | **가장 안전함**: 락 획득 없이 데이터에 실수로 접근하는 버그를 컴파일 타임에 원천 차단 |

```cpp
#include <coral/concurrency/thread_lock.h>
#include <unordered_map>

coral::synchronized<std::unordered_map<int, std::string>> user_table;

// 쓰기 락 자동 적용
user_table.with_write_lock([](auto& map) {
    map[1] = "alice";
});

// 다중 스레드 동시 읽기 락 자동 적용
std::string name = user_table.with_read_lock([](const auto& map) {
    auto it = map.find(1);
    return it != map.end() ? it->second : "";
});
```

---

## 2. 협력적 중지 스레드 (`thread.h`)

위험한 강제 스레드 종료(`pthread_cancel`) 대신 `stop_requested()` 플래그와 즉시 깨어나는 인터럽트형 `sleep(ms)`을 사용합니다.

```cpp
class heartbeat_worker : public coral::thread {
protected:
    void run() override {
        while (!stop_requested()) {
            // 주기적 상태 점검 수행
            sleep(5000); // 외부에서 stop() 호출 시 5초를 기다리지 않고 즉시 깨어나 종료됨!
        }
    }
};
```

---

## 3. 우선순위 스레드풀 및 데이터 병렬화 (`thread_pool.h`)

- `enqueue_job(fn, args...)`: 일반 우선순위(0) 작업 제출 (`std::future<R>` 반환).
- `enqueue_priority(priority, fn, args...)`: 숫자가 클수록 먼저 실행되며, 동일 우선순위는 제출 순서(FIFO) 보장.
- `wait_idle()`: 스레드풀을 종료하지 않고 현재 큐와 실행 중인 모든 작업이 끝날 때까지 대기.
- `parallel_for(begin, end, fn, chunk_size)` / `parallel_map(container, fn)`: 루프 구간을 청크로 나누어 병렬 실행하며 워커 내부 예외를 호출 스레드로 안전하게 재전파합니다.

```cpp
#include <coral/concurrency/thread_pool.h>

coral::thread_pool pool; // 기본값: 호스트 CPU 코어 수

// 1) 우선순위 작업 스케줄링
auto urgent = pool.enqueue_priority(100, []() { return "high-priority"; });

// 2) 대용량 배열 병렬 처리
std::vector<double> buffer(1000000);
pool.parallel_for(size_t{0}, buffer.size(), [&](size_t i) {
    buffer[i] = std::sin(static_cast<double>(i));
});
```

---

## 4. 블로킹 큐 및 동기화 프리미티브 (`blocking_queue.h`, `sync_primitives.h`)

### `coral::blocking_queue<T>`
최대 용량(`max_capacity`) 지정 시 생산자 배압(Backpressure) 제어가 자동으로 작동하는 MPMC 큐입니다.
- `push`, `try_push`, `push_for`, `pop`, `try_pop`, `pop_for`, `drain()`, `close()`.

### `counting_semaphore`, `binary_semaphore`, `latch`, `barrier`, `manual_reset_event`
C++17 환경에서도 C++20 표준 동기화 프리미티브와 동일한 패턴을 사용할 수 있습니다.

---

## 5. 타이머 스케줄러, 이벤트 버스, 객체 풀

### `coral::timer_scheduler` (`timer_scheduler.h`)
단 1개의 백그라운드 스레드와 최소 힙(Min-Heap)으로 수천 개의 단발·주기 타이머를 경량 관리합니다.

```cpp
coral::timer_scheduler timers;
auto id = timers.schedule_periodic(std::chrono::seconds(1), []() {
    // 매 1초마다 실행
});
timers.cancel(id);
```

### `coral::event_bus` (`event_bus.h`)
모듈 간 직접 참조 없이 이벤트 구조체 타입으로 통신하는 스레드 안전 Pub/Sub 버스입니다.

```cpp
struct order_filled_event { int order_id; double price; };

coral::event_bus bus;
auto sub = bus.subscribe_scoped<order_filled_event>([](const order_filled_event& ev) {
    // sub 객체가 소멸되면 자동으로 구독 해제됨 (댕글링 콜백 방지)
});

bus.publish(order_filled_event{1001, 74500.0});
```

### `coral::object_pool<elem_t>` (`object_pool.h`)
대여된 `std::shared_ptr<T>`의 참조 카운트가 0이 되면 초기화 훅(`reset_fn`) 실행 후 자동으로 유휴 풀에 반납됩니다(대여 객체가 풀보다 늦게 소멸되더라도 안전하게 해제됨).
