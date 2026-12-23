// Built alongside the bundled SDL on platforms where pumping SDL also takes
// events from the host's native queue. These helpers are private to SDL, so
// expose only the operations MGFX needs. No change to the host's event filter.
#include "events/SDL_events_c.h"

#if defined(SDL_STATIC_LIB)
#define MGFX_SDL_API
#elif defined(_WIN32)
#define MGFX_SDL_API __declspec(dllexport)
#else
#define MGFX_SDL_API __attribute__((visibility("default")))
#endif

MGFX_SDL_API void MGFX_MaintainSDLEvents(void);
MGFX_SDL_API void MGFX_MaintainSDLEvents(void)
{
    // As in SDL_PumpEventsInternal, release the last batch's temporary data
    // and update devices (including opt-in gamepads), without the video pump.
    SDL_FreeTemporaryMemory();
    SDL_ReleaseAutoReleaseKeys();
    SDL_PumpEventMaintenance();
}

#ifdef SDL_VIDEO_DRIVER_COCOA
MGFX_SDL_API void MGFX_SetSDLKeyboardFocus(SDL_Window *window);
MGFX_SDL_API void MGFX_SetSDLKeyboardFocus(SDL_Window *window)
{
    SDL_SetKeyboardFocus(window);
}
#endif
