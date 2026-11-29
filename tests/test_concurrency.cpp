#include "test_framework.h"
#include <coral/coral.h>

namespace {
class counter_worker : public coral::thread {
public:
    std::atomic<int> ticks{0};
protected:
    void run() override {
        while (!stop_requested()) {
            ++ticks;
            sleep(5);
        }
    }
};
} // namespace

CORAL_TEST(concurrency, cooperative_thread_and_locks) {
    counter_worker w;
    CORAL_EXPECT_TRUE(w.start());
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    CORAL_EXPECT_TRUE(w.stop());
    CORAL_EXPECT_FALSE(w.is_running());
    CORAL_EXPECT_TRUE(w.ticks.load() >= 1);

    coral::synchronized<std::vector<int>> sync_vec;
    coral::spin_lock slock;
    int spin_sum = 0;

    coral::thread_pool pool(4);
    pool.parallel_for(0, 200, [&](int i) {
        sync_vec.with_write_lock([&](auto& v) { v.push_back(i); });
        coral::spin_locker g(slock);
        spin_sum += i;
    });

    CORAL_EXPECT_EQ(sync_vec.with_read_lock([](const auto& v) { return v.size(); }), 200u);
    CORAL_EXPECT_EQ(spin_sum, 199 * 200 / 2);
}

CORAL_TEST(concurrency, blocking_queue_sync_primitives_and_priority_pool) {
    coral::blocking_queue<int> bq(8);
    std::atomic<int> consumed_sum{0};

    std::thread producer([&]() {
        for (int i = 1; i <= 100; ++i) {
            CORAL_EXPECT_TRUE(bq.push(i));
        }
        bq.close();
    });

    std::thread consumer1([&]() {
        int v = 0;
        while (bq.pop(v)) consumed_sum.fetch_add(v);
    });
    std::thread consumer2([&]() {
        int v = 0;
        while (bq.pop(v)) consumed_sum.fetch_add(v);
    });

    producer.join();
    consumer1.join();
    consumer2.join();
    CORAL_EXPECT_EQ(consumed_sum.load(), 5050);

    std::atomic<int> phases{0};
    coral::barrier bar(3, [&]() { ++phases; });
    coral::latch done_latch(3);
    for (int t = 0; t < 3; ++t) {
        std::thread([&]() {
            bar.arrive_and_wait();
            bar.arrive_and_wait();
            done_latch.count_down();
        }).detach();
    }
    done_latch.wait();
    CORAL_EXPECT_EQ(phases.load(), 2);

    coral::thread_pool single_pool(1);
    coral::manual_reset_event entered_gate;
    coral::manual_reset_event gate;
    single_pool.enqueue_job([&]() {
        entered_gate.set();
        gate.wait();
    });
    entered_gate.wait();

    std::vector<int> exec_order;
    single_pool.enqueue_priority(1,  [&]() { exec_order.push_back(1); });
    single_pool.enqueue_priority(10, [&]() { exec_order.push_back(10); });
    single_pool.enqueue_priority(5,  [&]() { exec_order.push_back(5); });
    gate.set();
    single_pool.wait_idle();

    CORAL_EXPECT_EQ(exec_order.size(), 3u);
    CORAL_EXPECT_EQ(exec_order[0], 10);
    CORAL_EXPECT_EQ(exec_order[1], 5);
    CORAL_EXPECT_EQ(exec_order[2], 1);
}

CORAL_TEST(concurrency, timer_scheduler_event_bus_and_object_pool) {
    coral::timer_scheduler sched;
    std::atomic<int> fire_count{0};
    const auto id = sched.schedule_periodic(std::chrono::milliseconds(10), [&]() {
        ++fire_count;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(45));
    sched.cancel(id);
    sched.stop();
    CORAL_EXPECT_TRUE(fire_count.load() >= 2);

    struct sample_event { int delta; };
    coral::event_bus bus;
    int total = 0;
    {
        auto sub = bus.subscribe_scoped<sample_event>([&](const sample_event& e) {
            total += e.delta;
        });
        bus.publish(sample_event{7});
        CORAL_EXPECT_EQ(total, 7);
    }
    bus.publish(sample_event{10});
    CORAL_EXPECT_EQ(total, 7);

    std::shared_ptr<std::string> outlived;
    {
        coral::object_pool<std::string> pool(
            1, 4,
            []() { return std::make_unique<std::string>("init"); },
            [](std::string& s) { s.clear(); });
        {
            auto s1 = pool.acquire();
            *s1 = "used";
        }
        CORAL_EXPECT_EQ(pool.idle_count(), 1u);
        auto s2 = pool.acquire();
        CORAL_EXPECT_TRUE(s2->empty());
        outlived = pool.acquire();
        *outlived = "survives pool";
    }
    CORAL_EXPECT_EQ(*outlived, "survives pool");
}
