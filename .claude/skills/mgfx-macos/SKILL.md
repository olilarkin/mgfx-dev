# mgfx-macos Skill

Use this skill when the user asks about macOS app bundles, Info.plist, camera/microphone permissions, or bundling apps for macOS.

## macOS App Bundles

Certain macOS features (camera, microphone, location) require applications to be proper `.app` bundles with an `Info.plist` file. Raw executables cannot request these permissions.

## When Bundling is Required

- Camera access (`MGFX_ENABLE_CAMERA=ON`)
- Microphone access
- Any privacy-sensitive API

## CMake Configuration

```cmake
if(APPLE AND MGFX_ENABLE_CAMERA)
    set_target_properties(my_app PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist
    )
endif()
```

## Required Info.plist Keys

### For Camera Access

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>${MACOSX_BUNDLE_EXECUTABLE_NAME}</string>
    <key>CFBundleIdentifier</key>
    <string>com.example.myapp</string>
    <key>CFBundleName</key>
    <string>${MACOSX_BUNDLE_BUNDLE_NAME}</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>NSCameraUsageDescription</key>
    <string>This app requires camera access to display video.</string>
    <key>NSCameraUseContinuityCameraDeviceType</key>
    <true/>
</dict>
</plist>
```

### For Microphone Access

```xml
<key>NSMicrophoneUsageDescription</key>
<string>This app requires microphone access for audio input.</string>
```

## Bundle Structure

A macOS app bundle has this structure:

```
MyApp.app/
├── Contents/
│   ├── Info.plist
│   ├── MacOS/
│   │   └── MyApp          # Executable
│   └── Resources/
│       ├── icon.icns      # App icon (optional)
│       └── assets/        # Resource files
```

## Running Bundled Apps

**From Finder** (required for first permission request):
```bash
open ./build/release/my_app.app
```

**From Terminal** (after permissions granted):
```bash
./build/release/my_app.app/Contents/MacOS/my_app
```

## MGFX Examples with Bundles

These examples are automatically built as bundles when `MGFX_ENABLE_CAMERA=ON`:
- `camera_demo.app` - Camera capture demo
- `js_canvas_demo.app` - JavaScript canvas with camera support

## Troubleshooting

### "Camera not working"
1. Ensure the app is a bundle (ends in `.app`)
2. Check Info.plist contains `NSCameraUsageDescription`
3. First launch must be from Finder (double-click or `open` command)
4. Check System Preferences > Privacy > Camera

### "Permission dialog doesn't appear"
- Raw executables (not bundles) cannot trigger permission dialogs
- Must launch via Finder or `open` command, not direct execution
- Reset permissions: `tccutil reset Camera com.example.myapp`

### "App shows as damaged"
- May need to clear quarantine: `xattr -cr MyApp.app`
- Or sign the app: `codesign --force --sign - MyApp.app`

## Code Signing (Optional)

For distribution outside the App Store:

```bash
# Ad-hoc signing (local use)
codesign --force --sign - MyApp.app

# Developer ID signing (distribution)
codesign --force --sign "Developer ID Application: Your Name" MyApp.app
```

## Checking Bundle Info

```bash
# View Info.plist
plutil -p MyApp.app/Contents/Info.plist

# Check code signature
codesign -dv MyApp.app

# List bundle contents
ls -la MyApp.app/Contents/
```

See [docs/MACOS_APP_BUNDLES.md](docs/MACOS_APP_BUNDLES.md) for complete documentation.
