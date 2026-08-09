#include "backtester.h"
#include <algorithm>

void Backtester::reset() { res_ = { {}, {} }; }

void Backtester::log_engine_event(const OutputEvent& ev) { this->res_.engine_events.push_back(ev); }

void Backtester::log_strategy_event(const InputEvent& ev) { this->res_.strategy_events.push_back(ev); }

BacktestResult& Backtester::replay_and_report(const std::vector<InputEvent>& seed_events, Engine& engine, Strategy& strategy) {
	// Set up market (engine) state with seed events
	for (const InputEvent& ev: seed_events) { engine.process(ev); }

	// Clean the result struct
	this->reset();

	// Trigger start
	strategy.on_start();

	// ... some magic will happen here, this->res_ will be filled
	
	return this->res_;
}
