#include "engine.h"
#include "simulator.h"
#include "latency_recorder.h"

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> fields;
    std::stringstream ss(s);
    std::string field;
    while (std::getline(ss, field, delim)) {
        fields.push_back(field);
    }
    return fields;
}

// ─── EventReader ──────────────────────────────────────────────────────────────
// Deserializes input events from a CSV file, one per line.
// Skips blank lines and comment lines (starting with '#').
// Returns std::nullopt on EOF or unrecoverable parse error.
//
// Production note: in a real feed handler this would be a zero-copy parser
// reading directly from a ring buffer off the network. The interface is
// identical — next() returning one event at a time — so swapping is mechanical.

EventReader::EventReader(const std::string& path) : file_(path) {}

// Returns the next parsed event, or std::nullopt on EOF/error.
// # action, order_id, side, type, price, quantity
// NEW,1,BID,LIMIT,99.50,100
// NEW,2,ASK,LIMIT,101.00,50
// CANCEL,1,,,, 
// MODIFY,2,,,, 40
// NEW,3,BID,MARKET,,200
std::optional<InputEvent> EventReader::next() {
	std::string line;
	while (std::getline(this->file_, line)) {
		std::optional<InputEvent> res = parse_line(line);
		if (res.has_value()) { return res; }
	}
	return std::nullopt;
}

bool EventReader::is_open() const {
	return this->file_.is_open();
}

std::optional<InputEvent> EventReader::parse_line(const std::string& line) {
	if (line.size() == 0 || line[0] == '#' || line[0] == EOF) { return std::nullopt; }
	std::vector<std::string> fields = split(line, ',');
	if (fields[0] == "NEW") {
		return NewOrderEvent{
			Order{
				std::stoul(fields[1]),
				(fields[2] == "BID") ? Side::BID : Side::ASK,
				(fields[3] == "LIMIT") ? OrderType::LIMIT : OrderType::MARKET,
				fields[4].empty() ? 0.0 : std::stod(fields[4]),
				std::stoul(fields[5]),
				0
			}
		};
	} else if (fields[0] == "CANCEL") {
		return CancelOrderEvent{
			std::stoul(fields[1])
		};
	} else if (fields[0] == "MODIFY") {
		return ModifyOrderEvent{
			std::stoul(fields[1]),
			std::stoul(fields[5])
		};
	} else {
		fprintf(stderr, "unknown action");
		return std::nullopt;
	}
}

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

EventLogger::EventLogger(const std::string& path) : file_(path) {}

// Returns an OutputHandler bound to this logger.
// Pass this to Engine's constructor.
Engine::OutputHandler EventLogger::handler() {
	return [this](const OutputEvent& ev) { this->log(ev); }; // or this?
}

// In-memory log for test assertions.
const std::vector<OutputEvent>& EventLogger::events() const {
	return this->events_;
}

void EventLogger::clear() {
	this->events_.clear();
}

static std::string output_event_to_string(const OrderAck& ev) {
	return "ACK,"
		+ std::to_string(ev.order_id) + ","
		+ std::to_string(ev.ingress_timestamp);
}

static std::string output_event_to_string(const OrderRested& ev) {
	return "RESTED,"
		+ std::to_string(ev.order_id) + ","
		+ std::format("{}", ev.price) + ","
		+ std::to_string(ev.quantity);
}

static std::string output_event_to_string(const OrderCancelled& ev) {
	return "CANCELLED,"
		+ std::to_string(ev.order_id);
}

static std::string output_event_to_string(const ActionRejected& ev) {
	std::string res = "REJECTED,"
		+ std::to_string(ev.order_id) + ",";
	switch (ev.reason) {
		case RejectReason::ORDER_NOT_FOUND:
			return res + "ORDER_NOT_FOUND";
		case RejectReason::INVALID_QUANTITY:
			return res + "INVALID_QUANTITY";
		default:
			fprintf(stderr, "fatal: non-enum case in switch(enum)");
			return "";
			// should never happen because it's an enum
	} // how I wish #[derive(Debug)] exists
}

static std::string output_event_to_string(const TradeExecuted& ev) {
	return "TRADE,"
		+ std::to_string(ev.trade.buy_order_id) + ","
		+ std::to_string(ev.trade.sell_order_id) + ","
		+ std::to_string(ev.trade.price) + ","
		+ std::to_string(ev.trade.quantity) + ","
		+ std::to_string(ev.ingress_timestamp);
}

void EventLogger::log(const OutputEvent& event) {
	events_.push_back(event);
	std::visit([this](auto& ev){
		file_ << output_event_to_string(ev) << '\n';
		file_.flush();
	}, event);
}


// ─── Simulator ────────────────────────────────────────────────────────────────
// Wires EventReader → Engine → EventLogger.
// Drives the event loop until EOF or error.
//
// Usage:
//   Simulator sim("orders.csv", "log.csv");
//   sim.run();
//   // inspect sim.logger().events() for assertions

Simulator::Simulator(const std::string& input_path, const std::string& log_path, LatencyRecorder& rec)
	: logger_(EventLogger{ log_path }),
	engine_(Engine{ this->logger_.handler() }),
	reader_(EventReader{ input_path }),
	rec_(rec) {}

// Run until EOF. Returns number of events processed.
uint64_t Simulator::run() {
	uint64_t cnt{ 0 };
	while (auto res = this->reader_.next()) {
		if (!res.has_value()) { break; }
		this->rec_.start();
		this->engine_.process(*res);
		this->rec_.stop();
		++cnt;
	}
	return cnt;
}

const EventLogger& Simulator::logger() const {
	return this->logger_;
}
