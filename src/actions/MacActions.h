#pragma once

#include "ActionIds.h"

namespace MacActions {

void run(ActionId action);
void run(const DeckAction& action);
void sendConsumerControl(uint16_t control);

}  // namespace MacActions
