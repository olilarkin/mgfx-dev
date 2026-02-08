#pragma once

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#define MGFX_RTSAN_REALTIME_ENTER() __rtsan_realtime_enter()
#define MGFX_RTSAN_REALTIME_EXIT()  __rtsan_realtime_exit()
#define MGFX_RTSAN_DISABLE()        __rtsan_disable()
#define MGFX_RTSAN_ENABLE()         __rtsan_enable()
#else
#define MGFX_RTSAN_REALTIME_ENTER() ((void)0)
#define MGFX_RTSAN_REALTIME_EXIT()  ((void)0)
#define MGFX_RTSAN_DISABLE()        ((void)0)
#define MGFX_RTSAN_ENABLE()         ((void)0)
#endif

namespace mgfx {
struct ScopedRealtimeCheck {
    ScopedRealtimeCheck()  { MGFX_RTSAN_REALTIME_ENTER(); }
    ~ScopedRealtimeCheck() { MGFX_RTSAN_REALTIME_EXIT(); }
};

// Temporarily suppress RTSan checking for known-safe third-party API calls
// (e.g., SDL_PutAudioStreamData uses an internal mutex that is uncontended
// during the audio get-callback)
struct ScopedRealtimeDisable {
    ScopedRealtimeDisable()  { MGFX_RTSAN_DISABLE(); }
    ~ScopedRealtimeDisable() { MGFX_RTSAN_ENABLE(); }
};
} // namespace mgfx
