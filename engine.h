#pragma once

#include "order_book.h"
#include <variant>
#include <functional>
#include <cstdint>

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

class Engine {
public:
    // OutputHandler is called synchronously during process() for every output
    // event produced. May be called multiple times per input (e.g. sweep fills).
    using OutputHandler = std::function<void(const OutputEvent&)>;

    explicit Engine(OutputHandler handler);

    // Process one input event. Never blocks. Never throws.
    // All output is delivered via the handler before this returns.
    void process(const InputEvent& event);

    // Expose book state for testing / market data queries.
    const OrderBook& book() const;

private:
    OrderBook     book_;
    OutputHandler handler_;
    uint64_t      ingress_time_ = 0; // monotonic ns counter (real impl: RDTSC or SO_TIMESTAMPING)

    void handle(const NewOrderEvent&);
    void handle(const CancelOrderEvent&);
    void handle(const ModifyOrderEvent&);
};
