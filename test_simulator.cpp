#include "simulator.h"
#include <cassert>
#include <cstdio>
#include <fstream>

// ─── Helpers ──────────────────────────────────────────────────────────────────

// Write a temporary CSV file and return its path.
static void write_csv(const std::string& path, const std::string& content) {
    std::ofstream f(path);
    assert(f.is_open());
    f << content;
}

// ─── EventReader tests ────────────────────────────────────────────────────────

void test_reader_parses_new_limit_order() {
    write_csv("test_input.csv",
        "# comment\n"
        "NEW,1,BID,LIMIT,99.50,100\n"
    );

    EventReader reader("test_input.csv");
    assert(reader.is_open());

    auto ev = reader.next();
    assert(ev.has_value());
    assert(std::holds_alternative<NewOrderEvent>(*ev));

    const auto& o = std::get<NewOrderEvent>(*ev).order;
    assert(o.order_id == 1);
    assert(o.side     == Side::BID);
    assert(o.type     == OrderType::LIMIT);
    assert(o.price    == 99.50);
    assert(o.quantity == 100);

    assert(!reader.next().has_value()); // EOF

    printf("PASS test_reader_parses_new_limit_order\n");
}

void test_reader_parses_market_order() {
    write_csv("test_input.csv", "NEW,2,ASK,MARKET,,200\n");

    EventReader reader("test_input.csv");
    auto ev = reader.next();
    assert(ev.has_value());

    const auto& o = std::get<NewOrderEvent>(*ev).order;
    assert(o.type     == OrderType::MARKET);
    assert(o.quantity == 200);

    printf("PASS test_reader_parses_market_order\n");
}

void test_reader_parses_cancel() {
    write_csv("test_input.csv", "CANCEL,42,,,,\n");

    EventReader reader("test_input.csv");
    auto ev = reader.next();
    assert(ev.has_value());
    assert(std::holds_alternative<CancelOrderEvent>(*ev));
    assert(std::get<CancelOrderEvent>(*ev).order_id == 42);

    printf("PASS test_reader_parses_cancel\n");
}

void test_reader_parses_modify() {
    write_csv("test_input.csv", "MODIFY,7,,,,40\n");

    EventReader reader("test_input.csv");
    auto ev = reader.next();
    assert(ev.has_value());
    assert(std::holds_alternative<ModifyOrderEvent>(*ev));

    const auto& m = std::get<ModifyOrderEvent>(*ev);
    assert(m.order_id     == 7);
    assert(m.new_quantity == 40);

    printf("PASS test_reader_parses_modify\n");
}

void test_reader_skips_comments_and_blank_lines() {
    write_csv("test_input.csv",
        "# this is a comment\n"
        "\n"
        "# another comment\n"
        "CANCEL,1,,,,\n"
    );

    EventReader reader("test_input.csv");
    auto ev = reader.next();
    assert(ev.has_value());
    assert(std::holds_alternative<CancelOrderEvent>(*ev));
    assert(!reader.next().has_value());

    printf("PASS test_reader_skips_comments_and_blank_lines\n");
}

// ─── Simulator integration tests ──────────────────────────────────────────────

void test_simulator_full_match() {
    write_csv("test_input.csv",
        "NEW,1,ASK,LIMIT,100.00,50\n"
        "NEW,2,BID,LIMIT,100.00,50\n"
    );

    Simulator sim("test_input.csv", "test_log.csv");
    uint64_t count = sim.run();
    assert(count == 2);

    const auto& events = sim.logger().events();

    // ASK rests: Ack + OrderRested
    assert(std::holds_alternative<OrderAck>(events[0]));
    assert(std::holds_alternative<OrderRested>(events[1]));

    // BID matches: Ack + TradeExecuted, no OrderRested
    assert(std::holds_alternative<OrderAck>(events[2]));
    assert(std::holds_alternative<TradeExecuted>(events[3]));
    assert(events.size() == 4);

    printf("PASS test_simulator_full_match\n");
}

void test_simulator_cancel_then_reject() {
    write_csv("test_input.csv",
        "NEW,1,BID,LIMIT,99.00,100\n"
        "CANCEL,1,,,,\n"
        "CANCEL,1,,,,\n"  // second cancel should reject
    );

    Simulator sim("test_input.csv", "test_log.csv");
    sim.run();

    const auto& events = sim.logger().events();
    assert(std::holds_alternative<OrderCancelled>(events[2]));
    assert(std::holds_alternative<ActionRejected>(events[3]));
    assert(std::get<ActionRejected>(events[3]).reason == RejectReason::ORDER_NOT_FOUND);

    printf("PASS test_simulator_cancel_then_reject\n");
}

void test_log_file_written() {
    write_csv("test_input.csv", "NEW,1,ASK,LIMIT,101.00,10\n");

    Simulator sim("test_input.csv", "test_log.csv");
    sim.run();

    // Log file should exist and be non-empty.
    std::ifstream log("test_log.csv");
    assert(log.is_open());
    std::string line;
    assert(std::getline(log, line));
    assert(!line.empty());

    printf("PASS test_log_file_written\n");
}

// ─── Main ─────────────────────────────────────────────────────────────────────
// g++ -std=c++20 -o test_simulator test_simulator.cpp simulator.cpp engine.cpp order_book.cpp

int main() {
    test_reader_parses_new_limit_order();
    test_reader_parses_market_order();
    test_reader_parses_cancel();
    test_reader_parses_modify();
    test_reader_skips_comments_and_blank_lines();
    test_simulator_full_match();
    test_simulator_cancel_then_reject();
    test_log_file_written();

    printf("\nAll tests passed.\n");
    return 0;
}
