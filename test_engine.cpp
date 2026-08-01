#include "engine.h"
#include <cassert>
#include <cstdio>
#include <vector>

// ─── Helpers ──────────────────────────────────────────────────────────────────

static uint64_t next_id = 1;

Order make_limit(Side side, double price, uint64_t qty) {
    return { next_id++, side, OrderType::LIMIT, price, qty, 0 };
}

Order make_market(Side side, uint64_t qty) {
    return { next_id++, side, OrderType::MARKET, 0.0, qty, 0 };
}

// Captures all output events emitted during a process() call.
struct Capture {
    std::vector<OutputEvent> events;
    Engine::OutputHandler handler() {
        return [this](const OutputEvent& e) { events.push_back(e); };
    }
    void clear() { events.clear(); }

    // Typed accessors — assert the event at index i is the expected type.
    template<typename T>
    const T& get(size_t i) const {
        assert(i < events.size());
        assert(std::holds_alternative<T>(events[i]));
        return std::get<T>(events[i]);
    }
};

// ─── Tests ────────────────────────────────────────────────────────────────────

// Resting limit order: should emit Ack then OrderRested, no trades.
void test_limit_order_rests() {
    Capture cap;
    Engine engine(cap.handler());

    Order o = make_limit(Side::BID, 99.0, 100);
    engine.process(NewOrderEvent{ o });

    assert(cap.events.size() == 2);
    assert(cap.get<OrderAck>(0).order_id == o.order_id);
    assert(cap.get<OrderRested>(1).order_id == o.order_id);
    assert(cap.get<OrderRested>(1).quantity == 100);

    printf("PASS test_limit_order_rests\n");
}

// Matching limit orders: should emit Ack for each + TradeExecuted, book empty.
void test_limit_orders_match() {
    Capture cap;
    Engine engine(cap.handler());

    Order ask = make_limit(Side::ASK, 100.0, 50);
    Order bid = make_limit(Side::BID, 100.0, 50);

    engine.process(NewOrderEvent{ ask });
    cap.clear(); // discard ask ack/rested

    engine.process(NewOrderEvent{ bid });

    // Expect: OrderAck for bid, TradeExecuted, no OrderRested (fully filled).
    assert(cap.events.size() == 2);
    cap.get<OrderAck>(0);
    const auto& trade = cap.get<TradeExecuted>(1);
    assert(trade.trade.quantity == 50);
    assert(trade.trade.price == 100.0);
    assert(trade.trade.buy_order_id == bid.order_id);
    assert(trade.trade.sell_order_id == ask.order_id);

    assert(engine.book().empty());

    printf("PASS test_limit_orders_match\n");
}

// Partial fill: incoming bid larger than resting ask.
// Should emit trade + OrderRested for the remainder.
void test_partial_fill_emits_rested() {
    Capture cap;
    Engine engine(cap.handler());

    Order ask = make_limit(Side::ASK, 100.0, 30);
    Order bid = make_limit(Side::BID, 100.0, 100);

    engine.process(NewOrderEvent{ ask });
    cap.clear();

    engine.process(NewOrderEvent{ bid });

    // Ack, TradeExecuted(30), OrderRested(70)
    assert(cap.events.size() == 3);
    cap.get<OrderAck>(0);
    assert(cap.get<TradeExecuted>(1).trade.quantity == 30);
    const auto& rested = cap.get<OrderRested>(2);
    assert(rested.order_id == bid.order_id);
    assert(rested.quantity == 70);

    printf("PASS test_partial_fill_emits_rested\n");
}

