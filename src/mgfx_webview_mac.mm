/**
 * @file mgfx_webview_mac.mm
 * @brief macOS WebView implementation using WKWebView
 */

#import "mgfx_webview_mac.h"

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

} // anonymous namespace

// =============================================================================
// MGFXWebView - Custom WKWebView subclass
// =============================================================================

@interface MGFXWebView : WKWebView
@property (nonatomic, assign) BOOL interactionEnabled;
@end

@implementation MGFXWebView

- (instancetype)initWithFrame:(NSRect)frame configuration:(WKWebViewConfiguration*)configuration {
    self = [super initWithFrame:frame configuration:configuration];
    if (self) {
        _interactionEnabled = YES;
    }
    return self;
}

- (NSView*)hitTest:(NSPoint)point {
    if (!_interactionEnabled) {
        return nil;
    }
    return [super hitTest:point];
}

// Pass through system keyboard shortcuts (Cmd+Q, Cmd+W, etc.)
- (BOOL)performKeyEquivalent:(NSEvent*)event {
    if (event.modifierFlags & NSEventModifierFlagCommand) {
        NSString* chars = event.charactersIgnoringModifiers;
        if ([chars isEqualToString:@"q"] || [chars isEqualToString:@"w"] ||
            [chars isEqualToString:@"m"] || [chars isEqualToString:@"h"]) {
            // Let the app handle Cmd+Q (quit), Cmd+W (close), Cmd+M (minimize), Cmd+H (hide)
            return NO;
        }
    }
    return [super performKeyEquivalent:event];
}

// Filter context menu to remove items like "Reload", "Back", etc.
- (void)willOpenMenu:(NSMenu*)menu withEvent:(NSEvent*)event {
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

    [super willOpenMenu:menu withEvent:event];
}

@end

// =============================================================================
// MGFXScriptMessageHandler - Handles JS -> C++ messages
// =============================================================================

@interface MGFXScriptMessageHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, assign) mgfx::WebView::Impl* impl;
@end

@implementation MGFXScriptMessageHandler

- (void)userContentController:(WKUserContentController*)userContentController
      didReceiveScriptMessage:(WKScriptMessage*)message {
    if (!_impl) return;

    NSString* body = message.body;
    if (![body isKindOfClass:[NSString class]]) {
        NSData* jsonData = [NSJSONSerialization dataWithJSONObject:message.body options:0 error:nil];
        body = [[NSString alloc] initWithData:jsonData encoding:NSUTF8StringEncoding];
    }

    std::string bodyStr = body ? [body UTF8String] : "";

    if ([message.name isEqualToString:@"mgfxMessage"]) {
        _impl->onMessage(bodyStr);
    } else if ([message.name isEqualToString:@"mgfxInvoke"]) {
        // Parse the invoke request
        NSData* data = [body dataUsingEncoding:NSUTF8StringEncoding];
        NSDictionary* json = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (json) {
            int requestId = [json[@"id"] intValue];
            NSString* method = json[@"method"];
            NSData* argsData = [NSJSONSerialization dataWithJSONObject:json[@"args"] ?: @{} options:0 error:nil];
            NSString* args = [[NSString alloc] initWithData:argsData encoding:NSUTF8StringEncoding];
            _impl->onInvoke(requestId, method ? [method UTF8String] : "", args ? [args UTF8String] : "{}");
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
            _impl->onKeyEvent(event);
        }
    }
}

@end

// =============================================================================
// MGFXURLSchemeHandler - Custom URL scheme handler for local files
// =============================================================================

@interface MGFXURLSchemeHandler : NSObject <WKURLSchemeHandler>
@property (nonatomic, copy) NSString* webRoot;
@end

@implementation MGFXURLSchemeHandler

- (void)webView:(WKWebView*)webView startURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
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
        if (_webRoot.length > 0) {
            filePath = [_webRoot stringByAppendingPathComponent:path];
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

- (void)webView:(WKWebView*)webView stopURLSchemeTask:(id<WKURLSchemeTask>)urlSchemeTask {
    // Nothing to clean up
}

@end

// =============================================================================
// MGFXWebViewDelegate - Navigation and UI delegate
// =============================================================================

@interface MGFXWebViewDelegate : NSObject <WKNavigationDelegate, WKUIDelegate>
@property (nonatomic, assign) mgfx::WebView::Impl* impl;
@end

@implementation MGFXWebViewDelegate

// MARK: - WKNavigationDelegate

- (void)webView:(WKWebView*)webView didFinishNavigation:(WKNavigation*)navigation {
    if (_impl) {
        _impl->onContentLoaded();
    }
}

- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationAction:(WKNavigationAction*)navigationAction
                    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    NSURL* url = navigationAction.request.URL;
    std::string urlStr = url.absoluteString ? [url.absoluteString UTF8String] : "";

    if (_impl && !_impl->shouldAllowNavigation(urlStr)) {
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }

    decisionHandler(WKNavigationActionPolicyAllow);
}

