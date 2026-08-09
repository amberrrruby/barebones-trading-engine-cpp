#pragma once

#include <algorithm>
#include <cstdint>
#include <list>
#include <map>
#include <memory_resource>
#include <stdexcept>
#include <unordered_map>
#include <vector>

// ─── Enums ────────────────────────────────────────────────────────────────────

enum class Side     { BID, ASK };
enum class OrderType { LIMIT, MARKET };

// ─── Core structs ─────────────────────────────────────────────────────────────

struct Order {
    uint64_t  order_id;
    Side      side;
    OrderType type;
    double    price;     // ignored for MARKET orders
    uint64_t  quantity;  // remaining unfilled quantity
    uint64_t  timestamp; // used for time priority (lower = earlier)
};

struct Trade {
    uint64_t buy_order_id;
    uint64_t sell_order_id;
    double   price;      // price at which the match occurred (resting order's price)
    uint64_t quantity;   // shares exchanged
};

// ─── OrderBook ────────────────────────────────────────────────────────────────

class OrderBook {
public:
    // Add an order. Triggers matching immediately.
    // Returns all trades generated (empty if order rests unmatched).
    // MARKET orders that can't fully fill are killed (not rested).
    // LIMIT orders that can't fully fill rest on the book.
    void add_order(const Order& order, std::vector<Trade>& out);

    // Cancel a resting order by ID.
    // Returns true on success, false if order_id not found.
    bool cancel_order(uint64_t order_id);

    // Reduce quantity of a resting order.
    // Increasing quantity or changing price is not supported (cancel + re-add instead).
    // Returns false if order_id not found or new_quantity >= current quantity, true otherwise
    bool modify_order(uint64_t order_id, uint64_t new_quantity);

    // ── Queries ───────────────────────────────────────────────────────────────

    // Best (highest) resting bid price. Throws if bid side is empty.
    double best_bid() const;

    // Best (lowest) resting ask price. Throws if ask side is empty.
    double best_ask() const;

    // Remaining quantity of a resting order. Returns 0 if not found.
	// NOTE: 0 can mean "not found" or fully filled too, but the latter is resolved off so it means the former.
	// Requires an `Option<T>` solution if differentiation needed
    uint64_t order_quantity(uint64_t order_id) const;

    // True if no resting orders on either side.
    bool empty() const;

private:
	std::pmr::unsynchronized_pool_resource resource_;
	std::map<double, std::pmr::list<Order>, std::less<double>> orderbook_ask; // sell
	std::map<double, std::pmr::list<Order>, std::greater<double>> orderbook_bid; // buy
	std::pmr::unordered_map<uint64_t, std::pmr::list<Order>::iterator> id_to_order;
	uint64_t current_time{ 0 };

	void add_ask_order(const Order& order, std::vector<Trade>& out);
	void add_bid_order(const Order& order, std::vector<Trade>& out);
};
