#include "mgfx_dialogs.h"

#import <Cocoa/Cocoa.h>
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

//------------------------------------------------------------------------------
// Objective-C Delegate Classes (must be in global scope)
//------------------------------------------------------------------------------

@interface MGFXColorPanelDelegate : NSObject
@property (nonatomic) mgfx::dialogs::ColorPickerCallback callback;
@property (nonatomic, assign) mgfx::dialogs::Color* colorPtr;
@end

@implementation MGFXColorPanelDelegate

- (void)colorDidChange:(id)sender {
    NSColorPanel* panel = (NSColorPanel*)sender;
    NSColor* color = [[panel color] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];

    if (color && _colorPtr) {
        _colorPtr->r = static_cast<uint8_t>([color redComponent] * 255.0);
        _colorPtr->g = static_cast<uint8_t>([color greenComponent] * 255.0);
        _colorPtr->b = static_cast<uint8_t>([color blueComponent] * 255.0);
        _colorPtr->a = static_cast<uint8_t>([color alphaComponent] * 255.0);

        if (_callback) {
            _callback(*_colorPtr);
        }
    }
}

@end

//------------------------------------------------------------------------------
// C++ Implementation
//------------------------------------------------------------------------------

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        NSString* str = [pb stringForType:NSPasteboardTypeString];

        if (!str) {
            return std::nullopt;
        }

        return std::string([str UTF8String]);
    }
}

bool setClipboardText(std::string_view text) {
    @autoreleasepool {
        NSString* nsText = [[NSString alloc] initWithBytes:text.data()
                                                    length:text.size()
                                                  encoding:NSUTF8StringEncoding];
        if (!nsText) return false;

        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        BOOL success = [pb setString:nsText forType:NSPasteboardTypeString];

        return success == YES;
    }
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        [pb clearContents];

        NSString* nsPath = [NSString stringWithUTF8String:path.c_str()];
        NSURL* fileURL = [NSURL fileURLWithPath:nsPath];

        BOOL success = [pb writeObjects:@[fileURL]];
        return success == YES;
    }
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    @autoreleasepool {
        NSString* nsURL = [[NSString alloc] initWithBytes:url.data()
                                                   length:url.size()
                                                 encoding:NSUTF8StringEncoding];
        if (!nsURL) return false;

        NSURL* pNSURL = nullptr;

        if ([nsURL hasPrefix:@"http://"] || [nsURL hasPrefix:@"https://"]) {
            pNSURL = [NSURL URLWithString:nsURL];
        } else {
            pNSURL = [NSURL fileURLWithPath:nsURL];
        }

        if (!pNSURL) return false;

        return [[NSWorkspace sharedWorkspace] openURL:pNSURL] == YES;
    }
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* window = nullptr;
    MGFXColorPanelDelegate* colorDelegate = nil;

    explicit Impl(void* w) : window(w) {}

    ~Impl() {
        if (colorDelegate) {
            colorDelegate = nil;
        }
    }

    NSWindow* getNSWindow() {
        if (!window) return nil;

        if ([(__bridge id)window isKindOfClass:[NSView class]]) {
            return [(__bridge NSView*)window window];
        }

        if ([(__bridge id)window isKindOfClass:[NSWindow class]]) {
            return (__bridge NSWindow*)window;
        }

        return nil;
    }
};

DialogContext::DialogContext(void* nativeWindow)
    : pImpl(std::make_unique<Impl>(nativeWindow)) {}

DialogContext::~DialogContext() = default;

DialogContext::DialogContext(DialogContext&&) noexcept = default;
DialogContext& DialogContext::operator=(DialogContext&&) noexcept = default;

