#include "DisplayOrientation.h"

#include <Preferences.h>

#include "../config/DeckConfig.h"
#include "../core/Hardware.h"

namespace {

void applyOrientation(bool flipped) {
  display.setRotation(
    flipped ? DeckConfig::FLIPPED_DISPLAY_ROTATION : DeckConfig::DEFAULT_DISPLAY_ROTATION
  );
}

}  // namespace

namespace DisplayOrientation {

void begin() {
  Preferences preferences;
  const bool flipped = preferences.begin("display", true) &&
    preferences.getBool("flipped", false);
  applyOrientation(flipped);
}

bool isFlipped() {
  return display.getRotation() == DeckConfig::FLIPPED_DISPLAY_ROTATION;
}

bool setFlipped(bool flipped) {
  if (flipped == isFlipped()) {
    return false;
  }

  applyOrientation(flipped);
  Preferences preferences;
  if (preferences.begin("display", false)) {
    preferences.putBool("flipped", flipped);
  }
  return true;
}

}  // namespace DisplayOrientation
