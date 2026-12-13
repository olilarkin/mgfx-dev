// ImGui user config (IMGUI_USER_CONFIG), used for Windows shared builds only.
//
// ImGui keeps its state in a global (GImGui). If the exe and mgfx.dll each had
// their own copy of ImGui, the context created inside mgfx.dll would be
// invisible to ImGui calls made from the exe (null GImGui -> crash). Instead,
// ImGui is compiled into mgfx.dll and its API is exported from there.
#pragma once

#if defined(MGFX_EXPORTS)
  #define IMGUI_API __declspec(dllexport)
#else
  #define IMGUI_API __declspec(dllimport)
#endif
