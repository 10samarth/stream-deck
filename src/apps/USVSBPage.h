#pragma once

#include "../services/LiveData.h"

namespace USVSBPage {

void redraw(const LiveData::Snapshot& clock);
void update(const LiveData::Snapshot& clock);

}  // namespace USVSBPage
