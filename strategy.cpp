#include "strategy.h"

Strategy::Strategy(InputHandler responder) : responder_(std::move(responder)) {}
