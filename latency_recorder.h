#pragma once

#include <cstdint>
#include <vector>
#include <string>

// ─── LatencyRecorder ──────────────────────────────────────────────────────────
// Records per-event processing latency and computes summary statistics.
//
// Usage:
//   recorder.start();
//   engine_.process(event);
//   recorder.stop();
//   recorder.report();
//
// Internally stores raw nanosecond samples. Percentile computation sorts
// a copy — does not mutate the sample buffer.
//
// Production note: in a real system you'd use a pre-allocated fixed-size
// ring buffer (no heap growth in the hot path) and off-thread reporting.
// std::vector here is fine for simulation.

class LatencyRecorder {
public:
    // Reserve capacity upfront to avoid reallocation during the hot loop.
    explicit LatencyRecorder(size_t expected_samples = 1'000'000);

    // Call immediately before engine_.process().
    void start();

    // Call immediately after engine_.process().
    void stop();

    // Number of samples recorded.
    size_t count() const;

    // Summary statistics (all in nanoseconds).
    double min()  const;
    double max()  const;
    double mean() const;

    // Percentiles — sorts a copy of samples, O(n log n).
    // p in [0.0, 1.0]. e.g. percentile(0.99) = p99.
    double percentile(double p) const;

    // Print a formatted report to stdout.
    void report() const;

    // Clear all samples.
    void reset();

private:
    std::vector<uint64_t> samples_; // nanoseconds per event
    uint64_t              start_ns_ = 0;

    static uint64_t now_ns(); // wall-clock nanoseconds
};
