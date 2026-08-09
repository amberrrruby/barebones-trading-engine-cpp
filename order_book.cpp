#include "order_book.h"

void OrderBook::add_ask_order(const Order& order, std::vector<Trade>& result) {
	auto& my_orderbook = this->orderbook_ask;
	auto& opposing_orderbook = this->orderbook_bid;
	result.clear();
	uint64_t quantity = order.quantity;
	if (order.type == OrderType::MARKET) {
		while (quantity && !opposing_orderbook.empty()) {
			auto it = opposing_orderbook.begin(); auto& [price, bucket] = *it;
			while (quantity && !bucket.empty()) {
				Order& matched_order = bucket.front();
				uint64_t matched_quantity = std::min(
					matched_order.quantity,
					quantity
				);
				uint64_t matched_order_id = matched_order.order_id;
				if (matched_quantity < matched_order.quantity) {
					// Partial match
					matched_order.quantity -= matched_quantity;
				} else {
					bucket.pop_front();
					id_to_order.erase(matched_order_id);
				}
				quantity -= matched_quantity;
				Trade t{
					matched_order_id,
					order.order_id,
					price,
					matched_quantity
				};
				result.push_back(t);
			}
			// Remove the entry in the orderbook if empty
			if (bucket.empty()) { opposing_orderbook.erase(it); }
		}
	} else {
		while (quantity && !opposing_orderbook.empty()) {
			auto it = opposing_orderbook.begin(); auto& [price, bucket] = *it;

			if (order.price > price) { break; }

			while (quantity && !bucket.empty()) {
				Order& matched_order = bucket.front();
				uint64_t matched_quantity = std::min(
					matched_order.quantity,
					quantity
				);
				uint64_t matched_order_id = matched_order.order_id;
				if (matched_quantity < matched_order.quantity) {
					// Partial match
					matched_order.quantity -= matched_quantity;
				} else {
					bucket.pop_front();
					id_to_order.erase(matched_order_id);
				}
				quantity -= matched_quantity;
				Trade t{
					matched_order_id,
					order.order_id,
					price,
					matched_quantity
				};
				result.push_back(t);
			}
			// Remove the entry in the orderbook if empty
			if (bucket.empty()) { opposing_orderbook.erase(it); }
		}
		if (quantity > 0) {
			Order residual_order{
				order.order_id,
				order.side,
				order.type,
				order.price,
				quantity,
				this->current_time++
			};
			if (my_orderbook.find(order.price) == my_orderbook.end()) {
				my_orderbook.emplace(
					std::piecewise_construct,
					std::forward_as_tuple(order.price),
					std::forward_as_tuple(&this->resource_)
				);
			}
			auto& bucket = my_orderbook.at(order.price);
			auto list_it = bucket.insert(bucket.end(), residual_order);
			id_to_order[order.order_id] = list_it;
		}
	}
}

void OrderBook::add_bid_order(const Order& order, std::vector<Trade>& result) {
	auto& my_orderbook = this->orderbook_bid;
	auto& opposing_orderbook = this->orderbook_ask;
	result.clear();
	uint64_t quantity = order.quantity;
	if (order.type == OrderType::MARKET) {
		while (quantity && !opposing_orderbook.empty()) {
			auto it = opposing_orderbook.begin(); auto& [price, bucket] = *it;
			while (quantity && !bucket.empty()) {
				Order& matched_order = bucket.front();
				uint64_t matched_quantity = std::min(
					matched_order.quantity,
					quantity
				);
				uint64_t matched_order_id = matched_order.order_id;
				if (matched_quantity < matched_order.quantity) {
					// Partial match
					matched_order.quantity -= matched_quantity;
				} else {
					bucket.pop_front();
					id_to_order.erase(matched_order_id);
				}
				quantity -= matched_quantity;
				Trade t{
					order.order_id,
					matched_order_id,
					price,
					matched_quantity
				};
				result.push_back(t);
			}
			// Remove the entry in the orderbook if empty
			if (bucket.empty()) { opposing_orderbook.erase(it); }
		}
	} else {
		while (quantity && !opposing_orderbook.empty()) {
			auto it = opposing_orderbook.begin(); auto& [price, bucket] = *it;

			if (order.price < price) { break; }

			while (quantity && !bucket.empty()) {
				Order& matched_order = bucket.front();
				uint64_t matched_quantity = std::min(
					matched_order.quantity,
					quantity
				);
				uint64_t matched_order_id = matched_order.order_id;
				if (matched_quantity < matched_order.quantity) {
					// Partial match
					matched_order.quantity -= matched_quantity;
				} else {
					bucket.pop_front();
					id_to_order.erase(matched_order_id);
				}
				quantity -= matched_quantity;
				Trade t{
					order.order_id,
					matched_order_id,
					price,
					matched_quantity
				};
				result.push_back(t);
			}
			// Remove the entry in the orderbook if empty
			if (bucket.empty()) { opposing_orderbook.erase(it); }
		}
		if (quantity > 0) {
			Order residual_order{
				order.order_id,
				order.side,
				order.type,
				order.price,
				quantity,
				this->current_time++
			};
			if (my_orderbook.find(order.price) == my_orderbook.end()) {
				my_orderbook.emplace(
					std::piecewise_construct,
					std::forward_as_tuple(order.price),
					std::forward_as_tuple(&this->resource_)
				);
			}
			auto& bucket = my_orderbook.at(order.price);
			auto list_it = bucket.insert(bucket.end(), residual_order);
			id_to_order[order.order_id] = list_it;
		}
	}
}

void OrderBook::add_order(const Order& order, std::vector<Trade>& out) {
	if (order.side == Side::ASK) {
		OrderBook::add_ask_order(order, out);
	} else {
		OrderBook::add_bid_order(order, out);
	}
}

bool OrderBook::cancel_order(uint64_t order_id) {
	if (!id_to_order.contains(order_id)) { return false; }
	auto it = id_to_order[order_id];
	Order& order = *it;
	if (order.side == Side::ASK) {
		// erase the linked list node
		auto& bucket = this->orderbook_ask[order.price];
		bucket.erase(it);
		if (bucket.empty()) { this->orderbook_ask.erase(order.price); }
		// delete entry from the orderbook
		id_to_order.erase(order_id);
	} else {
		// erase the linked list node
		auto& bucket = this->orderbook_bid[order.price];
		bucket.erase(it);
		if (bucket.empty()) { this->orderbook_bid.erase(order.price); }
		// delete entry from the orderbook
		id_to_order.erase(order_id);
	}
	return true;
}

bool OrderBook::modify_order(uint64_t order_id, uint64_t new_quantity) {
	if (!id_to_order.contains(order_id)) { return false; }
	Order& order = *(id_to_order[order_id]);
	if (order.quantity <= new_quantity) { return false; }
	order.quantity = new_quantity;
	return true;
}

double OrderBook::best_bid() const { return this->orderbook_bid.begin()->first; }

double OrderBook::best_ask() const { return this->orderbook_ask.begin()->first; }

uint64_t OrderBook::order_quantity(uint64_t order_id) const {
	auto it = id_to_order.find(order_id);
	return it != id_to_order.end() ? it->second->quantity : 0;
}

bool OrderBook::empty() const { return orderbook_ask.empty() && orderbook_bid.empty(); }
