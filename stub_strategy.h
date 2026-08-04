#pragma once

#include "strategy.h"
#include <iostream>
#include <variant>

class StubStrategy : public Strategy {
public:
    explicit StubStrategy(InputHandler responder)
        : Strategy(std::move(responder)) {}

    void react_to_engine(const OutputEvent& ev) override {
		std::cout << "stub strategy received event type: "
			<< (std::holds_alternative<OrderAck>(ev) ? "OrderAck"
				: std::holds_alternative<OrderRested>(ev) ? "OrderRested"
				: std::holds_alternative<OrderCancelled>(ev) ? "OrderCancelled"
				: std::holds_alternative<ActionRejected>(ev) ? "ActionRejected"
				: std::holds_alternative<TradeExecuted>(ev) ? "TradeExecuted" : "UNKNOWN") << std::endl;
		// #[derive(Debug)] imagine...
	}

    void execute_action() override {
		this->respond(NewOrderEvent{
			Order{
				123,
				Side::BID,
				OrderType::LIMIT,
				99.99,
				10,
				0 // ?
			}
		});
	}
};
