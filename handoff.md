# Trading Engine — Handoff

Event-driven matching engine built from scratch in C++17. Follows the 7-milestone roadmap from the original proposal, with some reordering: latency instrumentation was pulled forward before the strategy interface and backtester, since the simulation harness made it a natural fit.

**Stack:** C++17, GCC (MSYS2/UCRT64)  
**Files produced so far:** `order_book.h`, `order_book.cpp`, `engine.h`, `engine.cpp`, `simulator.h`, `simulator.cpp`, `latency_recorder.h`, `latency_recorder.cpp`, test files for each.

---

## Status

| Milestone | Name | Status |
|---|---|---|
| 0 | Domain Familiarization | ✅ done |
| 1 | Order Book | ✅ done |
| 2 | Matching Engine (Engine + events) | ✅ done |
| 3 | Simulation Harness | ✅ done |
| 4 | Latency Instrumentation | ✅ done |
| 5 | Strategy Interface | not started |
| 6 | Backtester | not started |
| 7 | Performance Engineering | not started |
| 8 | Polish | not started |

---

## What's been built

### Milestone 1 — `OrderBook`

**Data structures:**
- `std::map<double, std::list<Order>, std::greater<double>>` for bids (descending)
- `std::map<double, std::list<Order>>` for asks (ascending)
- `std::unordered_map<uint64_t, std::list<Order>::iterator>` for O(1) cancel/modify by order ID

**Key design decisions:**
- `std::list` per price level for stable iterators — cancel is O(1) via stored iterator, no linear scan
- Matching engine is single-threaded per symbol; no locking needed by design
- `modify_order` only reduces quantity — increasing or repricing is cancel + re-add (would lose time priority anyway)
- Market orders are killed on depletion, never rest on the book
- Match price is the resting order's price, not the aggressor's

**Public API:**
```cpp
std::vector<Trade> add_order(const Order& order);
bool cancel_order(uint64_t order_id);
bool modify_order(uint64_t order_id, uint64_t new_quantity);
double best_bid() const;
double best_ask() const;
uint64_t order_quantity(uint64_t order_id) const;
bool empty() const;
```

**Known gap:** `order_quantity` returning 0 is ambiguous between "not found" and "found but fully filled." A `find_order(order_id) -> const Order*` method is the right fix — deferred until a milestone actually needs it.

---

### Milestone 2 — `Engine`

**Event types (input):** `std::variant<NewOrderEvent, CancelOrderEvent, ModifyOrderEvent>`

**Event types (output):** `std::variant<OrderAck, OrderRested, OrderCancelled, ActionRejected, TradeExecuted>`

**Key design decisions:**
- `std::variant` over inheritance — avoids virtual dispatch in the hot path
- Engine exposes `process(InputEvent)`, caller owns the event loop — keeps engine testable without threading and swappable between live/simulation
- Output via `std::function<void(const OutputEvent&)>` callback — single input can produce N trades (sweep), return value would couple caller to engine lifecycle
- `ingress_time_` is a monotonic counter; replace with `__rdtsc()` or `SO_TIMESTAMPING` for real latency measurement
- `ActionRejected` (renamed from `OrderRejected`) covers both cancel-not-found and modify-invalid-quantity via `RejectReason` enum

**Dispatch pattern:**
```cpp
void Engine::process(const InputEvent& event) {
    std::visit([this](auto& ev){ handle(ev); }, event);
}
// Three handle() overloads, one per input event type
```

---

### Milestone 3 — `Simulator`

**CSV format:**
```
# action, order_id, side, type, price, quantity
NEW,1,BID,LIMIT,99.50,100
NEW,2,ASK,LIMIT,101.00,50
CANCEL,1,,,,
MODIFY,2,,,,40
NEW,3,BID,MARKET,,200
```
- Unused fields left empty but column positions are fixed
- `#` lines and blank lines skipped

**Components:**
- `EventReader` — `next() -> std::optional<InputEvent>`, parses one line at a time
- `EventLogger` — `OutputHandler` that writes to CSV log and accumulates in-memory for test assertions
- `Simulator` — wires reader → engine → logger, drives loop in `run() -> uint64_t`

**Key design decisions:**
- `EventReader`/`EventLogger` own `std::ifstream`/`std::ofstream` — RAII, no explicit close needed
- `ofstream` flushes per write (via `file_.flush()`) — expensive at high throughput, correct for simulation
- `EventLogger` passed as `OutputHandler` lambda: `[this](const OutputEvent& ev){ log(ev); }`
- Swapping CSV for binary only requires replacing `EventReader::parse_line` — everything downstream is unchanged

---

### Milestone 4 — `LatencyRecorder`

**What it does:** records nanosecond delta per `process()` call, computes min/max/mean/percentiles post-run.

**Timer:** `std::chrono::steady_clock` — swap `now_ns()` to `__rdtsc()` (from `<x86intrin.h>`) for sub-microsecond accuracy. RDTSC returns cycles; divide by CPU GHz to get nanoseconds. Add `_mm_lfence()` before each call if measuring sub-100-cycle operations.

**`Simulator` integration:** takes `LatencyRecorder&` by reference (caller owns lifetime). Reference member — must be initialized in member initializer list. No default two-argument constructor anymore.

**Production note:** pre-allocated fixed-size ring buffer instead of `std::vector`, off-thread reporting. `std::vector::reserve(expected_samples)` in constructor avoids reallocation during the hot loop for now.

---

## Next milestone — Strategy Interface (original Milestone 4)

Goal: allow pluggable strategies that react to output events and submit new orders back to the engine, without knowing anything about order book internals.

The original proposal's interface:
```cpp
class Strategy {
    virtual void on_market_data(...) = 0;
    virtual void on_trade(...) = 0;
    virtual void on_order_filled(...) = 0;
};
```

Starting question to think about before the next session: how should a strategy submit orders back into the engine? It can't call `engine_.process()` directly (that couples strategy to engine). What's the right indirection?

---

## C++ concepts introduced so far

- Member initializer lists
- `std::variant` + `std::visit` (tagged union, exhaustive dispatch)
- Lambdas and captures; `std::function` as type-erased callable
- `explicit` constructors
- `std::optional<T>` (`Option<T>` equivalent)
- `std::list` iterator stability — why `std::vector` and `std::queue` don't work here
- `const` correctness — `operator[]` vs `.find()` on const maps
- RAII — destructors close file handles automatically
- `static` on free functions vs member functions
- `std::min_element` / `std::max_element` return iterators, not values
- `std::accumulate` — use `0ULL` not `0` for uint64_t sums
- `std::chrono::steady_clock` for portable nanosecond timing
- `__rdtsc()` via `<x86intrin.h>` for cycle-accurate timing (GCC/Clang)

---

## Teaching preferences (for the mentor)

- Hints only — no full implementations unless explicitly asked
- Escalation path: hint → more specific hint → pseudocode → full solution
- Direct, professional tone, no questions at end of responses
- Minimal formatting unless complexity warrants it
- Push quant/HFT context and real-world production practice alongside each milestone
