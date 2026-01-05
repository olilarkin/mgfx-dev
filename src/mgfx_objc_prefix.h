// MGFX Objective-C Namespace Swizzling
//
// This header provides class name prefixing for Objective-C classes to avoid
// symbol collisions when multiple plugins are loaded in the same host process.
//
// Audio plugin hosts (DAWs) load multiple plugins into the same address space.
// Since Objective-C uses a flat namespace, two plugins defining the same class
// name will conflict. This header allows each plugin to use a unique prefix.
//
// Usage:
//   1. Set MGFX_OBJC_PREFIX in CMake: -DMGFX_OBJC_PREFIX=MyPlugin
//   2. All MGFX Objective-C classes will be renamed, e.g.:
//      MGFXColorPanelDelegate -> MyPluginMGFXColorPanelDelegate
//
// For SDL3:
//   SDL3 has its own symbol renaming mechanism. When building SDL3 statically
//   for plugins, set SDL_VENDOR_INFO to your plugin name in CMake:
//   -DSDL_VENDOR_INFO=MyPlugin
//
// Note: This header must be included BEFORE any Objective-C class definitions.

#pragma once

// The MGFX_OBJC_PREFIX macro is defined via CMake compile definitions
// Default is empty (no prefix) for standalone applications

#ifndef MGFX_OBJC_PREFIX
#define MGFX_OBJC_PREFIX
#endif

// Helper macro to concatenate tokens
#define MGFX_OBJC_CONCAT_IMPL(a, b) a##b
#define MGFX_OBJC_CONCAT(a, b) MGFX_OBJC_CONCAT_IMPL(a, b)

// Apply prefix to class name (only if prefix is non-empty)
#define MGFX_OBJC_CLASS(name) MGFX_OBJC_CONCAT(MGFX_OBJC_PREFIX, name)

//------------------------------------------------------------------------------
// MGFX Objective-C Class Definitions
//------------------------------------------------------------------------------
// All Objective-C classes defined by MGFX are listed here for prefixing.
// When adding new Objective-C classes, add them to this list.

// macOS Dialog Classes (mgfx_dialogs_mac.mm)
#define MGFXColorPanelDelegate  MGFX_OBJC_CLASS(MGFXColorPanelDelegate)
#define MGFXMenuTarget          MGFX_OBJC_CLASS(MGFXMenuTarget)

// iOS Dialog Classes (mgfx_dialogs_ios.mm)
#define MGFXDocumentPickerDelegate  MGFX_OBJC_CLASS(MGFXDocumentPickerDelegate)
#define MGFXAlertHandler            MGFX_OBJC_CLASS(MGFXAlertHandler)
#define MGFXColorPickerDelegate     MGFX_OBJC_CLASS(MGFXColorPickerDelegate)

//------------------------------------------------------------------------------
// SDL3 Namespace Considerations
//------------------------------------------------------------------------------
// SDL3 defines many Objective-C classes for macOS/iOS integration (e.g.,
// SDL_CocoaWindow, SDL_CocoaView, SDL_uikitview, etc.). When linking SDL3
// statically into multiple plugins, these classes can also conflict.
//
// SDL3 Objective-C classes include (macOS):
//   - SDL_CocoaWindow, SDL_CocoaWindowListener
//   - SDL_CocoaView, SDL_CocoaMetalView
//   - SDL_CocoaVideoData, SDL_CocoaWindowData
//   And many more...
//
// Options for handling SDL3 symbol conflicts:
//
// 1. Use SDL3 as a shared library (default for non-plugin builds)
//    - Each plugin loads its own copy of SDL3.dylib
//    - No symbol conflicts as they're in separate address spaces
//
// 2. Build SDL3 with custom prefixes (requires SDL3 source modification)
//    - Fork SDL3 and add a macro-based rename system similar to this header
//    - This is a significant undertaking but provides a complete solution
//
// 3. Use Objective-C runtime method swizzling at load time
//    - Complex and fragile, not recommended for production
//
// 4. Accept shared SDL3 instance between plugins
//    - If all plugins use the same SDL3 version, they can share the singleton
//    - This works if the plugins don't conflict in their SDL3 usage
//
// For MGFX plugin builds, we recommend Option 1 (shared SDL3) unless you have
// specific requirements. The MGFX_OBJC_PREFIX handles MGFX's own classes,
// which is sufficient for most plugin scenarios since SDL3 is typically shared.
//
// Note: SDL3's SDL_FRAMEWORK_NAME option only affects the framework bundle name,
// not the internal Objective-C class names.
