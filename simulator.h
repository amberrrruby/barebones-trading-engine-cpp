#pragma once

#include "engine.h"
#include "latency_recorder.h"
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <optional>
#include <vector>

// ─── EventReader ──────────────────────────────────────────────────────────────
// Deserializes input events from a CSV file, one per line.
// Skips blank lines and comment lines (starting with '#').
// Returns std::nullopt on EOF or unrecoverable parse error.
//
// Production note: in a real feed handler this would be a zero-copy parser
// reading directly from a ring buffer off the network. The interface is
// identical — next() returning one event at a time — so swapping is mechanical.

class EventReader {
public:
    explicit EventReader(const std::string& path);

    // Returns the next parsed event, or std::nullopt on EOF/error.
    std::optional<InputEvent> next();

    bool is_open() const;

private:
    std::ifstream file_;

    std::optional<InputEvent> parse_line(const std::string& line);
};

// ─── EventLogger ──────────────────────────────────────────────────────────────
// OutputHandler implementation that writes output events to a CSV log file.
// Also accumulates events in memory for post-run assertions in tests.
//
// Log format (one line per output event):
//   ACK,<order_id>,<ingress_ts>
//   RESTED,<order_id>,<price>,<quantity>
//   CANCELLED,<order_id>
//   REJECTED,<order_id>,<reason>
//   TRADE,<buy_id>,<sell_id>,<price>,<quantity>,<ingress_ts>

class EventLogger {
public:
    explicit EventLogger(const std::string& path);

    // Returns an OutputHandler bound to this logger.
    // Pass this to Engine's constructor.
    Engine::OutputHandler handler();

    // In-memory log for test assertions.
    const std::vector<OutputEvent>& events() const;

    void clear();

private:
    std::ofstream             file_;
    std::vector<OutputEvent>  events_;

    void log(const OutputEvent& event);
};

// ─── Simulator ────────────────────────────────────────────────────────────────
// Wires EventReader → Engine → EventLogger.
// Drives the event loop until EOF or error.
//
// Usage:
//   Simulator sim("orders.csv", "log.csv");
//   sim.run();
//   // inspect sim.logger().events() for assertions

class Simulator {
public:
    Simulator(const std::string& input_path, const std::string& log_path, LatencyRecorder& rec);

    // Run until EOF. Returns number of events processed.
    uint64_t run();

    const EventLogger& logger() const;

private:
    EventLogger      logger_;
    Engine           engine_;
    EventReader      reader_;
	LatencyRecorder& rec_;
};
