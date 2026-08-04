#include "stub_strategy.h"
#include "engine.h"
#include <cassert>
#include <vector>

int main() {
    std::vector<OutputEvent> received;

    Engine engine([&](const OutputEvent& ev) {
        received.push_back(ev);
    });

    StubStrategy strategy([&](const InputEvent& ev) {
        engine.process(ev);
    });

    // Test 1: execute_action() submits an order, engine acks it
    received.clear();
    strategy.execute_action();
    assert(!received.empty());
    assert(std::holds_alternative<OrderAck>(received[0]));

    // Test 2: react_to_engine() doesn't crash on any OutputEvent type
    strategy.react_to_engine(OrderAck{123});
    strategy.react_to_engine(OrderRested{123});
    strategy.react_to_engine(ActionRejected{123, RejectReason::ORDER_NOT_FOUND});

    // Test 3: full loop — execute_action triggers a resting order,
    // feed a matching ask, trade fires, react_to_engine receives TradeExecuted
    received.clear();
    strategy.execute_action(); // submits BID LIMIT 99.99 qty 10
    InputEvent ask = NewOrderEvent{Order{456, Side::ASK, OrderType::LIMIT, 99.99, 10, 0}};
    engine.process(ask);
    bool got_trade = std::any_of(received.begin(), received.end(),
        [](const OutputEvent& e){ return std::holds_alternative<TradeExecuted>(e); });
    assert(got_trade);

    std::cout << "All strategy tests passed." << std::endl;
    return 0;
}
