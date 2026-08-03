#include "latency_recorder.h"
#include "simulator.h"
#include <cassert>
#include <cstdio>
#include <cmath>

// ─── Unit tests ───────────────────────────────────────────────────────────────

// Basic record + retrieve.
void test_single_sample() {
    LatencyRecorder rec(10);
    rec.start();
    rec.stop();

    assert(rec.count() == 1);
    assert(rec.min() >= 0.0);
    assert(rec.max() >= rec.min());

    printf("PASS test_single_sample\n");
}

// min/max/mean correct on known values.
// We can't inject exact nanosecond values directly, so we verify invariants
// rather than exact values — ordering and consistency.
void test_statistics_ordering() {
    LatencyRecorder rec(100);
    for (int i = 0; i < 100; ++i) {
        rec.start();
        rec.stop();
    }

    assert(rec.count()  == 100);
    assert(rec.min()    <= rec.mean());
    assert(rec.mean()   <= rec.max());
    assert(rec.percentile(0.0)  == rec.min());
    assert(rec.percentile(1.0)  == rec.max());
    assert(rec.percentile(0.50) <= rec.percentile(0.99));

    printf("PASS test_statistics_ordering\n");
}

// reset clears all samples.
void test_reset() {
    LatencyRecorder rec(10);
    rec.start(); rec.stop();
    rec.start(); rec.stop();
    assert(rec.count() == 2);

    rec.reset();
    assert(rec.count() == 0);

    printf("PASS test_reset\n");
}

// percentile(0.99) >= percentile(0.50) on a larger sample.
void test_p99_gte_p50() {
    LatencyRecorder rec(1000);
    for (int i = 0; i < 1000; ++i) {
        rec.start();
        rec.stop();
    }
    assert(rec.percentile(0.99) >= rec.percentile(0.50));

    printf("PASS test_p99_gte_p50\n");
}

// ─── Integration: wire into Simulator ────────────────────────────────────────
// Simulator::run() should populate the recorder.
// We verify sample count matches event count.

void test_simulator_latency_count() {
    // Write a small CSV
    {
        std::ofstream f("lat_test.csv");
        f << "NEW,1,ASK,LIMIT,100.00,50\n";
        f << "NEW,2,BID,LIMIT,100.00,50\n";
        f << "CANCEL,999,,,,\n"; // rejected — still an event
    }

    LatencyRecorder rec(10);
    Simulator sim("lat_test.csv", "lat_log.csv", rec);
    uint64_t count = sim.run();

    assert(count == 3);
    assert(rec.count() == 3);

    printf("PASS test_simulator_latency_count\n");
}

// ─── Main ─────────────────────────────────────────────────────────────────────
// g++ -std=c++20 -o test_latency_recorder test_latency_recorder.cpp latency_recorder.cpp simulator.cpp engine.cpp order_book.cpp

int main() {
    test_single_sample();
    test_statistics_ordering();
    test_reset();
    test_p99_gte_p50();
    test_simulator_latency_count();

    printf("\nAll tests passed.\n");
    return 0;
}
