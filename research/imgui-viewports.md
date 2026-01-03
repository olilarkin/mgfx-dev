# ImGui Viewports (Multi-Window Docking) Investigation

## Summary

Investigation into what's needed to enable `ImGuiConfigFlags_ViewportsEnable` - the feature that allows dragging ImGui windows out to become separate OS windows.

## Current Status

**ImGui Branch**: We're using master branch (commit `922a11f08`)
**Viewport Support**: NOT available - requires the `docking` branch

The docking branch exists in our ImGui submodule:
```
remotes/origin/docking
```

## What the Docking Branch Provides

### SDL3 Backend (`imgui_impl_sdl3.cpp`)
The docking branch **HAS full multi-viewport support**:
- `ImGui_ImplSDL3_InitMultiViewportSupport()`
- `ImGui_ImplSDL3_ShutdownMultiViewportSupport()`
- Proper viewport handling for events, mouse position, window creation/destruction
- Platform callbacks for window lifecycle management

### WebGPU Backend (`imgui_impl_wgpu.cpp`)
The docking branch **DOES NOT have multi-viewport support**:
```
//  [ ] Renderer: Multi-viewport support (multiple windows), useful for desktop.
```

This means: Even with the docking branch, WebGPU renderer callbacks for viewport window rendering are NOT implemented.

## What Would Be Required

### Option A: Switch to Docking Branch (Partial Solution)
1. Switch ImGui submodule to `docking` branch
2. SDL3 viewport support works out of the box
3. **BUT**: Need to implement WebGPU renderer callbacks for viewports:
   - `Renderer_CreateWindow` - Create WGPUSurface for new viewport window
   - `Renderer_DestroyWindow` - Clean up surface
   - `Renderer_RenderWindow` - Render to viewport's surface

### Option B: Full Implementation (Significant Work)
If staying on master branch:
1. Implement all SDL3 platform callbacks manually (~500 lines)
2. Implement WebGPU renderer callbacks (~200 lines)
3. Integrate with mgfx Context/Window system

## Architecture for Viewport Support

```
ImGui creates viewport → Platform callback creates SDL_Window
                       → Renderer callback creates WGPUSurface
                       → mgfx needs to track these "ImGui-owned" windows

Frame render:
  For each viewport:
    → Get viewport's SDL_Window
    → Get viewport's WGPUSurface
    → Render ImGui draw data to that surface
    → Present
```

## Key Questions

1. **Which approach?** Switch to docking branch or implement on master?
2. **Integration with mgfx**: Should ImGui-created viewport windows be tracked as mgfx::Window objects, or kept separate?
3. **Scope**: Full viewport support, or just enable docking within a single window first?

## Recommendation

**Simplest path forward:**
1. Switch to docking branch
2. Enable docking-only first (no viewports) - this works immediately:
   ```cpp
   io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
   // Don't enable ViewportsEnable yet
   ```
3. Implement WebGPU viewport renderer callbacks later if needed

**Docking without viewports** gives you:
- Dock ImGui windows together
- Create tab bars
- Split panels
- All within a single OS window

This is often sufficient and much simpler than full multi-viewport support.
