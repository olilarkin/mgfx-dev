#include "mgfx_dialogs.h"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

// Forward declarations for callback types
using FileDialogCallback = mgfx::dialogs::FileDialogCallback;
using MultiFileDialogCallback = mgfx::dialogs::MultiFileDialogCallback;
using MessageBoxCallback = mgfx::dialogs::MessageBoxCallback;
using ColorPickerCallback = mgfx::dialogs::ColorPickerCallback;
using Color = mgfx::dialogs::Color;

//------------------------------------------------------------------------------
// Document Picker Delegate - must be at global scope
//------------------------------------------------------------------------------

@interface MGFXDocumentPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, copy) void (^singleCallback)(std::optional<std::filesystem::path>);
@property (nonatomic, copy) void (^multiCallback)(std::vector<std::filesystem::path>);
@end

@implementation MGFXDocumentPickerDelegate

- (void)documentPicker:(UIDocumentPickerViewController*)controller
    didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {

    if (_multiCallback) {
        std::vector<std::filesystem::path> paths;
        for (NSURL* url in urls) {
            paths.emplace_back([[url path] UTF8String]);
        }
        _multiCallback(paths);
    } else if (_singleCallback && urls.count > 0) {
        std::filesystem::path path([[urls[0] path] UTF8String]);
        _singleCallback(path);
    }
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    if (_multiCallback) {
        _multiCallback({});
    } else if (_singleCallback) {
        _singleCallback(std::nullopt);
    }
}

@end

//------------------------------------------------------------------------------
// Alert Controller Result Handler - must be at global scope
//------------------------------------------------------------------------------

@interface MGFXAlertHandler : NSObject
@property (nonatomic, copy) void (^callback)(mgfx::dialogs::MessageBoxResult);
@end

@implementation MGFXAlertHandler

- (void)handleAlertAction:(UIAlertAction*)action withResult:(mgfx::dialogs::MessageBoxResult)result {
    if (_callback) {
        _callback(result);
    }
}

@end

//------------------------------------------------------------------------------
// Color Picker Delegate - must be at global scope
//------------------------------------------------------------------------------

API_AVAILABLE(ios(14.0))
@interface MGFXColorPickerDelegate : NSObject <UIColorPickerViewControllerDelegate>
@property (nonatomic, assign) Color* colorPtr;
@property (nonatomic, copy) void (^callback)(Color);
@end

@implementation MGFXColorPickerDelegate

- (void)colorPickerViewControllerDidSelectColor:(UIColorPickerViewController*)viewController {
    if (_colorPtr) {
        UIColor* color = viewController.selectedColor;
        CGFloat r, g, b, a;
        [color getRed:&r green:&g blue:&b alpha:&a];

        _colorPtr->r = static_cast<uint8_t>(r * 255.0);
        _colorPtr->g = static_cast<uint8_t>(g * 255.0);
        _colorPtr->b = static_cast<uint8_t>(b * 255.0);
        _colorPtr->a = static_cast<uint8_t>(a * 255.0);

        if (_callback) {
            _callback(*_colorPtr);
        }
    }
}

- (void)colorPickerViewControllerDidFinish:(UIColorPickerViewController*)viewController {
    // Final color selection
}

@end

//------------------------------------------------------------------------------
// C++ implementation namespace
//------------------------------------------------------------------------------

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations - Not supported on iOS
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    // iOS clipboard access is restricted in most contexts
    return std::nullopt;
}

