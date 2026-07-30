#include "order_book.h"
#include <cassert>
#include <cstdio>

// ─── Helpers ──────────────────────────────────────────────────────────────────

static uint64_t next_id = 1;
static uint64_t next_ts = 1;

Order make_limit(Side side, double price, uint64_t qty) {
    return { next_id++, side, OrderType::LIMIT, price, qty, next_ts++ };
}

Order make_market(Side side, uint64_t qty) {
    return { next_id++, side, OrderType::MARKET, 0.0, qty, next_ts++ };
}

// ─── Test cases ───────────────────────────────────────────────────────────────

// Resting limit orders with no overlap — nothing should match.
void test_no_match_rests_on_book() {
    OrderBook book;

    auto trades = book.add_order(make_limit(Side::BID, 99.0, 100));
    assert(trades.empty());
    assert(book.best_bid() == 99.0);

    trades = book.add_order(make_limit(Side::ASK, 101.0, 100));
    assert(trades.empty());
    assert(book.best_ask() == 101.0);

    printf("PASS test_no_match_rests_on_book\n");
}

// Two limit orders at the same price — should match exactly.
void test_limit_exact_match() {
    OrderBook book;
    book.add_order(make_limit(Side::ASK, 100.0, 50));

    auto trades = book.add_order(make_limit(Side::BID, 100.0, 50));
    assert(trades.size() == 1);
    assert(trades[0].quantity == 50);
    assert(trades[0].price    == 100.0);
    assert(book.empty());

    printf("PASS test_limit_exact_match\n");
}

// Incoming bid crosses ask — should match at the resting ask's price.
void test_limit_bid_crosses_ask() {
    OrderBook book;
    book.add_order(make_limit(Side::ASK, 100.0, 50));

    // Bid at 102 crosses the 100 ask — match should occur at 100 (resting price).
    auto trades = book.add_order(make_limit(Side::BID, 102.0, 50));
    assert(trades.size() == 1);
    assert(trades[0].price == 100.0);
    assert(book.empty());

    printf("PASS test_limit_bid_crosses_ask\n");
}

// Incoming order larger than opposing side — partial fill, remainder rests.
void test_limit_partial_fill_rests() {
    OrderBook book;
    uint64_t ask_id = next_id;
    book.add_order(make_limit(Side::ASK, 100.0, 50));

    uint64_t bid_id = next_id;
    auto trades = book.add_order(make_limit(Side::BID, 100.0, 200));

    assert(trades.size() == 1);
    assert(trades[0].quantity == 50);

    // Ask fully consumed, bid has 150 remaining resting on book.
    assert(book.order_quantity(ask_id) == 0);
    assert(book.order_quantity(bid_id) == 150);
    assert(book.best_bid() == 100.0);

    printf("PASS test_limit_partial_fill_rests\n");
}

// Market buy consumes asks greedily across price levels.
void test_market_order_sweeps_levels() {
    OrderBook book;
    book.add_order(make_limit(Side::ASK, 100.0, 50));
    book.add_order(make_limit(Side::ASK, 101.0, 50));
    book.add_order(make_limit(Side::ASK, 102.0, 50));

    auto trades = book.add_order(make_market(Side::BID, 120));

    // Should consume 50@100, 50@101, 20@102 → three trades.
    assert(trades.size() == 3);
    assert(trades[0].price == 100.0 && trades[0].quantity == 50);
    assert(trades[1].price == 101.0 && trades[1].quantity == 50);
    assert(trades[2].price == 102.0 && trades[2].quantity == 20);

    // 30 shares remain at 102.
    assert(book.best_ask() == 102.0);

    printf("PASS test_market_order_sweeps_levels\n");
}

// Market order that exceeds available liquidity is killed (not rested).
void test_market_order_killed_on_depletion() {
    OrderBook book;
    book.add_order(make_limit(Side::ASK, 100.0, 50));

    uint64_t mkt_id = next_id;
    auto trades = book.add_order(make_market(Side::BID, 200));

    // Only 50 filled — remaining 150 killed, not resting.
    assert(trades.size() == 1);
    assert(trades[0].quantity == 50);
    assert(book.order_quantity(mkt_id) == 0);  // not on book
    assert(book.empty());                       // ask side also consumed

    printf("PASS test_market_order_killed_on_depletion\n");
}

// Price-time priority: two resting asks at same price, earlier one fills first.
void test_time_priority_same_price() {
    OrderBook book;

    uint64_t first_id  = next_id;
    book.add_order(make_limit(Side::ASK, 100.0, 30));  // arrives first
    uint64_t second_id = next_id;
    book.add_order(make_limit(Side::ASK, 100.0, 30));  // arrives second

    // Buy 30 — should fill against the first (earlier) ask only.
    auto trades = book.add_order(make_limit(Side::BID, 100.0, 30));
    assert(trades.size() == 1);
    assert(trades[0].sell_order_id == first_id);
    assert(book.order_quantity(first_id)  == 0);
    assert(book.order_quantity(second_id) == 30);

    printf("PASS test_time_priority_same_price\n");
}

// Cancel removes a resting order from the book.
void test_cancel_order() {
    OrderBook book;
    uint64_t id = next_id;
    book.add_order(make_limit(Side::BID, 99.0, 100));

    assert(book.best_bid() == 99.0);
    bool ok = book.cancel_order(id);
    assert(ok);
    assert(book.empty());

    // Cancelling again should return false.
    assert(!book.cancel_order(id));

    printf("PASS test_cancel_order\n");
}

// Cancel non-existent ID returns false.
void test_cancel_nonexistent() {
    OrderBook book;
    assert(!book.cancel_order(999999));
    printf("PASS test_cancel_nonexistent\n");
}

// Modify reduces quantity of a resting order.
void test_modify_reduce_quantity() {
    OrderBook book;
    uint64_t id = next_id;
    book.add_order(make_limit(Side::ASK, 101.0, 100));

    bool ok = book.modify_order(id, 40);
    assert(ok);
    assert(book.order_quantity(id) == 40);

    printf("PASS test_modify_reduce_quantity\n");
}

// Best bid/ask returns highest bid and lowest ask across multiple resting orders.
void test_best_bid_ask_multiple_levels() {
    OrderBook book;
    book.add_order(make_limit(Side::BID, 98.0, 10));
    book.add_order(make_limit(Side::BID, 99.0, 10));
    book.add_order(make_limit(Side::ASK, 101.0, 10));
    book.add_order(make_limit(Side::ASK, 102.0, 10));

    assert(book.best_bid() == 99.0);
    assert(book.best_ask() == 101.0);

    printf("PASS test_best_bid_ask_multiple_levels\n");
}

// ─── Main ─────────────────────────────────────────────────────────────────────
// g++ -std=c++17 -o test_ob test_order_book.cpp order_book.cpp && ./test_ob

int main() {
    test_no_match_rests_on_book();
    test_limit_exact_match();
    test_limit_bid_crosses_ask();
    test_limit_partial_fill_rests();
    test_market_order_sweeps_levels();
    test_market_order_killed_on_depletion();
    test_time_priority_same_price();
    test_cancel_order();
    test_cancel_nonexistent();
    test_modify_reduce_quantity();
    test_best_bid_ask_multiple_levels();

    printf("\nAll tests passed.\n");
    return 0;
}

