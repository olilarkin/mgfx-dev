/**
 * @file mgfx_webview_mac.mm
 * @brief macOS WebView implementation using WKWebView
 */

#import "mgfx_webview_mac.h"
#import "core/mgfx_objc.h"

#ifdef MGFX_HAS_WEBVIEW
#if defined(__APPLE__)

#import <WebKit/WebKit.h>
#import <AppKit/AppKit.h>
#include <filesystem>

namespace {

/// Get MIME type for file extension
NSString* mimeTypeForExtension(NSString* ext) {
    static NSDictionary* mimeTypes = @{
        @"html": @"text/html",
        @"htm": @"text/html",
        @"css": @"text/css",
        @"js": @"application/javascript",
        @"mjs": @"application/javascript",
        @"json": @"application/json",
        @"xml": @"application/xml",
        @"svg": @"image/svg+xml",
        @"png": @"image/png",
        @"jpg": @"image/jpeg",
        @"jpeg": @"image/jpeg",
        @"gif": @"image/gif",
        @"webp": @"image/webp",
        @"ico": @"image/x-icon",
        @"woff": @"font/woff",
        @"woff2": @"font/woff2",
        @"ttf": @"font/ttf",
        @"otf": @"font/otf",
        @"eot": @"application/vnd.ms-fontobject",
        @"mp3": @"audio/mpeg",
        @"wav": @"audio/wav",
        @"mp4": @"video/mp4",
        @"webm": @"video/webm",
        @"pdf": @"application/pdf",
        @"txt": @"text/plain",
    };
    NSString* mimeType = mimeTypes[ext.lowercaseString];
    return mimeType ?: @"application/octet-stream";
}

/// Injected JavaScript for mgfx API
NSString* const kInjectedJS = @R"JS(
// MGFX WebView API
window.mgfx = (function() {
    let requestId = 0;
    const pending = new Map();

    // Fire-and-forget message (no response expected)
    function send(msg) {
        webkit.messageHandlers.mgfxMessage.postMessage(JSON.stringify(msg));
    }

    // Request/response with Promise
    function invoke(method, args) {
        args = args || {};
        return new Promise(function(resolve, reject) {
            var id = ++requestId;
            pending.set(id, { resolve: resolve, reject: reject });
            webkit.messageHandlers.mgfxInvoke.postMessage(JSON.stringify({
                id: id,
                method: method,
                args: args
            }));
        });
    }

    // Called by C++ to resolve pending promise
    function _resolve(id, result, error) {
        var p = pending.get(id);
        if (p) {
            pending.delete(id);
            if (error) {
                p.reject(new Error(error));
            } else {
                p.resolve(result);
            }
        }
    }

    return { send: send, invoke: invoke, _resolve: _resolve };
})();

// Keyboard event forwarding (skip text inputs)
['keydown', 'keyup'].forEach(function(type) {
    document.addEventListener(type, function(e) {
        var tag = e.target.tagName;
        if (tag !== 'INPUT' && tag !== 'TEXTAREA' && !e.target.isContentEditable) {
            webkit.messageHandlers.mgfxKey.postMessage(JSON.stringify({
                keyCode: e.keyCode,
                down: type === 'keydown',
                shift: e.shiftKey,
                ctrl: e.ctrlKey,
                alt: e.altKey,
                meta: e.metaKey
            }));
        }
    });
});
)JS";

using mgfx::objc::addMethod;
using mgfx::objc::callSuper;

// Association keys are private to this image, including when the system
// dynamically subclasses an instance for key-value observation.
char interactionDisabledKey, ownerKey, webRootKey, originalURLKey, destinationPathKey;

