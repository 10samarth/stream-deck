#pragma once

#include "ActionIds.h"

namespace MacActions {

void run(ActionId action);
void run(const DeckAction& action);

}  // namespace MacActions
