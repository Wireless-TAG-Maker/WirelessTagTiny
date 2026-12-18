// Copyright (c) 2026 Wireless-Tag
// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagTiny.h"

WirelessTagTinyClass Tiny;

const char *WirelessTagTinyClass::boardName() const
{
    return WT_BOARD_NAME;
}