//------------------------------------------------------------------------------
// Message Box
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    @autoreleasepool {
        NSString* nsMessage = [[NSString alloc] initWithBytes:message.data()
                                                       length:message.size()
                                                     encoding:NSUTF8StringEncoding];
        NSString* nsTitle = [[NSString alloc] initWithBytes:title.data()
                                                     length:title.size()
                                                   encoding:NSUTF8StringEncoding];

        NSAlert* alert = [[NSAlert alloc] init];
        [alert setMessageText:nsTitle ?: @""];
        [alert setInformativeText:nsMessage ?: @""];

        switch (type) {
            case MessageBoxType::OK:
                [alert addButtonWithTitle:@"OK"];
                break;
            case MessageBoxType::OKCancel:
                [alert addButtonWithTitle:@"OK"];
                [alert addButtonWithTitle:@"Cancel"];
                break;
            case MessageBoxType::YesNo:
                [alert addButtonWithTitle:@"Yes"];
                [alert addButtonWithTitle:@"No"];
                break;
            case MessageBoxType::RetryCancel:
                [alert addButtonWithTitle:@"Retry"];
                [alert addButtonWithTitle:@"Cancel"];
                break;
            case MessageBoxType::YesNoCancel:
                [alert addButtonWithTitle:@"Yes"];
                [alert addButtonWithTitle:@"No"];
                [alert addButtonWithTitle:@"Cancel"];
                break;
        }

        NSModalResponse response = [alert runModal];

        MessageBoxResult result = MessageBoxResult::Cancel;

        switch (type) {
            case MessageBoxType::OK:
                result = MessageBoxResult::OK;
                break;
            case MessageBoxType::OKCancel:
                result = (response == NSAlertFirstButtonReturn) ? MessageBoxResult::OK : MessageBoxResult::Cancel;
                break;
            case MessageBoxType::YesNo:
                result = (response == NSAlertFirstButtonReturn) ? MessageBoxResult::Yes : MessageBoxResult::No;
                break;
            case MessageBoxType::RetryCancel:
                result = (response == NSAlertFirstButtonReturn) ? MessageBoxResult::Retry : MessageBoxResult::Cancel;
                break;
            case MessageBoxType::YesNoCancel:
                if (response == NSAlertFirstButtonReturn) result = MessageBoxResult::Yes;
                else if (response == NSAlertSecondButtonReturn) result = MessageBoxResult::No;
                else result = MessageBoxResult::Cancel;
                break;
        }

        if (callback) {
            callback(result);
        }

        return result;
    }
}

//------------------------------------------------------------------------------
// File Dialogs Helper - Use modern UTType API
//------------------------------------------------------------------------------

static NSArray<UTType*>* parseExtensionsToUTTypes(std::string_view extensions) API_AVAILABLE(macos(11.0)) {
    if (extensions.empty()) return nil;

    NSMutableArray<UTType*>* types = [NSMutableArray array];
    std::string ext(extensions);
    size_t start = 0;
    size_t pos;

    while ((pos = ext.find(';', start)) != std::string::npos) {
        NSString* extStr = [NSString stringWithUTF8String:ext.substr(start, pos - start).c_str()];
        UTType* type = [UTType typeWithFilenameExtension:extStr];
        if (type) [types addObject:type];
        start = pos + 1;
    }

    if (start < ext.size()) {
        NSString* extStr = [NSString stringWithUTF8String:ext.substr(start).c_str()];
        UTType* type = [UTType typeWithFilenameExtension:extStr];
        if (type) [types addObject:type];
    }

    return types.count > 0 ? types : nil;
}

