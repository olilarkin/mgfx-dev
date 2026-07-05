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
    : impl_(std::make_unique<Impl>(nativeWindow)) {}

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

        // Map an NSAlert response to a MessageBoxResult for the given button set.
        auto mapResult = [](MessageBoxType t, NSModalResponse response) -> MessageBoxResult {
            switch (t) {
                case MessageBoxType::OK:          return MessageBoxResult::OK;
                case MessageBoxType::OKCancel:    return (response == NSAlertFirstButtonReturn) ? MessageBoxResult::OK : MessageBoxResult::Cancel;
                case MessageBoxType::YesNo:       return (response == NSAlertFirstButtonReturn) ? MessageBoxResult::Yes : MessageBoxResult::No;
                case MessageBoxType::RetryCancel: return (response == NSAlertFirstButtonReturn) ? MessageBoxResult::Retry : MessageBoxResult::Cancel;
                case MessageBoxType::YesNoCancel:
                    if (response == NSAlertFirstButtonReturn) return MessageBoxResult::Yes;
                    if (response == NSAlertSecondButtonReturn) return MessageBoxResult::No;
                    return MessageBoxResult::Cancel;
            }
            return MessageBoxResult::Cancel;
        };

        // Async (non-blocking) sheet when a callback + parent window are given —
        // mirrors the file dialogs. Essential for plugins: a modal runModal would
        // block the host's calling thread. Falls back to runModal otherwise.
        if (callback) {
            NSWindow* parentWindow = impl_->getNSWindow();
            if (parentWindow) {
                MessageBoxType t = type;
                [alert beginSheetModalForWindow:parentWindow completionHandler:^(NSModalResponse response) {
                    callback(mapResult(t, response));
                }];
                return MessageBoxResult::None;
            }
        }

        MessageBoxResult result = mapResult(type, [alert runModal]);
        if (callback) callback(result);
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
                NSWindow* parentWindow = impl_->getNSWindow();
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
                NSWindow* parentWindow = impl_->getNSWindow();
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
            NSWindow* parentWindow = impl_->getNSWindow();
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
            NSWindow* parentWindow = impl_->getNSWindow();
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
            if (!impl_->colorDelegate) {
                impl_->colorDelegate = [[MGFXColorPanelDelegate alloc] init];
            }
            impl_->colorDelegate.callback = callback;
            impl_->colorDelegate.colorPtr = &color;

            [panel setTarget:impl_->colorDelegate];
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

        if (impl_->colorDelegate) {
            impl_->colorDelegate.callback = nullptr;
            impl_->colorDelegate.colorPtr = nullptr;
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
        if (!impl_->window) return false;

        NSView* view = nil;
        if ([(__bridge id)impl_->window isKindOfClass:[NSView class]]) {
            view = (__bridge NSView*)impl_->window;
        } else {
            return false;
        }

        NSString* nsPath = [NSString stringWithUTF8String:path.c_str()];
        NSURL* fileURL = [NSURL fileURLWithPath:nsPath];

        NSPasteboardItem* pasteboardItem = [[NSPasteboardItem alloc] init];
        [pasteboardItem setString:fileURL.absoluteString forType:NSPasteboardTypeFileURL];

        NSDraggingItem* draggingItem = [[NSDraggingItem alloc] initWithPasteboardWriter:pasteboardItem];

        NSEvent* currentEvent = [NSApp currentEvent];
        if (!currentEvent) return false;

        // Anchor the drag image to the pointer. `setDraggingFrame:` takes the
        // frame in this view's AppKit coordinates (bottom-left origin), but a
        // caller's iconBounds are typically in its own canvas space (top-left
        // origin) — passing them verbatim pins the image to a window corner. So
        // position from the live event location (converted into the view) and use
        // iconBounds only for the image size. Matches the Windows/iOS impls,
        // which ignore iconBounds and drag at the cursor.
        CGFloat iw = iconBounds.width  > 0 ? iconBounds.width  : 64;
        CGFloat ih = iconBounds.height > 0 ? iconBounds.height : 64;
        NSPoint loc = [view convertPoint:currentEvent.locationInWindow fromView:nil];
        NSRect draggingFrame = NSMakeRect(loc.x - iw / 2, loc.y - ih / 2, iw, ih);

        NSImage* iconImage = [[NSWorkspace sharedWorkspace] iconForFile:fileURL.path];
        [iconImage setSize:NSMakeSize(iw, ih)];
        [draggingItem setDraggingFrame:draggingFrame contents:iconImage];

        [view beginDraggingSessionWithItems:@[draggingItem]
                                      event:currentEvent
                                     source:(id<NSDraggingSource>)view];

        return true;
    }
}