void setOwner(id target, mgfx::WebView::Impl* impl) {
    NSValue* value = impl ? [NSValue valueWithPointer:impl] : nil;
    objc_setAssociatedObject(target, &ownerKey, value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

mgfx::WebView::Impl* owner(id target) {
    NSValue* value = objc_getAssociatedObject(target, &ownerKey);
    return static_cast<mgfx::WebView::Impl*>(value.pointerValue);
}

NSView* hitTest(WKWebView* self, SEL cmd, NSPoint point) {
    if (objc_getAssociatedObject(self, &interactionDisabledKey)) {
        return nil;
    }
    return callSuper<NSView*>([WKWebView class], self, cmd, point);
}

// Pass through system keyboard shortcuts (Cmd+Q, Cmd+W, etc.)
BOOL performKeyEquivalent(WKWebView* self, SEL cmd, NSEvent* event) {
    if (event.modifierFlags & NSEventModifierFlagCommand) {
        NSString* chars = event.charactersIgnoringModifiers;
        if ([chars isEqualToString:@"q"] || [chars isEqualToString:@"w"] ||
            [chars isEqualToString:@"m"] || [chars isEqualToString:@"h"]) {
            // Let the app handle Cmd+Q (quit), Cmd+W (close), Cmd+M (minimize), Cmd+H (hide)
            return NO;
        }
    }
    return callSuper<BOOL>([WKWebView class], self, cmd, event);
}

// Filter context menu to remove items like "Reload", "Back", etc.
void willOpenMenu(WKWebView* self, SEL cmd, NSMenu* menu, NSEvent* event) {
    NSArray* itemsToRemove = @[
        @"WKMenuItemIdentifierReload",
        @"WKMenuItemIdentifierGoBack",
        @"WKMenuItemIdentifierGoForward",
        @"WKMenuItemIdentifierOpenLink",
        @"WKMenuItemIdentifierOpenLinkInNewWindow",
        @"WKMenuItemIdentifierDownloadLinkedFile",
        @"WKMenuItemIdentifierShareMenu",
    ];

    for (NSInteger i = menu.itemArray.count - 1; i >= 0; i--) {
        NSMenuItem* item = menu.itemArray[i];
        if ([itemsToRemove containsObject:item.identifier]) {
            [menu removeItemAtIndex:i];
        }
    }

    callSuper<void>([WKWebView class], self, cmd, menu, event);
}

Class webViewClass() {
    static Class cls = MGFXCreateClass([WKWebView class], "MGFXWebView", ^(MGFXClassBuilder* c) {
        addMethod(c, @selector(hitTest:), hitTest);
        addMethod(c, @selector(performKeyEquivalent:), performKeyEquivalent);
        addMethod(c, @selector(willOpenMenu:withEvent:), willOpenMenu);
    });
    return cls;
}

void receiveMessage(id self, SEL, WKUserContentController*, WKScriptMessage* message) {
    auto* impl = owner(self);
    if (!impl) return;

    NSString* body = message.body;
    if (![body isKindOfClass:[NSString class]]) {
        NSData* jsonData = [NSJSONSerialization dataWithJSONObject:message.body options:0 error:nil];
        body = [[NSString alloc] initWithData:jsonData encoding:NSUTF8StringEncoding];
    }

    std::string bodyStr = body ? [body UTF8String] : "";

    if ([message.name isEqualToString:@"mgfxMessage"]) {
        impl->onMessage(bodyStr);
    } else if ([message.name isEqualToString:@"mgfxInvoke"]) {
        // Parse the invoke request
        NSData* data = [body dataUsingEncoding:NSUTF8StringEncoding];
        NSDictionary* json = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (json) {
            int requestId = [json[@"id"] intValue];
            NSString* method = json[@"method"];
            NSData* argsData = [NSJSONSerialization dataWithJSONObject:json[@"args"] ?: @{} options:0 error:nil];
            NSString* args = [[NSString alloc] initWithData:argsData encoding:NSUTF8StringEncoding];
            impl->onInvoke(requestId, method ? [method UTF8String] : "", args ? [args UTF8String] : "{}");
        }
    } else if ([message.name isEqualToString:@"mgfxKey"]) {
        NSData* data = [body dataUsingEncoding:NSUTF8StringEncoding];
        NSDictionary* json = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (json) {
            mgfx::WebViewKeyEvent event;
            event.keyCode = [json[@"keyCode"] intValue];
            event.isDown = [json[@"down"] boolValue];
            event.shift = [json[@"shift"] boolValue];
            event.ctrl = [json[@"ctrl"] boolValue];
            event.alt = [json[@"alt"] boolValue];
            event.meta = [json[@"meta"] boolValue];
            impl->onKeyEvent(event);
        }
    }
}

Class messageHandlerClass() {
    static Class cls = MGFXCreateClass([NSObject class], "MGFXScriptMessageHandler", ^(MGFXClassBuilder* c) {
        class_addProtocol(c->cls, @protocol(WKScriptMessageHandler));
        addMethod(c, @selector(userContentController:didReceiveScriptMessage:), receiveMessage);
    });
    return cls;
}

void startSchemeTask(id self, SEL, WKWebView*, id<WKURLSchemeTask> urlSchemeTask) {
    NSString* webRoot = objc_getAssociatedObject(self, &webRootKey);
    @autoreleasepool {
        NSURL* requestURL = urlSchemeTask.request.URL;

        // Build file path from URL
        // For mgfx://file.html, file.html is the host (path is empty)
        // For mgfx:///dir/file.html or mgfx://localhost/dir/file.html, it's in the path
        NSString* path = requestURL.path;
        if (path.length == 0 || [path isEqualToString:@"/"]) {
            // Use host as the file path (mgfx://index.html format)
            path = requestURL.host ?: @"";
        } else if ([path hasPrefix:@"/"]) {
            path = [path substringFromIndex:1];
        }

        NSString* filePath;
        if (webRoot.length > 0) {
            filePath = [webRoot stringByAppendingPathComponent:path];
        } else {
            filePath = path;
        }

        // Load file data
        NSData* data = [NSData dataWithContentsOfFile:filePath];
        if (!data) {
            NSLog(@"[WebView] File not found: %@", filePath);
            NSError* error = [NSError errorWithDomain:NSURLErrorDomain
                                                 code:NSURLErrorFileDoesNotExist
                                             userInfo:@{NSLocalizedDescriptionKey: @"File not found"}];
            [urlSchemeTask didFailWithError:error];
            return;
        }

        // Determine MIME type
        NSString* ext = filePath.pathExtension;
        NSString* mimeType = mimeTypeForExtension(ext);

        // Create response
        NSURLResponse* response = [[NSURLResponse alloc] initWithURL:requestURL
                                                            MIMEType:mimeType
                                               expectedContentLength:data.length
                                                    textEncodingName:nil];

        [urlSchemeTask didReceiveResponse:response];
        [urlSchemeTask didReceiveData:data];
        [urlSchemeTask didFinish];
    }
}

void stopSchemeTask(id, SEL, WKWebView*, id<WKURLSchemeTask>) {}

Class schemeHandlerClass() {
    static Class cls = MGFXCreateClass([NSObject class], "MGFXURLSchemeHandler", ^(MGFXClassBuilder* c) {
        class_addProtocol(c->cls, @protocol(WKURLSchemeHandler));
        addMethod(c, @selector(webView:startURLSchemeTask:), startSchemeTask);
        addMethod(c, @selector(webView:stopURLSchemeTask:), stopSchemeTask);
    });
    return cls;
}

API_AVAILABLE(macos(11.3))
void decideDestination(id self, SEL, WKDownload*, NSURLResponse* response,
                       NSString* suggestedFilename, void (^completionHandler)(NSURL*)) {
    auto* impl = owner(self);
    NSString* originalURL = objc_getAssociatedObject(self, &originalURLKey);
    if (!impl) {
        completionHandler(nil);
        return;
    }

    // Build download request info
    mgfx::WebViewDownloadRequest request;
    request.url = originalURL ? [originalURL UTF8String] : "";
    request.suggestedFilename = suggestedFilename ? [suggestedFilename UTF8String] : "";
    request.mimeType = response.MIMEType ? [response.MIMEType UTF8String] : "";
    request.expectedSize = response.expectedContentLength;

    // Ask the app where to save
    std::string destPath = impl->onDownloadRequest(request);
    if (destPath.empty()) {
        completionHandler(nil);
        return;
    }

    NSString* destinationPath = [NSString stringWithUTF8String:destPath.c_str()];
    objc_setAssociatedObject(self, &destinationPathKey, destinationPath, OBJC_ASSOCIATION_COPY_NONATOMIC);

    // Remove existing file if present
    [[NSFileManager defaultManager] removeItemAtPath:destinationPath error:nil];

    NSURL* destURL = [NSURL fileURLWithPath:destinationPath];
    completionHandler(destURL);
}

API_AVAILABLE(macos(11.3))
void reportProgress(id self, WKDownload* download, int64_t length, bool complete, NSError* error) {
    auto* impl = owner(self);
    if (!impl) return;

    NSString* originalURL = objc_getAssociatedObject(self, &originalURLKey);
    NSString* destinationPath = objc_getAssociatedObject(self, &destinationPathKey);
    mgfx::WebViewDownloadProgress progress;
    progress.url = originalURL ? originalURL.UTF8String : "";
    progress.destinationPath = destinationPath ? destinationPath.UTF8String : "";
    NSProgress* p = download.progress;
    progress.bytesReceived = p ? p.completedUnitCount : length;
    progress.totalBytes = (p && p.totalUnitCount > 0) ? p.totalUnitCount : -1;
    progress.complete = complete;
    if (error) progress.error = error.localizedDescription ? error.localizedDescription.UTF8String : "Download failed";
    if (complete) {
        NSMutableSet* active = (__bridge NSMutableSet*)impl->activeDownloadsSet();
        [active removeObject:self];
    }
    impl->onDownloadProgress(progress);
}

API_AVAILABLE(macos(11.3))
Class downloadDelegateClass() {
    static Class cls = MGFXCreateClass([NSObject class], "MGFXDownloadDelegate", ^(MGFXClassBuilder* c) {
        class_addProtocol(c->cls, @protocol(WKDownloadDelegate));
        addMethod(c, @selector(download:decideDestinationUsingResponse:suggestedFilename:completionHandler:),
                  decideDestination);
        addMethod(c, sel_registerName("download:didReceiveData:"),
                  +[](id self, SEL, WKDownload* download, int64_t length) {
                      reportProgress(self, download, length, false, nil);
                  });
        addMethod(c, @selector(downloadDidFinish:), +[](id self, SEL, WKDownload* download) {
            reportProgress(self, download, 0, true, nil);
        });
        addMethod(c, @selector(download:didFailWithError:resumeData:),
                  +[](id self, SEL, WKDownload* download, NSError* error, NSData*) {
                      reportProgress(self, download, 0, true, error);
                  });
    });
    return cls;
}

API_AVAILABLE(macos(11.3))
void beginDownload(id self, WKDownload* download, NSURL* url) {
    auto* impl = owner(self);
    NSMutableSet* active = impl ? (__bridge NSMutableSet*)impl->activeDownloadsSet() : nil;
    if (!active) {
        [download cancel:nil];
        return;
    }
    id delegate = [[downloadDelegateClass() alloc] init];
    if (!delegate) {
        [download cancel:nil];
        return;
    }
    setOwner(delegate, impl);
    objc_setAssociatedObject(delegate, &originalURLKey, url.absoluteString, OBJC_ASSOCIATION_COPY_NONATOMIC);
    [active addObject:delegate]; // WKDownload.delegate is weak.
    download.delegate = delegate;
}

void didFinishNavigation(id self, SEL, WKWebView*, WKNavigation*) {
    if (auto* impl = owner(self)) impl->onContentLoaded();
}

void decideAction(id self, SEL, WKWebView*, WKNavigationAction* navigationAction,
                  void (^decisionHandler)(WKNavigationActionPolicy)) {
    auto* impl = owner(self);
    // Check if this is a download link (e.g., <a download="...">)
    if (@available(macOS 11.3, *)) {
        if (navigationAction.shouldPerformDownload) {
            decisionHandler(WKNavigationActionPolicyDownload);
            return;
        }
    }

    NSURL* url = navigationAction.request.URL;
    std::string urlStr = url.absoluteString ? [url.absoluteString UTF8String] : "";

    if (impl && !impl->shouldAllowNavigation(urlStr)) {
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }

    decisionHandler(WKNavigationActionPolicyAllow);
}

// Detect downloads and initiate them (macOS 11.3+)
void decideResponse(id, SEL, WKWebView*, WKNavigationResponse* navigationResponse,
                    void (^decisionHandler)(WKNavigationResponsePolicy)) {
    // Check if this should be a download
    if (!navigationResponse.canShowMIMEType) {
        // Can't display this content - treat as download
        if (@available(macOS 11.3, *)) {
            decisionHandler(WKNavigationResponsePolicyDownload);
        } else {
            // Pre-11.3: just cancel, can't handle downloads
            decisionHandler(WKNavigationResponsePolicyCancel);
        }
        return;
    }

    // Also check Content-Disposition header for "attachment"
    if ([navigationResponse.response isKindOfClass:[NSHTTPURLResponse class]]) {
        NSHTTPURLResponse* httpResponse = (NSHTTPURLResponse*)navigationResponse.response;
        NSString* contentDisposition = httpResponse.allHeaderFields[@"Content-Disposition"];
        if (contentDisposition && [contentDisposition.lowercaseString containsString:@"attachment"]) {
            if (@available(macOS 11.3, *)) {
                decisionHandler(WKNavigationResponsePolicyDownload);
            } else {
                decisionHandler(WKNavigationResponsePolicyCancel);
            }
            return;
        }
    }

    decisionHandler(WKNavigationResponsePolicyAllow);
}

WKWebView* createWebView(id, SEL, WKWebView*, WKWebViewConfiguration*,
                         WKNavigationAction* navigationAction, WKWindowFeatures*) {
    // Open links targeting new windows in the default browser
    NSURL* url = navigationAction.request.URL;
    if (url) {
        [[NSWorkspace sharedWorkspace] openURL:url];
    }
    return nil;
}

// Handle <input type="file"> elements
// Note: Uses NSOpenPanel directly rather than MGFX dialogs because WKWebView's
// completion handler has strict lifetime requirements that don't work well with
// the C++ lambda → std::function → ObjC block conversion chain in MGFX dialogs.
void runOpenPanel(id, SEL, WKWebView* webView, WKOpenPanelParameters* parameters,
                  WKFrameInfo*, void (^completionHandler)(NSArray<NSURL*>*)) {
    NSWindow* window = webView.window;
    if (!window) {
        completionHandler(nil);
        return;
    }

    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.allowsMultipleSelection = parameters.allowsMultipleSelection;
    panel.canChooseDirectories = parameters.allowsDirectories;
    panel.canChooseFiles = YES;
    panel.canCreateDirectories = NO;

    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse result) {
        if (result == NSModalResponseOK) {
            completionHandler(panel.URLs);
        } else {
            completionHandler(nil);
        }
    }];
}