//------------------------------------------------------------------------------
// Single File Dialog
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    @autoreleasepool {
        NSString* defaultDir = nil;
        NSString* defaultName = nil;

        if (!defaultPath.empty()) {
            NSString* path = [NSString stringWithUTF8String:defaultPath.c_str()];
            if (std::filesystem::is_directory(defaultPath)) {
                defaultDir = path;
            } else {
                defaultDir = [path stringByDeletingLastPathComponent];
                defaultName = [path lastPathComponent];
            }
        }

        if (mode == FileDialogMode::Save) {
            NSSavePanel* panel = [NSSavePanel savePanel];

            if (@available(macOS 11.0, *)) {
                NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
                if (types) [panel setAllowedContentTypes:types];
            }
            if (defaultDir) [panel setDirectoryURL:[NSURL fileURLWithPath:defaultDir]];
            if (defaultName) [panel setNameFieldStringValue:defaultName];
            [panel setAllowsOtherFileTypes:NO];
            [panel setFloatingPanel:YES];

            if (callback) {
                NSWindow* parentWindow = pImpl->getNSWindow();
                if (parentWindow) {
                    [panel beginSheetModalForWindow:parentWindow completionHandler:^(NSModalResponse response) {
                        if (response == NSModalResponseOK) {
                            std::filesystem::path resultPath([[panel URL] fileSystemRepresentation]);
                            callback(resultPath);
                        } else {
                            callback({});
                        }
                    }];
                    return std::nullopt;
                }
            }

            NSModalResponse response = [panel runModal];
            if (response == NSModalResponseOK) {
                return std::filesystem::path([[panel URL] fileSystemRepresentation]);
            }
            return std::nullopt;
        }
        else {
            NSOpenPanel* panel = [NSOpenPanel openPanel];

            if (@available(macOS 11.0, *)) {
                NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
                if (types) [panel setAllowedContentTypes:types];
            }
            if (defaultDir) [panel setDirectoryURL:[NSURL fileURLWithPath:defaultDir]];
            [panel setCanChooseFiles:YES];
            [panel setCanChooseDirectories:NO];
            [panel setAllowsMultipleSelection:NO];
            [panel setResolvesAliases:YES];
            [panel setFloatingPanel:YES];

            if (callback) {
                NSWindow* parentWindow = pImpl->getNSWindow();
                if (parentWindow) {
                    [panel beginSheetModalForWindow:parentWindow completionHandler:^(NSModalResponse response) {
                        if (response == NSModalResponseOK && [[panel URLs] count] > 0) {
                            NSURL* url = [[panel URLs] objectAtIndex:0];
                            std::filesystem::path resultPath([url fileSystemRepresentation]);
                            callback(resultPath);
                        } else {
                            callback({});
                        }
                    }];
                    return std::nullopt;
                }
            }

            NSModalResponse response = [panel runModal];
            if (response == NSModalResponseOK && [[panel URLs] count] > 0) {
                NSURL* url = [[panel URLs] objectAtIndex:0];
                return std::filesystem::path([url fileSystemRepresentation]);
            }
            return std::nullopt;
        }
    }
}

//------------------------------------------------------------------------------
// Multiple Files Dialog
//------------------------------------------------------------------------------

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    @autoreleasepool {
        NSString* defaultDir = nil;

        if (!defaultPath.empty()) {
            defaultDir = [NSString stringWithUTF8String:defaultPath.c_str()];
        }

        NSOpenPanel* panel = [NSOpenPanel openPanel];

        if (@available(macOS 11.0, *)) {
            NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
            if (types) [panel setAllowedContentTypes:types];
        }
        if (defaultDir) [panel setDirectoryURL:[NSURL fileURLWithPath:defaultDir]];
        [panel setCanChooseFiles:YES];
        [panel setCanChooseDirectories:NO];
        [panel setAllowsMultipleSelection:YES];
        [panel setResolvesAliases:YES];
        [panel setFloatingPanel:YES];

        auto extractPaths = [](NSOpenPanel* p) -> std::vector<std::filesystem::path> {
            std::vector<std::filesystem::path> paths;
            NSArray* urls = [p URLs];
            for (NSURL* url in urls) {
                paths.emplace_back([url fileSystemRepresentation]);
            }
            return paths;
        };

        if (callback) {
            NSWindow* parentWindow = pImpl->getNSWindow();
            if (parentWindow) {
                [panel beginSheetModalForWindow:parentWindow completionHandler:^(NSModalResponse response) {
                    if (response == NSModalResponseOK) {
                        callback(extractPaths(panel));
                    } else {
                        callback({});
                    }
                }];
                return {};
            }
        }

        NSModalResponse response = [panel runModal];
        if (response == NSModalResponseOK) {
            return extractPaths(panel);
        }
        return {};
    }
}

