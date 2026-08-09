#include "backtester.h"
#include "engine.h"
#include "stub_strategy.h"
#include <cassert>
#include <iostream>

int main() {
    Backtester tst;

    Engine eng{ [](const OutputEvent&){} };
    StubStrategy strat{ [](const InputEvent&){} };

    eng.set_output_handler([&](const OutputEvent& ev){
        tst.log_engine_event(ev);
        strat.react_to_engine(ev);
    });
    strat.set_input_handler([&](const InputEvent& ev){
        tst.log_strategy_event(ev);
        eng.process(ev);
    });

    // Seed: place a resting ask that the strategy's on_start() bid will match
    std::vector<InputEvent> seeds = {
        NewOrderEvent{ Order{ 1, Side::ASK, OrderType::LIMIT, 99.99, 10, 0 } }
    };

    const BacktestResult& res = tst.replay_and_report(seeds, eng, strat);

    // Seed events must not appear in result
    assert(res.strategy_events.size() == 1); // on_start() submits one order
    assert(res.engine_events.size() >= 1);   // at least a TradeExecuted

    bool got_trade = std::any_of(
        res.engine_events.begin(), res.engine_events.end(),
        [](const OutputEvent& e){ return std::holds_alternative<TradeExecuted>(e); }
    );
    assert(got_trade);

    std::cout << "All backtester tests passed." << std::endl;
    return 0;
}