Class webViewDelegateClass() {
    static Class cls = MGFXCreateClass([NSObject class], "MGFXWebViewDelegate", ^(MGFXClassBuilder* c) {
        class_addProtocol(c->cls, @protocol(WKNavigationDelegate));
        class_addProtocol(c->cls, @protocol(WKUIDelegate));
        addMethod(c, @selector(webView:didFinishNavigation:), didFinishNavigation);
        addMethod(c, @selector(webView:decidePolicyForNavigationAction:decisionHandler:), decideAction);
        addMethod(c, @selector(webView:decidePolicyForNavigationResponse:decisionHandler:), decideResponse);
        if (@available(macOS 11.3, *)) {
            addMethod(c, @selector(webView:navigationResponse:didBecomeDownload:),
                      +[](id self, SEL, WKWebView*, WKNavigationResponse* response, WKDownload* download) {
                          beginDownload(self, download, response.response.URL);
                      });
            addMethod(c, @selector(webView:navigationAction:didBecomeDownload:),
                      +[](id self, SEL, WKWebView*, WKNavigationAction* action, WKDownload* download) {
                          beginDownload(self, download, action.request.URL);
                      });
        }
        addMethod(c, @selector(webView:createWebViewWithConfiguration:forNavigationAction:windowFeatures:),
                  createWebView);
        addMethod(c, @selector(webView:runOpenPanelWithParameters:initiatedByFrame:completionHandler:), runOpenPanel);
    });
    return cls;
}

} // anonymous namespace

