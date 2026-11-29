#pragma once

#include <Adafruit_GFX.h>

#include "../services/ContextData.h"
#include "DeckButton.h"

namespace ContextPage {

void drawButton(Adafruit_GFX& surface, ContextData::Profile profile, uint8_t slot,
                const DeckButton::Bounds& bounds, bool showLabel);

}  // namespace ContextPage
