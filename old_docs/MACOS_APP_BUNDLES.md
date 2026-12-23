# macOS App Bundles

This document explains how to create macOS App Bundles for MGFX applications, particularly when features like camera access require specific system permissions.

## Why App Bundles?

An app bundle groups an executable, privacy usage descriptions, resources
and shared libraries. MGFX builds `js_canvas_demo` as a bundle on macOS
when camera or LabSound support is enabled. The command-line tool uses
another arrangement. [Cli.cmake](../cmake/Cli.cmake) embeds the
[CLI property list](../tools/cli/Info.plist) in the executable's `__TEXT,__info_plist`
section at link time.

## Info.plist Requirements

For a bundle, place the property list at `YourApp.app/Contents/Info.plist`.
Include usage descriptions for the devices the application accesses.

### Minimal Info.plist

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>your_app_name</string>
    <key>CFBundleIdentifier</key>
    <string>com.yourcompany.your-app</string>
    <key>CFBundleName</key>
    <string>Your App Name</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleVersion</key>
    <string>1.0</string>
</dict>
</plist>
```

### Required Keys

| Key | Description | Example |
|-----|-------------|---------|
| `CFBundleExecutable` | Name of the executable file (without path) | `my_app` |
| `CFBundleIdentifier` | Unique reverse-DNS identifier | `com.company.app-name` |
| `CFBundleName` | Human-readable app name | `My Application` |
| `CFBundlePackageType` | Always `APPL` for applications | `APPL` |
| `CFBundleVersion` | Version string | `1.0` |

### Permission Keys

Add these keys to request specific system permissions:

| Key | Required For | Example Value |
|-----|--------------|---------------|
| `NSCameraUsageDescription` | Camera access | `This app requires camera access to display video.` |
| `NSMicrophoneUsageDescription` | Microphone access | `This app requires microphone access for audio input.` |
| `NSPhotoLibraryUsageDescription` | Photo library access | `This app requires access to save photos.` |
| `NSLocationWhenInUseUsageDescription` | Location services | `This app requires location for...` |

### Camera-Specific Keys

For camera access, include:

```xml
<key>NSCameraUsageDescription</key>
<string>This app requires camera access to display video from your camera.</string>
<key>NSCameraUseContinuityCameraDeviceType</key>
<true/>
```

The `NSCameraUseContinuityCameraDeviceType` key enables iPhone Continuity Camera support (using iPhone as a webcam).

### Optional Keys

| Key | Description | Example |
|-----|-------------|---------|
| `CFBundleIconFile` | Icon filename (in Resources folder) | `AppIcon` |
| `CFBundleShortVersionString` | Marketing version | `1.0.0` |
| `NSHighResolutionCapable` | Enable Retina support | `<true/>` |
| `LSMinimumSystemVersion` | Minimum macOS version | `10.15` |

## Complete Example

Here's the `Info.plist` used by `js_canvas_demo`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>js_canvas_demo</string>
    <key>CFBundleIdentifier</key>
    <string>com.mgfx.js-canvas-demo</string>
    <key>CFBundleName</key>
    <string>JS Canvas Demo</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleVersion</key>
    <string>1.0</string>
    <key>NSMicrophoneUsageDescription</key>
    <string>JavaScript sketches can use the microphone for audio analysis and recording.</string>
    <key>NSCameraUsageDescription</key>
    <string>This app requires camera access to display video from your camera in JavaScript scripts.</string>
    <key>NSCameraUseContinuityCameraDeviceType</key>
    <true/>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
</dict>
</plist>
```

## CMake Integration

To create an app bundle with CMake, use `set_target_properties` with `MACOSX_BUNDLE`:

```cmake
# Create app bundle
set_target_properties(my_app PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/path/to/Info.plist
)

# Copy shared libraries into bundle (if using dynamic linking)
add_custom_command(TARGET my_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:my_app>/../Frameworks
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3>
        $<TARGET_FILE_DIR:my_app>/../Frameworks/$<TARGET_FILE_NAME:SDL3::SDL3>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:mgfx>
        $<TARGET_FILE_DIR:my_app>/../Frameworks/$<TARGET_FILE_NAME:mgfx>
    COMMENT "Copying SDL3 and MGFX to the bundle"
)

# Set rpath so executable finds libraries in Frameworks/
set_target_properties(my_app PROPERTIES
    BUILD_RPATH "@executable_path/../Frameworks"
    INSTALL_RPATH "@executable_path/../Frameworks"
)

# Copy resources (optional)
add_custom_command(TARGET my_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/resources
        $<TARGET_FILE_DIR:my_app>/../Resources
    COMMENT "Copying resources to bundle"
)
```

### Bundle Structure

After building, the bundle structure looks like:

```
my_app.app/
├── Contents/
│   ├── Info.plist
│   ├── MacOS/
│   │   └── my_app          # Executable
│   ├── Frameworks/
│   │   ├── libSDL3.dylib   # Shared libraries
│   │   └── libmgfx.dylib
│   └── Resources/
│       ├── AppIcon.icns    # App icon
│       └── ...             # Other resources
```

### Conditional Bundling

To only create bundles when needed (e.g., for camera support):

```cmake
if(APPLE AND (MGFX_ENABLE_CAMERA OR MGFX_ENABLE_LABSOUND))
    set_target_properties(my_app PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist
    )
    # ... copy libraries, set rpath, etc.
else()
    # Non-bundle: just copy libraries next to executable
    target_copy_sdl3_binaries(my_app)
    target_copy_mgfx_binaries(my_app)
endif()
```

## First Launch Permissions

Test the same launch path your users will use. For a bundle, open the
`.app` in Finder or run `open my_app.app`. Trigger camera or microphone
access and check the usage description if a prompt appears. Previous
decisions can suppress a new prompt. Check Privacy & Security in System
Settings when testing a different launch path, such as a terminal.

### Resetting Permissions (for testing)

```bash
# Reset camera permission for an app
tccutil reset Camera com.yourcompany.your-app

# Reset all permissions for an app
tccutil reset All com.yourcompany.your-app
```

## Troubleshooting

### Permission Dialog Not Appearing

1. Check which app or terminal launched the process and its existing permissions.
2. Verify the usage keys in the bundle's `Contents/Info.plist` or the executable's embedded plist.
3. Check that the bundle identifier in code matches `CFBundleIdentifier`
4. Try resetting permissions with `tccutil`

### Camera Returns No Frames

1. Check `camera.permissionState()` - it may be `Denied`
2. Open System Settings > Privacy & Security > Camera
3. Ensure your app is listed and enabled
4. Try removing and re-adding the permission

### Library Not Found at Runtime

1. Verify libraries are in `Contents/Frameworks/`
2. Check rpath is set correctly: `otool -l my_app | grep -A2 LC_RPATH`
3. Ensure libraries were copied during build

## See Also

- [Apple: Information Property List](https://developer.apple.com/documentation/bundleresources/information_property_list)
- [Apple: Requesting Authorization for Media Capture](https://developer.apple.com/documentation/avfoundation/capture_setup/requesting_authorization_to_capture_and_save_media)
- [mgfx-camera skill](../.claude/skills/mgfx-camera/SKILL.md) for camera capture
- [MGFX camera API](../include/mgfx/mgfx_camera.h)
