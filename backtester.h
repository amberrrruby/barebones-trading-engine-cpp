#pragma once

#include "engine.h"
#include "strategy.h"
#include <memory>
#include <vector>

struct BacktestResult {
	std::vector<InputEvent> strategy_events;
	std::vector<OutputEvent> engine_events;
};

class Backtester {
public:
	Backtester() : res_({}, {}) {}
	void reset();
	BacktestResult& replay_and_report(const std::vector<InputEvent>& seed_events, Engine& engine, Strategy& strategy);
	void log_engine_event(const OutputEvent& ev);
	void log_strategy_event(const InputEvent& ev);

private:
	BacktestResult res_;
};
