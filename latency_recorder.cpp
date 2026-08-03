#include "latency_recorder.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>

LatencyRecorder::LatencyRecorder(size_t expected_samples) {
	this->samples_.reserve(expected_samples);
}

// Call immediately before engine_.process().
void LatencyRecorder::start() {
	this->start_ns_ = now_ns();
}

// Call immediately after engine_.process().
void LatencyRecorder::stop() {
	this->samples_.push_back(now_ns() - this->start_ns_);
}

// Number of samples recorded.
size_t LatencyRecorder::count() const {
	return samples_.size();
}

// Summary statistics (all in nanoseconds).
double LatencyRecorder::min() const {
	return static_cast<double>(*std::min_element(samples_.begin(), samples_.end()));
}

double LatencyRecorder::max()  const {
	return static_cast<double>(*std::max_element(samples_.begin(), samples_.end()));
}

double LatencyRecorder::mean() const {
	return (static_cast<double>(std::accumulate(samples_.begin(), samples_.end(), 0ULL))) / samples_.size();
}

// Percentiles — sorts a copy of samples, O(n log n).
// p in [0.0, 1.0]. e.g. percentile(0.99) = p99.
double LatencyRecorder::percentile(double p) const {
	std::vector<uint64_t> tmp(samples_);
	sort(tmp.begin(), tmp.end());
	return tmp[static_cast<size_t>(p * (samples_.size() - 1))];
}

// Print a formatted report to stdout.
void LatencyRecorder::report() const {
	std::cout << "---report---" << "\n"
		<< "min=" << this->min() << "; "
		<< "max=" << this->max() << "; "
		<< "mean=" << this->mean() << ";\n"
		<< "p50=" << this->percentile(0.5) << "; "
		<< "p90=" << this->percentile(0.9) << "; "
		<< "p99=" << this->percentile(0.99) << std::endl;
}

// Clear all samples.
void LatencyRecorder::reset() {
	this->samples_.clear();
}

uint64_t LatencyRecorder::now_ns() {
	return static_cast<uint64_t>(
		std::chrono::steady_clock::now().time_since_epoch().count()
	);
}
