#include "simulator.h"

// g++ -std=c++20 -O2 -g -o profiling profiling.cpp simulator.cpp latency_recorder.cpp engine.cpp order_book.cpp
int main() {
	std::vector<InputEvent> events; events.reserve(200000);
	EventReader evrd{ "synthetic.csv" };

	while (true) {
		if (const auto& res = evrd.next(); res.has_value()) {
			events.push_back(*res);
		} else { break; }
	}

	while (true) {
		auto eng = Engine{ [](const OutputEvent&){} };
		for (const auto& ev: events) { eng.process(ev); }
	}

	return 0;
}