//------------------------------------------------------------------------------
// Text Input
//------------------------------------------------------------------------------

std::optional<std::string> DialogContext::promptForText(
    std::string_view title,
    std::string_view message,
    std::string_view defaultValue)
{
    @autoreleasepool {
        NSString* nsTitle = [[NSString alloc] initWithBytes:title.data()
                                                     length:title.size()
                                                   encoding:NSUTF8StringEncoding];
        NSString* nsMessage = [[NSString alloc] initWithBytes:message.data()
                                                       length:message.size()
                                                     encoding:NSUTF8StringEncoding];
        NSString* nsDefault = [[NSString alloc] initWithBytes:defaultValue.data()
                                                       length:defaultValue.size()
                                                     encoding:NSUTF8StringEncoding];

        NSAlert* alert = [[NSAlert alloc] init];
        [alert setMessageText:nsTitle ?: @""];
        [alert setInformativeText:nsMessage ?: @""];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];

        NSTextField* input = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
        [input setStringValue:nsDefault ?: @""];
        [alert setAccessoryView:input];
        [alert.window setInitialFirstResponder:input];

        NSModalResponse response = [alert runModal];

        if (response == NSAlertFirstButtonReturn) {
            return std::string([[input stringValue] UTF8String]);
        }
        return std::nullopt;
    }
}

} // namespace mgfx::dialogs (temporarily close for ObjC declarations)

//------------------------------------------------------------------------------
// Popup Menu Objective-C Helper (must be in global scope)
//------------------------------------------------------------------------------

@interface MGFXMenuTarget : NSObject
@property (nonatomic) mgfx::dialogs::PopupMenu* menu;
@property (nonatomic) int chosenIndex;
@property (nonatomic) int chosenTag;
@property (nonatomic) mgfx::dialogs::PopupMenu* chosenMenu;
@end

@implementation MGFXMenuTarget

- (instancetype)init {
    if (self = [super init]) {
        _menu = nullptr;
        _chosenIndex = -1;
        _chosenTag = -1;
        _chosenMenu = nullptr;
    }
    return self;
}

- (void)menuItemSelected:(NSMenuItem*)sender {
    // Extract info from representedObject (we store [menu pointer, index, tag])
    NSArray* info = [sender representedObject];
    if (info && [info count] >= 3) {
        NSValue* menuValue = [info objectAtIndex:0];
        _chosenMenu = static_cast<mgfx::dialogs::PopupMenu*>([menuValue pointerValue]);
        _chosenIndex = [[info objectAtIndex:1] intValue];
        _chosenTag = [[info objectAtIndex:2] intValue];
    }
}

@end

//------------------------------------------------------------------------------
// Resume C++ namespace for popup menu implementation
//------------------------------------------------------------------------------