// MARK: - WKUIDelegate

- (WKWebView*)webView:(WKWebView*)webView
    createWebViewWithConfiguration:(WKWebViewConfiguration*)configuration
               forNavigationAction:(WKNavigationAction*)navigationAction
                    windowFeatures:(WKWindowFeatures*)windowFeatures {
    // Open links targeting new windows in the default browser
    NSURL* url = navigationAction.request.URL;
    if (url) {
        [[NSWorkspace sharedWorkspace] openURL:url];
    }
    return nil;
}

@end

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

        // Create configuration
        WKWebViewConfiguration* config = [[WKWebViewConfiguration alloc] init];
        WKUserContentController* controller = [[WKUserContentController alloc] init];

        // Create and register message handler
        MGFXScriptMessageHandler* msgHandler = [[MGFXScriptMessageHandler alloc] init];
        msgHandler.impl = this;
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
            MGFXURLSchemeHandler* schemeHandler = [[MGFXURLSchemeHandler alloc] init];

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
            schemeHandler.webRoot = [NSString stringWithUTF8String:webRoot.c_str()];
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
        MGFXWebView* webView = [[MGFXWebView alloc] initWithFrame:frame configuration:config];
        webView_ = (void*)CFBridgingRetain(webView);

        // Transparency
        if (!config_.opaque) {
            [webView setValue:@NO forKey:@"drawsBackground"];
        }

        // Note: Don't set pageZoom to display scale - WKWebView handles Retina automatically
        (void)scale;

        // Create and set delegates
        MGFXWebViewDelegate* delegate = [[MGFXWebViewDelegate alloc] init];
        delegate.impl = this;
        delegate_ = (void*)CFBridgingRetain(delegate);

        webView.navigationDelegate = delegate;
        webView.UIDelegate = delegate;

        // Auto-resize with parent
        webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

        // Add to parent view
        [parent addSubview:webView];

        // Fire ready callback
        onReady();

        return true;
    }
}

void WebView::Impl::close() {
    @autoreleasepool {
        if (webView_) {
            MGFXWebView* webView = (MGFXWebView*)CFBridgingRelease(webView_);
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
            MGFXWebViewDelegate* delegate = (MGFXWebViewDelegate*)CFBridgingRelease(delegate_);
            delegate.impl = nullptr;
            delegate_ = nullptr;
        }

        if (messageHandler_) {
            MGFXScriptMessageHandler* handler = (MGFXScriptMessageHandler*)CFBridgingRelease(messageHandler_);
            handler.impl = nullptr;
            messageHandler_ = nullptr;
        }

        if (schemeHandler_) {
            CFBridgingRelease(schemeHandler_);
            schemeHandler_ = nullptr;
        }
    }
}

void WebView::Impl::hide(bool hidden) {
    if (webView_) {
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
        webView.hidden = hidden;
    }
}

void WebView::Impl::setBounds(float x, float y, float w, float h, float /*scale*/) {
    if (webView_) {
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
        NSView* parent = webView.superview;
        if (parent) {
            NSRect frame = NSMakeRect(x, parent.bounds.size.height - y - h, w, h);
            webView.frame = frame;
        }
    }
}

void WebView::Impl::loadHTML(const std::string& html) {
    if (webView_) {
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
        NSString* htmlStr = [NSString stringWithUTF8String:html.c_str()];
        [webView loadHTMLString:htmlStr baseURL:nil];
    }
}

void WebView::Impl::loadURL(const std::string& url) {
    if (webView_) {
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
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
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
        [webView reload];
    }
}

void WebView::Impl::evaluateJS(const std::string& script, JsResultCallback callback) {
    if (webView_) {
        MGFXWebView* webView = (__bridge MGFXWebView*)webView_;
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
