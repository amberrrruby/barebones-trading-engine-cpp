#pragma once

#include "order_book.h"
#include <assert.h>
#include <cstdint>
#include <functional>
#include <numeric>
#include <variant>


// ─── Input events ─────────────────────────────────────────────────────────────
// Everything the engine can receive. std::variant avoids virtual dispatch —
// critical in the hot path. In production this would be a tagged union or
// a flat byte buffer off the wire.

struct NewOrderEvent {
    Order order;
};

struct CancelOrderEvent {
    uint64_t order_id;
};

struct ModifyOrderEvent {
    uint64_t order_id;
    uint64_t new_quantity;
};

using InputEvent = std::variant<NewOrderEvent, CancelOrderEvent, ModifyOrderEvent>;

// ─── Output events ────────────────────────────────────────────────────────────
// Engine emits these downstream — to a risk system, market data feed,
// execution reports, etc. Consumers subscribe via the OutputHandler callback.

enum class RejectReason { ORDER_NOT_FOUND, INVALID_QUANTITY }; // TODO: implement to string

struct OrderAck {
    uint64_t order_id;
    uint64_t ingress_timestamp; // when the engine received the event (ns)
};

struct OrderRested {
    uint64_t order_id;
    double   price;
    uint64_t quantity; // quantity actually resting (may be < original if partially filled)
};

struct OrderCancelled {
    uint64_t order_id;
};

struct ActionRejected {
    uint64_t  order_id;
    RejectReason reason;
};

struct TradeExecuted {
    Trade    trade;
    uint64_t ingress_timestamp;
};

using OutputEvent = std::variant<
    OrderAck,
    OrderRested,
    OrderCancelled,
    ActionRejected,
    TradeExecuted
>;

// ─── Engine ───────────────────────────────────────────────────────────────────
// Single-threaded per symbol. Owns the OrderBook.
// Caller drives the event loop — engine just processes one event at a time.
//
// Production note: in an HFT context, the engine would sit on a dedicated
// core, polling a lock-free SPSC queue (e.g. LMAX Disruptor pattern).
// std::function has overhead (heap alloc, indirect call) — production systems
// use a plain function pointer or a templated handler to stay in the fast path.

using OutputHandler = std::function<void(const OutputEvent&)>;

template<typename Handler = OutputHandler>
class Engine {
public:
    // OutputHandler is called synchronously during process() for every output
    // event produced. May be called multiple times per input (e.g. sweep fills).

    explicit Engine(Handler handler) : handler_(std::move(handler)) { this->trades_buffer_.reserve(8); }

	void set_output_handler(Handler handler) { handler_ = std::move(handler); }

    // Process one input event. Never blocks. Never throws.
    // All output is delivered via the handler before this returns.
	void process(const InputEvent& event) {
		++this->ingress_time_;
		std::visit([this](auto& ev){ handle(ev); }, event);
	}

	// Expose book state for testing / market data queries.
	const OrderBook& book() const {
		return this->book_;
	}

private:
    OrderBook     book_;
    Handler       handler_;
    uint64_t      ingress_time_ = 0; // monotonic ns counter (real impl: RDTSC or SO_TIMESTAMPING)
	std::vector<Trade> trades_buffer_{ };

	// struct NewOrderEvent { Order order; };
	void handle(const NewOrderEvent& ev) {
		const Order& order = ev.order;
		// TODO: handle bad state here
		handler_(OrderAck{
			order.order_id,
			this->ingress_time_
		});
		book_.add_order(order, this->trades_buffer_);
		assert(this->trades_buffer_.capacity() == 8); // performance assert: reallocated
		for (const Trade& tr: this->trades_buffer_) {
			handler_(TradeExecuted{
				tr,
				this->ingress_time_
			});
		}
		uint64_t filled = std::accumulate(
			this->trades_buffer_.begin(),
			this->trades_buffer_.end(),
			0ULL,
			[](uint64_t acc, const Trade& t){ return acc + t.quantity; }
		);
		if (order.type == OrderType::LIMIT && filled < order.quantity) {
			handler_(OrderRested{
				order.order_id,
				order.price,
				order.quantity - filled
			});
		}
	}

	// struct CancelOrderEvent { uint64_t order_id; };
	void handle(const CancelOrderEvent& ev) {
		const uint64_t order_id = ev.order_id;
		if (book_.cancel_order(order_id)) {
			handler_(OrderCancelled{ order_id });
		} else {
			handler_(ActionRejected{
				order_id,
				RejectReason::ORDER_NOT_FOUND
			});
		}
	}

	// struct ModifyOrderEvent { uint64_t order_id; uint64_t new_quantity; };
	void handle(const ModifyOrderEvent& ev) {
		const uint64_t order_id = ev.order_id;
		const uint64_t new_quantity = ev.new_quantity;
		if (!book_.order_quantity(order_id)) {
			handler_(ActionRejected{
				order_id,
				RejectReason::ORDER_NOT_FOUND
			});
		} else if (book_.modify_order(order_id, new_quantity)) {
			handler_(OrderAck{
				order_id,
				this->ingress_time_
			});
		} else {
			handler_(ActionRejected{
				order_id,
				RejectReason::INVALID_QUANTITY
			});
		}
	}
};

