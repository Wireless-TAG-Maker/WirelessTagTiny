// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <FS.h>

namespace wireless_tag {
bool releaseIdleSlot0();
bool acquireSpiPads();
fs::FS *mountSlot0(uint32_t frequencyKHz);
void unmountSlot0();
} // namespace wireless_tag