//------------------------------------------------------------------------------
// Directory Dialog
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    @autoreleasepool {
        NSString* defaultDir = nil;

        if (!defaultPath.empty()) {
            defaultDir = [NSString stringWithUTF8String:defaultPath.c_str()];
        }

        NSOpenPanel* panel = [NSOpenPanel openPanel];

        [panel setTitle:@"Choose a Directory"];
        [panel setCanChooseFiles:NO];
        [panel setCanChooseDirectories:YES];
        [panel setResolvesAliases:YES];
        [panel setCanCreateDirectories:YES];
        [panel setFloatingPanel:YES];
        if (defaultDir) [panel setDirectoryURL:[NSURL fileURLWithPath:defaultDir]];

        if (callback) {
            NSWindow* parentWindow = pImpl->getNSWindow();
            if (parentWindow) {
                [panel beginSheetModalForWindow:parentWindow completionHandler:^(NSModalResponse response) {
                    if (response == NSModalResponseOK && [[panel URLs] count] > 0) {
                        NSURL* url = [[panel URLs] objectAtIndex:0];
                        std::filesystem::path resultPath([url fileSystemRepresentation]);
                        callback(resultPath);
                    } else {
                        callback({});
                    }
                }];
                return std::nullopt;
            }
        }

        NSModalResponse response = [panel runModal];
        if (response == NSModalResponseOK && [[panel URLs] count] > 0) {
            NSURL* url = [[panel URLs] objectAtIndex:0];
            return std::filesystem::path([url fileSystemRepresentation]);
        }
        return std::nullopt;
    }
}

//------------------------------------------------------------------------------
// Color Picker
//------------------------------------------------------------------------------

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    (void)title;  // macOS color panel doesn't support custom title

    @autoreleasepool {
        NSColorPanel* panel = [NSColorPanel sharedColorPanel];

        NSColor* nsColor = [NSColor colorWithRed:color.r / 255.0
                                           green:color.g / 255.0
                                            blue:color.b / 255.0
                                           alpha:color.a / 255.0];
        [panel setColor:nsColor];
        [panel setShowsAlpha:YES];

        if (callback) {
            if (!pImpl->colorDelegate) {
                pImpl->colorDelegate = [[MGFXColorPanelDelegate alloc] init];
            }
            pImpl->colorDelegate.callback = callback;
            pImpl->colorDelegate.colorPtr = &color;

            [panel setTarget:pImpl->colorDelegate];
            [panel setAction:@selector(colorDidChange:)];
            [panel setContinuous:YES];
        }

        [panel orderFront:nil];

        return false;  // macOS color panel is non-modal
    }
}

void DialogContext::closeColorPicker() {
    @autoreleasepool {
        NSColorPanel* panel = [NSColorPanel sharedColorPanel];
        [panel orderOut:nil];

        if (pImpl->colorDelegate) {
            pImpl->colorDelegate.callback = nullptr;
            pImpl->colorDelegate.colorPtr = nullptr;
        }
    }
}

//------------------------------------------------------------------------------
// Drag & Drop
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    @autoreleasepool {
        if (!pImpl->window) return false;

        NSView* view = nil;
        if ([(__bridge id)pImpl->window isKindOfClass:[NSView class]]) {
            view = (__bridge NSView*)pImpl->window;
        } else {
            return false;
        }

        NSString* nsPath = [NSString stringWithUTF8String:path.c_str()];
        NSURL* fileURL = [NSURL fileURLWithPath:nsPath];

        NSPasteboardItem* pasteboardItem = [[NSPasteboardItem alloc] init];
        [pasteboardItem setString:fileURL.absoluteString forType:NSPasteboardTypeFileURL];

        NSDraggingItem* draggingItem = [[NSDraggingItem alloc] initWithPasteboardWriter:pasteboardItem];

        NSRect draggingFrame = NSMakeRect(iconBounds.x, iconBounds.y, iconBounds.width, iconBounds.height);
        NSImage* iconImage = [[NSWorkspace sharedWorkspace] iconForFile:fileURL.path];
        [iconImage setSize:NSMakeSize(64, 64)];
        [draggingItem setDraggingFrame:draggingFrame contents:iconImage];

        NSEvent* currentEvent = [NSApp currentEvent];
        if (!currentEvent) return false;

        [view beginDraggingSessionWithItems:@[draggingItem]
                                      event:currentEvent
                                     source:(id<NSDraggingSource>)view];

        return true;
    }
}

} // namespace mgfx::dialogs
