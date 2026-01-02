#include "mgfx_dialogs.h"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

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

        [nsURL release];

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
// Document Picker Delegate
//------------------------------------------------------------------------------

@interface MGFXDocumentPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, copy) FileDialogCallback singleCallback;
@property (nonatomic, copy) MultiFileDialogCallback multiCallback;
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
        _singleCallback({});
    }
}

@end

//------------------------------------------------------------------------------
// Alert Controller Result Handler
//------------------------------------------------------------------------------

@interface MGFXAlertHandler : NSObject
@property (nonatomic, copy) MessageBoxCallback callback;
@end

@implementation MGFXAlertHandler

- (void)handleAlertAction:(UIAlertAction*)action withResult:(MessageBoxResult)result {
    if (_callback) {
        _callback(result);
    }
}

@end

//------------------------------------------------------------------------------
// Color Picker Delegate
//------------------------------------------------------------------------------

API_AVAILABLE(ios(14.0))
@interface MGFXColorPickerDelegate : NSObject <UIColorPickerViewControllerDelegate>
@property (nonatomic, assign) Color* colorPtr;
@property (nonatomic, copy) ColorPickerCallback callback;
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
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    UIView* view = nil;
    MGFXDocumentPickerDelegate* docPickerDelegate = nil;
    MGFXAlertHandler* alertHandler = nil;
    id colorPickerDelegate = nil;  // MGFXColorPickerDelegate, but API_AVAILABLE

    explicit Impl(void* v) : view((__bridge UIView*)v) {}

    ~Impl() {
        if (docPickerDelegate) {
            [docPickerDelegate release];
        }
        if (alertHandler) {
            [alertHandler release];
        }
        if (colorPickerDelegate) {
            [colorPickerDelegate release];
        }
    }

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
    : pImpl(std::make_unique<Impl>(nativeWindow)) {}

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
        UIViewController* vc = pImpl->getViewController();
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
        if (!pImpl->alertHandler) {
            pImpl->alertHandler = [[MGFXAlertHandler alloc] init];
        }
        pImpl->alertHandler.callback = callback;

        auto addAction = [alert, callback](NSString* title, MessageBoxResult result) {
            UIAlertAction* action = [UIAlertAction
                actionWithTitle:title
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

        [nsMessage release];
        [nsTitle release];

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
            UIViewController* vc = pImpl->getViewController();
            if (!vc || !callback) return std::nullopt;

            // Create delegate
            if (!pImpl->docPickerDelegate) {
                pImpl->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            pImpl->docPickerDelegate.singleCallback = callback;
            pImpl->docPickerDelegate.multiCallback = nullptr;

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

            picker.delegate = pImpl->docPickerDelegate;
            [vc presentViewController:picker animated:YES completion:nil];
            [picker release];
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
            UIViewController* vc = pImpl->getViewController();
            if (!vc || !callback) return {};

            if (!pImpl->docPickerDelegate) {
                pImpl->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            pImpl->docPickerDelegate.singleCallback = nullptr;
            pImpl->docPickerDelegate.multiCallback = callback;

            NSArray<UTType*>* types = parseExtensionsToUTTypes(extensions);
            if (types.count == 0) {
                types = @[[UTType typeWithIdentifier:@"public.item"]];
            }

            UIDocumentPickerViewController* picker =
                [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types];
            picker.allowsMultipleSelection = YES;
            picker.delegate = pImpl->docPickerDelegate;

            [vc presentViewController:picker animated:YES completion:nil];
            [picker release];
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
            UIViewController* vc = pImpl->getViewController();
            if (!vc || !callback) return std::nullopt;

            if (!pImpl->docPickerDelegate) {
                pImpl->docPickerDelegate = [[MGFXDocumentPickerDelegate alloc] init];
            }
            pImpl->docPickerDelegate.singleCallback = callback;
            pImpl->docPickerDelegate.multiCallback = nullptr;

            UTType* folderType = [UTType typeWithIdentifier:@"public.folder"];
            UIDocumentPickerViewController* picker =
                [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[folderType]];
            picker.delegate = pImpl->docPickerDelegate;

            [vc presentViewController:picker animated:YES completion:nil];
            [picker release];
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
            UIViewController* vc = pImpl->getViewController();
            if (!vc) return false;

            if (!pImpl->colorPickerDelegate) {
                pImpl->colorPickerDelegate = [[MGFXColorPickerDelegate alloc] init];
            }
            ((MGFXColorPickerDelegate*)pImpl->colorPickerDelegate).colorPtr = &color;
            ((MGFXColorPickerDelegate*)pImpl->colorPickerDelegate).callback = callback;

            UIColorPickerViewController* picker = [[UIColorPickerViewController alloc] init];
            picker.delegate = (id<UIColorPickerViewControllerDelegate>)pImpl->colorPickerDelegate;
            picker.supportsAlpha = YES;

            UIColor* initialColor = [UIColor colorWithRed:color.r / 255.0
                                                    green:color.g / 255.0
                                                     blue:color.b / 255.0
                                                    alpha:color.a / 255.0];
            picker.selectedColor = initialColor;

            [vc presentViewController:picker animated:YES completion:nil];
            [picker release];
        }

        return false;  // Async
    }
}

void DialogContext::closeColorPicker() {
    // Dismiss any presented color picker
    @autoreleasepool {
        UIViewController* vc = pImpl->getViewController();
        if (vc && vc.presentedViewController) {
            [vc dismissViewControllerAnimated:YES completion:nil];
        }
    }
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

} // namespace mgfx::dialogs
