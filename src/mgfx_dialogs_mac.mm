#include "mgfx_dialogs.h"
#include "mgfx_dialogs_sdl3.h"

#import <Cocoa/Cocoa.h>
#import <AppKit/AppKit.h>

#include <SDL3/SDL.h>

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
// Clipboard file path (platform-specific - SDL3 only handles text)
//------------------------------------------------------------------------------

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
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* nativeWindow = nullptr;  // NSView* or NSWindow*
    SDL_Window* sdlWindow = nullptr;
    MGFXColorPanelDelegate* colorDelegate = nil;

    explicit Impl(void* w) : nativeWindow(w) {
        // Try to get SDL_Window from properties if available
        if (w) {
            // The native window might be associated with an SDL window
            // We'll get it when needed via SDL_GetWindowFromID or similar
        }
    }

    ~Impl() {
        if (colorDelegate) {
            colorDelegate = nil;
        }
    }

    NSWindow* getNSWindow() {
        if (!nativeWindow) return nil;

        if ([(__bridge id)nativeWindow isKindOfClass:[NSView class]]) {
            return [(__bridge NSView*)nativeWindow window];
        }

        if ([(__bridge id)nativeWindow isKindOfClass:[NSWindow class]]) {
            return (__bridge NSWindow*)nativeWindow;
        }

        return nil;
    }

    NSView* getNSView() {
        if (!nativeWindow) return nil;

        if ([(__bridge id)nativeWindow isKindOfClass:[NSView class]]) {
            return (__bridge NSView*)nativeWindow;
        }

        if ([(__bridge id)nativeWindow isKindOfClass:[NSWindow class]]) {
            return [(__bridge NSWindow*)nativeWindow contentView];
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
// Message Box (SDL3)
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    return showMessageBoxSDL3(impl_->sdlWindow, message, title, type, callback);
}

//------------------------------------------------------------------------------
// File Dialogs (SDL3)
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    return promptForFileSDL3(impl_->sdlWindow, mode, extensions, defaultPath, callback);
}

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    return promptForFilesSDL3(impl_->sdlWindow, extensions, defaultPath, callback);
}

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    return promptForDirectorySDL3(impl_->sdlWindow, defaultPath, callback);
}

//------------------------------------------------------------------------------
// Color Picker (platform-specific - no SDL3 equivalent)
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
// Drag & Drop (platform-specific - SDL3 can receive but not initiate drags)
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    @autoreleasepool {
        NSView* view = impl_->getNSView();
        if (!view) return false;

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
// Popup Menu Implementation (platform-specific - no SDL3 equivalent)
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
        NSView* view = impl_->getNSView();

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
