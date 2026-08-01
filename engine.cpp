#include "order_book.h"
#include "engine.h"

// using OutputHandler = std::function<void(const OutputEvent&)>;

Engine::Engine(OutputHandler handler) : handler_(handler) {}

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
	for (const Trade& tr: book_.add_order(order)) {
		handler_(TradeExecuted{
			tr,
			this->ingress_time_
		});
	}
	if (uint64_t q = book_.order_quantity(order.order_id); q) {
		handler_(OrderRested{
			order.order_id,
			order.price,
			q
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