// Market order sweep across multiple price levels.
void test_market_order_sweep() {
    Capture cap;
    Engine engine(cap.handler());

    engine.process(NewOrderEvent{ make_limit(Side::ASK, 100.0, 50) });
    engine.process(NewOrderEvent{ make_limit(Side::ASK, 101.0, 50) });
    cap.clear();

    Order mkt = make_market(Side::BID, 80);
    engine.process(NewOrderEvent{ mkt });

    // Ack + two TradeExecuted (50@100, 30@101), no OrderRested (market killed).
    assert(cap.events.size() == 3);
    cap.get<OrderAck>(0);
    assert(cap.get<TradeExecuted>(1).trade.price == 100.0);
    assert(cap.get<TradeExecuted>(1).trade.quantity == 50);
    assert(cap.get<TradeExecuted>(2).trade.price == 101.0);
    assert(cap.get<TradeExecuted>(2).trade.quantity == 30);

    printf("PASS test_market_order_sweep\n");
}

// Cancel existing order: should emit OrderCancelled.
void test_cancel_emits_cancelled() {
    Capture cap;
    Engine engine(cap.handler());

    Order o = make_limit(Side::BID, 99.0, 100);
    engine.process(NewOrderEvent{ o });
    cap.clear();

    engine.process(CancelOrderEvent{ o.order_id });

    assert(cap.events.size() == 1);
    assert(cap.get<OrderCancelled>(0).order_id == o.order_id);
    assert(engine.book().empty());

    printf("PASS test_cancel_emits_cancelled\n");
}

// Cancel non-existent order: should emit ActionRejected.
void test_cancel_nonexistent_rejected() {
    Capture cap;
    Engine engine(cap.handler());

    engine.process(CancelOrderEvent{ 999999 });

    assert(cap.events.size() == 1);
    const auto& rej = cap.get<ActionRejected>(0);
    assert(rej.order_id == 999999);
    assert(rej.reason == RejectReason::ORDER_NOT_FOUND);

    printf("PASS test_cancel_nonexistent_rejected\n");
}

// Modify order: should update quantity, no trade emitted.
void test_modify_order() {
    Capture cap;
    Engine engine(cap.handler());

    Order o = make_limit(Side::ASK, 101.0, 100);
    engine.process(NewOrderEvent{ o });
    cap.clear();

    engine.process(ModifyOrderEvent{ o.order_id, 40 });

    assert(cap.events.size() == 1);
    cap.get<OrderAck>(0); // ack the modify
    assert(engine.book().order_quantity(o.order_id) == 40);

    printf("PASS test_modify_order\n");
}

// Modify with invalid quantity: should emit ActionRejected.
void test_modify_invalid_quantity_rejected() {
    Capture cap;
    Engine engine(cap.handler());

    Order o = make_limit(Side::ASK, 101.0, 100);
    engine.process(NewOrderEvent{ o });
    cap.clear();

    // Increasing quantity is not allowed (loses time priority).
    engine.process(ModifyOrderEvent{ o.order_id, 200 });

    assert(cap.events.size() == 1);
    assert(cap.get<ActionRejected>(0).reason == RejectReason::INVALID_QUANTITY);

    printf("PASS test_modify_invalid_quantity_rejected\n");
}

// ingress_timestamp increases monotonically across events.
void test_ingress_timestamps_monotonic() {
    Capture cap;
    Engine engine(cap.handler());

    engine.process(NewOrderEvent{ make_limit(Side::ASK, 100.0, 10) });
    engine.process(NewOrderEvent{ make_limit(Side::ASK, 101.0, 10) });

    uint64_t t0 = cap.get<OrderAck>(0).ingress_timestamp;
    uint64_t t1 = cap.get<OrderAck>(2).ingress_timestamp;
    assert(t1 > t0);

    printf("PASS test_ingress_timestamps_monotonic\n");
}

// ─── Main ─────────────────────────────────────────────────────────────────────
// g++ -std=c++17 -o test_engine test_engine.cpp engine.cpp order_book.cpp

int main() {
    test_limit_order_rests();
    test_limit_orders_match();
    test_partial_fill_emits_rested();
    test_market_order_sweep();
    test_cancel_emits_cancelled();
    test_cancel_nonexistent_rejected();
    test_modify_order();
    test_modify_invalid_quantity_rejected();
    test_ingress_timestamps_monotonic();

    printf("\nAll tests passed.\n");
    return 0;
}
