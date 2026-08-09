#include "order_book.h"
#include "engine.h"
#include <assert.h>

// using OutputHandler = std::function<void(const OutputEvent&)>;

Engine::Engine(OutputHandler handler) : handler_(handler) { this->trades_buffer_.reserve(8); }

// Process one input event. Never blocks. Never throws.
// All output is delivered via the handler before this returns.
void Engine::process(const InputEvent& event) {
	++this->ingress_time_;
	std::visit([this](auto& ev){ handle(ev); }, event);
}

// Expose book state for testing / market data queries.
const OrderBook& Engine::book() const {
	return this->book_;
}


// struct NewOrderEvent { Order order; };
void Engine::handle(const NewOrderEvent& ev) {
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
void Engine::handle(const CancelOrderEvent& ev) {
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
void Engine::handle(const ModifyOrderEvent& ev) {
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