// =============================================================================
// WebView::Impl - Implementation
// =============================================================================

namespace mgfx {

WebView::Impl::Impl(const WebViewConfig& config)
    : config_(config)
{
}

WebView::Impl::~Impl() {
    close();
}

bool WebView::Impl::open(void* parentView, float x, float y, float w, float h, float scale) {
    @autoreleasepool {
        if (webView_) {
            return false;  // Already open
        }

        // parentView can be either NSWindow* or NSView*
        NSView* parent = nil;
        if ([(__bridge id)parentView isKindOfClass:[NSWindow class]]) {
            NSWindow* window = (__bridge NSWindow*)parentView;
            parent = window.contentView;
        } else if ([(__bridge id)parentView isKindOfClass:[NSView class]]) {
            parent = (__bridge NSView*)parentView;
        }

        if (!parent) {
            return false;
        }

        if (!webViewClass() || !webViewDelegateClass() || !messageHandlerClass() ||
            (!config_.customUrlScheme.empty() && !schemeHandlerClass())) return false;

        // Create configuration
        WKWebViewConfiguration* config = [[WKWebViewConfiguration alloc] init];
        WKUserContentController* controller = [[WKUserContentController alloc] init];

        // Create and register message handler
        id msgHandler = [[messageHandlerClass() alloc] init];
        setOwner(msgHandler, this);
        messageHandler_ = (void*)CFBridgingRetain(msgHandler);

        [controller addScriptMessageHandler:msgHandler name:@"mgfxMessage"];
        [controller addScriptMessageHandler:msgHandler name:@"mgfxInvoke"];
        [controller addScriptMessageHandler:msgHandler name:@"mgfxKey"];

        // Inject JavaScript API at document start
        WKUserScript* script = [[WKUserScript alloc] initWithSource:kInjectedJS
                                                      injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                   forMainFrameOnly:YES];
        [controller addUserScript:script];

        config.userContentController = controller;

        // Register custom URL scheme handler
        if (!config_.customUrlScheme.empty()) {
            id schemeHandler = [[schemeHandlerClass() alloc] init];

            // Resolve webRoot to absolute path relative to executable
            std::string webRoot = config_.webRoot;
            if (!webRoot.empty() && webRoot[0] != '/') {
                // Get executable path
                NSBundle* bundle = [NSBundle mainBundle];
                NSString* execPath = bundle.executablePath;
                NSString* execDir = [execPath stringByDeletingLastPathComponent];
                NSString* resolvedRoot = [execDir stringByAppendingPathComponent:
                    [NSString stringWithUTF8String:webRoot.c_str()]];
                webRoot = [resolvedRoot UTF8String];
            }
            objc_setAssociatedObject(schemeHandler, &webRootKey, [NSString stringWithUTF8String:webRoot.c_str()],
                                     OBJC_ASSOCIATION_COPY_NONATOMIC);
            schemeHandler_ = (void*)CFBridgingRetain(schemeHandler);

            NSString* scheme = [NSString stringWithUTF8String:config_.customUrlScheme.c_str()];
            [config setURLSchemeHandler:schemeHandler forURLScheme:scheme];
        }

        // Enable developer tools if requested
        if (config_.enableDevTools) {
            [config.preferences setValue:@YES forKey:@"developerExtrasEnabled"];
        }

        // Allow JavaScript to access clipboard
        [config.preferences setValue:@YES forKey:@"javaScriptCanAccessClipboard"];
        [config.preferences setValue:@YES forKey:@"DOMPasteAllowed"];

        // Create WebView
        NSRect frame = NSMakeRect(x, parent.bounds.size.height - y - h, w, h);
        WKWebView* webView = [[webViewClass() alloc] initWithFrame:frame configuration:config];
        webView_ = (void*)CFBridgingRetain(webView);

        // Transparency - requires layer setup before drawsBackground
        if (!config_.opaque) {
            [webView setWantsLayer:YES];
            webView.layer.opaque = NO;
            webView.layer.backgroundColor = CGColorGetConstantColor(kCGColorClear);
            [webView setValue:@NO forKey:@"drawsBackground"];
        }

        // Set background color shown before content loads (macOS 12+)
        if (@available(macOS 12.0, *)) {
            CGFloat r = ((config_.backgroundColor >> 16) & 0xFF) / 255.0f;
            CGFloat g = ((config_.backgroundColor >> 8) & 0xFF) / 255.0f;
            CGFloat b = (config_.backgroundColor & 0xFF) / 255.0f;
            webView.underPageBackgroundColor = config_.opaque
                ? [NSColor colorWithRed:r green:g blue:b alpha:1.0] : NSColor.clearColor;
        }

        // Note: Don't set pageZoom to display scale - WKWebView handles Retina automatically
        (void)scale;

        // Create and set delegates
        id delegate = [[webViewDelegateClass() alloc] init];
        setOwner(delegate, this);
        delegate_ = (void*)CFBridgingRetain(delegate);

        webView.navigationDelegate = delegate;
        webView.UIDelegate = delegate;

        // Create set to hold active download delegates (prevents deallocation)
        if (@available(macOS 11.3, *)) {
            activeDownloads_ = (void*)CFBridgingRetain([NSMutableSet set]);
        }

        // Auto-resize with parent
        webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

        // Add to parent view (positioned above other subviews like SDL's Metal view)
        [parent addSubview:webView positioned:NSWindowAbove relativeTo:nil];

        // Fire ready callback
        onReady();

        return true;
    }
}

void WebView::Impl::close() {
    @autoreleasepool {
        if (webView_) {
            WKWebView* webView = CFBridgingRelease(webView_);
            [webView removeFromSuperview];
            webView.navigationDelegate = nil;
            webView.UIDelegate = nil;

            // Remove message handlers to break retain cycle
            WKUserContentController* controller = webView.configuration.userContentController;
            [controller removeScriptMessageHandlerForName:@"mgfxMessage"];
            [controller removeScriptMessageHandlerForName:@"mgfxInvoke"];
            [controller removeScriptMessageHandlerForName:@"mgfxKey"];

            webView_ = nullptr;
        }

        if (delegate_) {
            id delegate = CFBridgingRelease(delegate_);
            setOwner(delegate, nullptr);
            delegate_ = nullptr;
        }

        if (messageHandler_) {
            id handler = CFBridgingRelease(messageHandler_);
            setOwner(handler, nullptr);
            messageHandler_ = nullptr;
        }

        if (schemeHandler_) {
            CFBridgingRelease(schemeHandler_);
            schemeHandler_ = nullptr;
        }

        if (activeDownloads_) {
            NSMutableSet* active = CFBridgingRelease(activeDownloads_);
            for (id delegate in active) setOwner(delegate, nullptr);
            activeDownloads_ = nullptr;
        }
    }
}

void WebView::Impl::hide(bool hidden) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        webView.hidden = hidden;
    }
}