namespace mgfx::dialogs {

static NSString* formatItemText(const MenuItem& item, int index, MenuPrefix prefix) {
    NSString* text = [NSString stringWithUTF8String:item.text.c_str()];

    if (prefix == MenuPrefix::None || item.isSeparator() || item.isTitle()) {
        return text;
    }

    int num = index + 1;
    NSString* prefixStr = nil;

    switch (prefix) {
        case MenuPrefix::Numbers:
            prefixStr = [NSString stringWithFormat:@"%d ", num];
            break;
        case MenuPrefix::ZeroPad1:
            prefixStr = [NSString stringWithFormat:@"%02d ", num];
            break;
        case MenuPrefix::ZeroPad2:
            prefixStr = [NSString stringWithFormat:@"%03d ", num];
            break;
        default:
            return text;
    }

    return [prefixStr stringByAppendingString:text];
}

static NSMenu* buildNSMenu(PopupMenu& menu, MGFXMenuTarget* target) {
    NSMenu* nsMenu = [[NSMenu alloc] initWithTitle:[NSString stringWithUTF8String:menu.title().c_str()]];
    [nsMenu setAutoenablesItems:NO];

    int index = 0;
    for (auto& item : menu.items()) {
        if (item.isSeparator()) {
            [nsMenu addItem:[NSMenuItem separatorItem]];
        } else {
            NSString* title = formatItemText(item, index, menu.prefix());
            NSMenuItem* nsItem = [[NSMenuItem alloc] initWithTitle:title
                                                            action:@selector(menuItemSelected:)
                                                     keyEquivalent:@""];
            [nsItem setTarget:target];

            // Store menu pointer, index, and tag for retrieval
            [nsItem setRepresentedObject:@[
                [NSValue valueWithPointer:&menu],
                @(index),
                @(item.tag)
            ]];

            [nsItem setEnabled:!item.isDisabled() && !item.isTitle()];

            if (item.isChecked()) {
                [nsItem setState:NSControlStateValueOn];
            }

            if (item.isTitle()) {
                // Make titles visually distinct (indented, not selectable)
                [nsItem setEnabled:NO];
            }

            if (item.hasSubmenu()) {
                // Recursive submenu
                [nsItem setAction:nil];  // Submenus don't have actions
                NSMenu* subNsMenu = buildNSMenu(*item.submenu, target);
                [nsMenu setSubmenu:subNsMenu forItem:nsItem];
            }

            // Icon support (macOS 11+)
            if (!item.iconPath.empty()) {
                NSString* iconPathStr = [NSString stringWithUTF8String:item.iconPath.c_str()];
                NSImage* icon = [[NSImage alloc] initWithContentsOfFile:iconPathStr];
                if (icon) {
                    [icon setSize:NSMakeSize(16, 16)];
                    [nsItem setImage:icon];
                }
            }

            [nsMenu addItem:nsItem];
        }
        ++index;
    }

    return nsMenu;
}

//------------------------------------------------------------------------------
// Popup Menu Implementation
//------------------------------------------------------------------------------

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    @autoreleasepool {
        MGFXMenuTarget* target = [[MGFXMenuTarget alloc] init];
        target.menu = &menu;

        NSMenu* nsMenu = buildNSMenu(menu, target);

        // Get the view for positioning
        NSView* view = nil;
        if (impl_->window) {
            if ([(__bridge id)impl_->window isKindOfClass:[NSView class]]) {
                view = (__bridge NSView*)impl_->window;
            } else if ([(__bridge id)impl_->window isKindOfClass:[NSWindow class]]) {
                view = [(__bridge NSWindow*)impl_->window contentView];
            }
        }

        // Pop up the menu
        if (view) {
            // Coordinates are view-relative with top-left origin (SDL/ImGui convention)
            // macOS uses bottom-left origin, so flip Y
            NSRect bounds = [view bounds];
            NSPoint viewPoint = NSMakePoint(x, bounds.size.height - y);
            [nsMenu popUpMenuPositioningItem:nil atLocation:viewPoint inView:view];
        } else {
            // No view, use screen location
            NSPoint screenPoint = NSMakePoint(x, y);
            [nsMenu popUpMenuPositioningItem:nil atLocation:screenPoint inView:nil];
        }

        // Build result
        MenuSelection result;
        result.index = target.chosenIndex;
        result.tag = target.chosenTag;
        result.menu = target.chosenMenu;

        // Update the menu's chosen index
        if (result.hasSelection() && result.menu) {
            result.menu->setChosenItemIdx(result.index);
        }

        if (callback) {
            callback(result);
        }

        return result;
    }
}

MenuSelection DialogContext::showPopupMenuAnchored(
    PopupMenu& menu,
    const Rect& anchor,
    bool preferBelow,
    PopupMenuCallback callback)
{
    // Position at bottom-left or top-left of anchor based on preference
    // In top-left origin coordinate system (SDL/ImGui):
    // - preferBelow: position at (x, y + height) - below the anchor
    // - preferAbove: position at (x, y) - at the top of anchor
    float x = anchor.x;
    float y = preferBelow ? (anchor.y + anchor.height) : anchor.y;

    return showPopupMenu(menu, x, y, callback);
}

} // namespace mgfx::dialogs
