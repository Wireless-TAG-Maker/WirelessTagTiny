// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagTiny.h"
#include "core/BoardConfig.h"

bool WirelessTagTinyClass::begin()
{
    if (!initialized_) {
        pinMode(WT_BUTTON_PIN, wireless_tag::buttonMode);
        initialized_ = true;
    }
    return true;
}

bool WirelessTagTinyClass::buttonPressed() const
{
    return initialized_ && digitalRead(WT_BUTTON_PIN) == wireless_tag::buttonActiveLevel;
}