void WebView::Impl::setBounds(float x, float y, float w, float h, float /*scale*/) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        NSView* parent = webView.superview;
        if (parent) {
            NSRect frame = NSMakeRect(x, parent.bounds.size.height - y - h, w, h);
            webView.frame = frame;
        }
    }
}

void WebView::Impl::loadHTML(const std::string& html) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        NSString* htmlStr = [NSString stringWithUTF8String:html.c_str()];
        [webView loadHTMLString:htmlStr baseURL:nil];
    }
}

void WebView::Impl::loadURL(const std::string& url) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        NSString* urlStr = [NSString stringWithUTF8String:url.c_str()];
        NSURL* nsurl = [NSURL URLWithString:urlStr];
        if (nsurl) {
            NSURLRequest* request = [NSURLRequest requestWithURL:nsurl];
            [webView loadRequest:request];
        }
    }
}

void WebView::Impl::loadFile(const std::string& relativePath) {
    if (config_.customUrlScheme.empty()) {
        // No custom scheme, try loading directly
        std::string fullPath = config_.webRoot;
        if (!fullPath.empty() && fullPath.back() != '/') {
            fullPath += '/';
        }
        fullPath += relativePath;

        // Resolve to absolute path
        std::filesystem::path absPath = std::filesystem::absolute(fullPath);
        loadURL("file://" + absPath.string());
    } else {
        // Use custom URL scheme
        loadURL(config_.customUrlScheme + "://" + relativePath);
    }
}

