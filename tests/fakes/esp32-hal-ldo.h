#pragma once
#include <cassert>
using ldo_channel_handle_t = void *;
inline bool padsOn = false, padsOK = true, padsReleaseOK = true;
inline int ldoAcquireChannel(int id, int mv, bool adjustable, ldo_channel_handle_t *out)
{
    assert(!padsOn && id == 4 && mv == 3300 && !adjustable);
    if (!padsOK) return -1;
    padsOn = true;
    *out = &padsOn;
    return 0;
}
inline int ldoReleaseChannel(ldo_channel_handle_t handle)
{
    assert(padsOn && handle == &padsOn);
    if (!padsReleaseOK) return -1;
    padsOn = false;
    return 0;
}
#ifdef CONFIG_IDF_TARGET_ESP32S31
constexpr int expectedChannel = 1;
#else
constexpr int expectedChannel = 4;
#endif
inline bool attached = false, preparing = false;
inline void ldoSdmmcPrepareAcquire(int id)
{
    assert(id == expectedChannel && !preparing && !attached && !padsOn);
    preparing = true;
}
inline void ldoSdmmcDriverCreateFailed(int id)
{
    assert(id == expectedChannel && preparing);
    preparing = false;
}
inline void ldoSdmmcDriverAttached(int id)
{
    assert(id == expectedChannel && preparing);
    attached = true;
    preparing = false;
}
inline void ldoSdmmcDriverDetached(int id)
{
    assert(id == expectedChannel && attached);
    attached = false;
}