bool setClipboardText(std::string_view text) {
    // iOS clipboard access is restricted in most contexts
    (void)text;
    return false;
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    (void)path;
    return false;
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

        NSURL* pNSURL = nil;

        if ([nsURL hasPrefix:@"http://"] || [nsURL hasPrefix:@"https://"]) {
            pNSURL = [NSURL URLWithString:nsURL];
        } else {
            pNSURL = [NSURL fileURLWithPath:nsURL];
        }

        // ARC handles memory management - no release needed

        if (!pNSURL) return false;

        // Use UIApplication to open URL
        UIApplication* app = [UIApplication sharedApplication];
        if ([app canOpenURL:pNSURL]) {
            [app openURL:pNSURL options:@{} completionHandler:nil];
            return true;
        }

        return false;
    }
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    UIView* view = nil;
    MGFXDocumentPickerDelegate* docPickerDelegate = nil;
    MGFXAlertHandler* alertHandler = nil;
    id colorPickerDelegate = nil;  // MGFXColorPickerDelegate, but API_AVAILABLE

    explicit Impl(void* v) : view((__bridge UIView*)v) {}

    // ARC handles deallocation - no manual release needed
    ~Impl() = default;

    UIViewController* getViewController() {
        if (!view) return nil;

        UIResponder* responder = view;
        while (responder) {
            if ([responder isKindOfClass:[UIViewController class]]) {
                return (UIViewController*)responder;
            }
            responder = [responder nextResponder];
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
// Message Box (iOS - always async)
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    @autoreleasepool {
        UIViewController* vc = impl_->getViewController();
        if (!vc) return MessageBoxResult::Cancel;

        NSString* nsMessage = [[NSString alloc] initWithBytes:message.data()
                                                       length:message.size()
                                                     encoding:NSUTF8StringEncoding];
        NSString* nsTitle = [[NSString alloc] initWithBytes:title.data()
                                                     length:title.size()
                                                   encoding:NSUTF8StringEncoding];

        UIAlertController* alert = [UIAlertController
            alertControllerWithTitle:nsTitle
            message:nsMessage
            preferredStyle:UIAlertControllerStyleAlert];

        // Store callback
        if (!impl_->alertHandler) {
            impl_->alertHandler = [[MGFXAlertHandler alloc] init];
        }
        impl_->alertHandler.callback = ^(MessageBoxResult r) {
            if (callback) callback(r);
        };

        auto addAction = [alert, callback](NSString* actionTitle, MessageBoxResult result) {
            UIAlertAction* action = [UIAlertAction
                actionWithTitle:actionTitle
                style:UIAlertActionStyleDefault
                handler:^(UIAlertAction* action) {
                    if (callback) callback(result);
                }];
            [alert addAction:action];
        };

        switch (type) {
            case MessageBoxType::OK:
                addAction(@"OK", MessageBoxResult::OK);
                break;
            case MessageBoxType::OKCancel:
                addAction(@"OK", MessageBoxResult::OK);
                addAction(@"Cancel", MessageBoxResult::Cancel);
                break;
            case MessageBoxType::YesNo:
                addAction(@"Yes", MessageBoxResult::Yes);
                addAction(@"No", MessageBoxResult::No);
                break;
            case MessageBoxType::RetryCancel:
                addAction(@"Retry", MessageBoxResult::Retry);
                addAction(@"Cancel", MessageBoxResult::Cancel);
                break;
            case MessageBoxType::YesNoCancel:
                addAction(@"Yes", MessageBoxResult::Yes);
                addAction(@"No", MessageBoxResult::No);
                addAction(@"Cancel", MessageBoxResult::Cancel);
                break;
        }

        [vc presentViewController:alert animated:YES completion:nil];

        // ARC handles memory management - no release needed

        return MessageBoxResult::None;  // Async
    }
}

//------------------------------------------------------------------------------
// File Dialogs Helper
//------------------------------------------------------------------------------

static NSArray<UTType*>* parseExtensionsToUTTypes(std::string_view extensions) API_AVAILABLE(ios(14.0)) {
    if (extensions.empty()) return @[];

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

    return types;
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
        if (@available(iOS 14.0, *)) {
            UIViewController* vc = impl_->getViewController();
            if (!vc || !callback) return std::nullopt;

            // Create delegate
            if (!impl_->docPickerDelegate) {
                impl_->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            impl_->docPickerDelegate.singleCallback = ^(std::optional<std::filesystem::path> path) {
                if (path.has_value()) {
                    callback(path.value());
                }
            };
            impl_->docPickerDelegate.multiCallback = nil;

            NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
            if (types.count == 0) {
                types = @[[UTType typeWithIdentifier:@"public.item"]];
            }

            UIDocumentPickerViewController* picker;

            if (mode == FileDialogMode::Save && !defaultPath.empty()) {
                NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:defaultPath.c_str()]];
                picker = [[UIDocumentPickerViewController alloc] initForExportingURLs:@[url]];
            } else {
                picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types];
                picker.allowsMultipleSelection = NO;
            }

            picker.delegate = impl_->docPickerDelegate;
            [vc presentViewController:picker animated:YES completion:nil];
            // ARC handles memory management
        }

        return std::nullopt;  // Always async on iOS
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
        if (@available(iOS 14.0, *)) {
            UIViewController* vc = impl_->getViewController();
            if (!vc || !callback) return {};

            if (!impl_->docPickerDelegate) {
                impl_->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            impl_->docPickerDelegate.singleCallback = nil;
            impl_->docPickerDelegate.multiCallback = ^(std::vector<std::filesystem::path> paths) {
                callback(paths);
            };

            NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
            if (types.count == 0) {
                types = @[[UTType typeWithIdentifier:@"public.item"]];
            }

            UIDocumentPickerViewController* picker =
                [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types];
            picker.allowsMultipleSelection = YES;
            picker.delegate = impl_->docPickerDelegate;

            [vc presentViewController:picker animated:YES completion:nil];
            // ARC handles memory management
        }

        return {};  // Always async on iOS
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
        if (@available(iOS 14.0, *)) {
            UIViewController* vc = impl_->getViewController();
            if (!vc || !callback) return std::nullopt;

            if (!impl_->docPickerDelegate) {
                impl_->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            impl_->docPickerDelegate.singleCallback = ^(std::optional<std::filesystem::path> path) {
                if (path.has_value()) {
                    callback(path.value());
                }
            };
            impl_->docPickerDelegate.multiCallback = nil;

            UTType* folderType = [UTType typeWithIdentifier:@"public.folder"];
            UIDocumentPickerViewController* picker =
                [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[folderType]];
            picker.delegate = impl_->docPickerDelegate;

            [vc presentViewController:picker animated:YES completion:nil];
            // ARC handles memory management
        }

        return std::nullopt;  // Always async on iOS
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
    @autoreleasepool {
        if (@available(iOS 14.0, *)) {
            UIViewController* vc = impl_->getViewController();
            if (!vc) return false;

            if (!impl_->colorPickerDelegate) {
                impl_->colorPickerDelegate = [[MGFXColorPickerDelegate alloc] init];
            }
            ((MGFXColorPickerDelegate*)impl_->colorPickerDelegate).colorPtr = &color;
            ((MGFXColorPickerDelegate*)impl_->colorPickerDelegate).callback = ^(Color c) {
                if (callback) callback(c);
            };

            UIColorPickerViewController* picker = [[UIColorPickerViewController alloc] init];
            picker.delegate = (id<UIColorPickerViewControllerDelegate>)impl_->colorPickerDelegate;
            picker.supportsAlpha = YES;

            UIColor* initialColor = [UIColor colorWithRed:color.r / 255.0
                                                    green:color.g / 255.0
                                                     blue:color.b / 255.0
                                                    alpha:color.a / 255.0];
            picker.selectedColor = initialColor;

            [vc presentViewController:picker animated:YES completion:nil];
            // ARC handles memory management
        }

        return false;  // Async
    }
}

void DialogContext::closeColorPicker() {
    // Dismiss any presented color picker
    @autoreleasepool {
        UIViewController* vc = impl_->getViewController();
        if (vc && vc.presentedViewController) {
            [vc dismissViewControllerAnimated:YES completion:nil];
        }
    }
}

std::optional<std::string> DialogContext::promptForText(
    std::string_view /*title*/,
    std::string_view /*message*/,
    std::string_view /*defaultValue*/)
{
    // The API is synchronous/modal; iOS has no supported synchronous modal.
    // TODO: UIAlertController-based async variant. Callers see "cancelled".
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Drag & Drop - Not supported
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    (void)path;
    (void)iconBounds;
    return false;
}

//------------------------------------------------------------------------------
// Popup Menu - iOS 13+ using UIMenu
//------------------------------------------------------------------------------

// Helper to format item text with prefix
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

// Build UIMenu from PopupMenu (iOS 13+)
API_AVAILABLE(ios(13.0))
static UIMenu* buildUIMenu(PopupMenu& menu, PopupMenuCallback callback, MenuSelection* resultPtr) {
    NSMutableArray<UIMenuElement*>* elements = [NSMutableArray array];

    int index = 0;
    for (auto& item : menu.items()) {
        if (item.isSeparator()) {
            // iOS doesn't have direct separator support, but we can use inline menus
            // Just skip separators for now
        } else if (item.hasSubmenu()) {
            // Recursive submenu
            UIMenu* subMenu = buildUIMenu(*item.submenu, callback, resultPtr);
            UIMenu* inlineMenu = [UIMenu menuWithTitle:formatItemText(item, index, menu.prefix())
                                                 image:nil
                                            identifier:nil
                                               options:0
                                              children:subMenu.children];
            [elements addObject:inlineMenu];
        } else if (item.isTitle()) {
            // Section titles - create as disabled action
            UIAction* action = [UIAction actionWithTitle:formatItemText(item, index, menu.prefix())
                                                   image:nil
                                              identifier:nil
                                                 handler:^(UIAction* action) {}];
            action.attributes = UIMenuElementAttributesDisabled;
            [elements addObject:action];
        } else {
            // Regular item
            int capturedIndex = index;
            int capturedTag = item.tag;
            PopupMenu* capturedMenu = &menu;

            UIAction* action = [UIAction actionWithTitle:formatItemText(item, index, menu.prefix())
                                                   image:nil
                                              identifier:nil
                                                 handler:^(UIAction* action) {
                if (resultPtr) {
                    resultPtr->menu = capturedMenu;
                    resultPtr->index = capturedIndex;
                    resultPtr->tag = capturedTag;
                }
                if (capturedMenu) {
                    capturedMenu->setChosenItemIdx(capturedIndex);
                }
                if (callback) {
                    MenuSelection sel;
                    sel.menu = capturedMenu;
                    sel.index = capturedIndex;
                    sel.tag = capturedTag;
                    callback(sel);
                }
            }];

            if (item.isDisabled()) {
                action.attributes = UIMenuElementAttributesDisabled;
            }
            if (item.isChecked()) {
                action.state = UIMenuElementStateOn;
            }

            // Icon support
            if (!item.iconPath.empty()) {
                NSString* iconPathStr = [NSString stringWithUTF8String:item.iconPath.c_str()];
                UIImage* icon = [UIImage imageWithContentsOfFile:iconPathStr];
                if (icon) {
                    action = [UIAction actionWithTitle:action.title
                                                 image:icon
                                            identifier:nil
                                               handler:^(UIAction* a) {
                        if (resultPtr) {
                            resultPtr->menu = capturedMenu;
                            resultPtr->index = capturedIndex;
                            resultPtr->tag = capturedTag;
                        }
                        if (capturedMenu) {
                            capturedMenu->setChosenItemIdx(capturedIndex);
                        }
                        if (callback) {
                            MenuSelection sel;
                            sel.menu = capturedMenu;
                            sel.index = capturedIndex;
                            sel.tag = capturedTag;
                            callback(sel);
                        }
                    }];
                    if (item.isDisabled()) {
                        action.attributes = UIMenuElementAttributesDisabled;
                    }
                    if (item.isChecked()) {
                        action.state = UIMenuElementStateOn;
                    }
                }
            }

            [elements addObject:action];
        }
        ++index;
    }

    NSString* menuTitle = [NSString stringWithUTF8String:menu.title().c_str()];
    return [UIMenu menuWithTitle:menuTitle children:elements];
}

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    @autoreleasepool {
        MenuSelection result;

        if (@available(iOS 14.0, *)) {
            UIView* view = impl_->view;
            if (!view) {
                if (callback) callback(result);
                return result;
            }

            // For iOS, we need to present the menu in a different way
            // UIContextMenuInteraction requires attaching to a view
            // Instead, we can use UIMenu with a UIButton or present via action sheet style

            // Get the view controller
            UIViewController* vc = impl_->getViewController();
            if (!vc) {
                if (callback) callback(result);
                return result;
            }

            // Build the UIMenu
            __block MenuSelection* resultPtr = &result;
            UIMenu* uiMenu = buildUIMenu(menu, callback, resultPtr);

            // Create a temporary button to trigger the menu
            // This is a workaround since iOS doesn't have a direct "show menu at point" API
            CGPoint point = CGPointMake(x, y);
            CGPoint viewPoint = [view convertPoint:point fromView:nil];

            UIButton* tempButton = [UIButton buttonWithType:UIButtonTypeSystem];
            tempButton.frame = CGRectMake(viewPoint.x - 1, viewPoint.y - 1, 2, 2);
            tempButton.menu = uiMenu;
            tempButton.showsMenuAsPrimaryAction = YES;
            [view addSubview:tempButton];

            // Programmatically trigger the menu
            // Note: This is a bit of a hack - iOS prefers gesture-based menu triggering
            dispatch_async(dispatch_get_main_queue(), ^{
                // Remove the temp button after a delay
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.1 * NSEC_PER_SEC)),
                              dispatch_get_main_queue(), ^{
                    [tempButton removeFromSuperview];
                });
            });
        } else {
            // Fallback for older iOS: use action sheet
            // Not implementing full fallback here - just return empty result
            if (callback) callback(result);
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
    float x = anchor.x;
    float y = preferBelow ? (anchor.y + anchor.height) : anchor.y;

    return showPopupMenu(menu, x, y, callback);
}

} // namespace mgfx::dialogs
