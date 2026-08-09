#pragma once

#include "engine.h"
#include <functional>

class Strategy {
public:
	using InputHandler = std::function<void(const InputEvent&)>;
	explicit Strategy(InputHandler responder);

	void set_input_handler(InputHandler responder) { responder_ = std::move(responder); }

	virtual void react_to_engine(const OutputEvent& ev) = 0;
	virtual void on_start() = 0;
	virtual ~Strategy() = default;

protected:
	void respond(const InputEvent& ev) { this->responder_(ev); }

private:
	InputHandler responder_;
};
