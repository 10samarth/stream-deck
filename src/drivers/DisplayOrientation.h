#pragma once

namespace DisplayOrientation {

void begin();
bool isFlipped();
// Returns true when the display rotated and the current screen needs a redraw.
bool setFlipped(bool flipped);

}  // namespace DisplayOrientation