void WebView::Impl::reload() {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        [webView reload];
    }
}

void WebView::Impl::evaluateJS(const std::string& script, JsResultCallback callback) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        NSString* scriptStr = [NSString stringWithUTF8String:script.c_str()];

        // Copy callback for block
        JsResultCallback callbackCopy = callback;

        [webView evaluateJavaScript:scriptStr completionHandler:^(id result, NSError* error) {
            if (callbackCopy) {
                std::string resultStr;
                if (result) {
                    if ([result isKindOfClass:[NSString class]]) {
                        resultStr = [result UTF8String] ?: "";
                    } else {
                        NSData* jsonData = [NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
                        if (jsonData) {
                            NSString* jsonStr = [[NSString alloc] initWithData:jsonData encoding:NSUTF8StringEncoding];
                            resultStr = jsonStr ? [jsonStr UTF8String] : "";
                        }
                    }
                }
                callbackCopy(resultStr);
            }
        }];
    }
}

void WebView::Impl::registerHandler(const std::string& name, WebViewRequestHandler handler) {
    handlers_[name] = std::move(handler);
}

void WebView::Impl::unregisterHandler(const std::string& name) {
    handlers_.erase(name);
}

void* WebView::Impl::nativeHandle() const {
    return webView_;
}

void WebView::Impl::setInteractionEnabled(bool enabled) {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        objc_setAssociatedObject(webView, &interactionDisabledKey, enabled ? nil : @YES,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
}

bool WebView::Impl::isInteractionEnabled() const {
    if (webView_) {
        WKWebView* webView = (__bridge WKWebView*)webView_;
        return !objc_getAssociatedObject(webView, &interactionDisabledKey);
    }
    return true;
}

// -------------------------------------------------------------------------
// Delegate callbacks
// -------------------------------------------------------------------------

void WebView::Impl::onReady() {
    if (readyCallback_) {
        readyCallback_();
    }
}

void WebView::Impl::onContentLoaded() {
    if (contentLoadedCallback_) {
        contentLoadedCallback_();
    }
}

void WebView::Impl::onMessage(const std::string& json) {
    if (messageCallback_) {
        messageCallback_(json);
    }
}

void WebView::Impl::onInvoke(int requestId, const std::string& method, const std::string& args) {
    auto it = handlers_.find(method);
    if (it != handlers_.end()) {
        try {
            std::string result = it->second(args);
            resolveInvoke(requestId, result);
        } catch (const std::exception& e) {
            resolveInvoke(requestId, "", e.what());
        }
    } else {
        resolveInvoke(requestId, "", "Unknown method: " + method);
    }
}

void WebView::Impl::onKeyEvent(const WebViewKeyEvent& event) {
    if (keyCallback_) {
        keyCallback_(event);
    }
}

bool WebView::Impl::shouldAllowNavigation(const std::string& url) {
    if (navigationCallback_) {
        return navigationCallback_(url);
    }
    return true;
}

std::string WebView::Impl::onDownloadRequest(const WebViewDownloadRequest& request) {
    if (downloadCallback_) {
        return downloadCallback_(request);
    }
    // No callback set - deny downloads by default
    return "";
}

void WebView::Impl::onDownloadProgress(const WebViewDownloadProgress& progress) {
    if (downloadProgressCallback_) {
        downloadProgressCallback_(progress);
    }
}

void WebView::Impl::resolveInvoke(int requestId, const std::string& result, const std::string& error) {
    if (!webView_) return;

    // Escape strings for JavaScript
    auto escapeJS = [](const std::string& s) -> std::string {
        std::string escaped;
        escaped.reserve(s.size() * 2);
        for (char c : s) {
            switch (c) {
                case '\\': escaped += "\\\\"; break;
                case '"': escaped += "\\\""; break;
                case '\n': escaped += "\\n"; break;
                case '\r': escaped += "\\r"; break;
                case '\t': escaped += "\\t"; break;
                default: escaped += c; break;
            }
        }
        return escaped;
    };

    std::string js;
    if (error.empty()) {
        // Parse result as JSON if possible, otherwise wrap as string
        js = "mgfx._resolve(" + std::to_string(requestId) + ", " + result + ", null);";
    } else {
        js = "mgfx._resolve(" + std::to_string(requestId) + ", null, \"" + escapeJS(error) + "\");";
    }

    evaluateJS(js, nullptr);
}

} // namespace mgfx

#endif // __APPLE__
#endif // MGFX_HAS_WEBVIEW
