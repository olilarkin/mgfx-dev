# macOS App Bundles

This document explains how to create macOS App Bundles for MGFX applications, particularly when features like camera access require specific system permissions.

## Why App Bundles?

On macOS, certain system features require applications to be distributed as `.app` bundles with an `Info.plist` file. Without a proper bundle:

- Camera permission dialogs won't appear
- Microphone access won't work
- Other privacy-sensitive APIs may fail silently

Raw executables cannot request these permissions - macOS requires the app to be bundled with metadata describing why it needs access.

## Info.plist Requirements

The `Info.plist` file is an XML property list that describes your application to macOS. It must be placed inside the bundle at `YourApp.app/Contents/Info.plist`.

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
    COMMENT "Copying shared libraries to bundle"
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
if(APPLE AND MGFX_ENABLE_CAMERA)
    set_target_properties(my_app PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist
    )
    # ... copy libraries, set rpath, etc.
else()
    # Non-bundle: just copy libraries next to executable
    target_copy_sdl3_binaries(my_app)
endif()
```

## First Launch Permissions

When your bundled app first requests a permission (like camera access):

1. **Launch from Finder**: Double-click the `.app` bundle in Finder
2. **Permission Dialog**: macOS shows the permission request with your `NSCameraUsageDescription` text
3. **User Grants/Denies**: The choice is remembered in System Preferences

If you launch from terminal (`./my_app.app/Contents/MacOS/my_app`), the permission dialog may not appear on first run. Always launch bundled apps from Finder initially.

### Resetting Permissions (for testing)

```bash
# Reset camera permission for an app
tccutil reset Camera com.yourcompany.your-app

# Reset all permissions for an app
tccutil reset All com.yourcompany.your-app
```

## Troubleshooting

### Permission Dialog Not Appearing

1. Ensure you're launching the `.app` bundle, not the raw executable
2. Verify `Info.plist` is at the correct path inside the bundle
3. Check that the bundle identifier in code matches `CFBundleIdentifier`
4. Try resetting permissions with `tccutil`

### Camera Returns No Frames

1. Check `camera.permissionState()` - it may be `Denied`
2. Open System Preferences > Privacy & Security > Camera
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
