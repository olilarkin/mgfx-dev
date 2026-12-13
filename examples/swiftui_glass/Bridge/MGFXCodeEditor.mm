#import "MGFXCodeEditor.h"
#include <mgfx/mgfx_webview.h>

// Pass strings as JSON values, never by interpolating code into quoted JS.
static std::string jsonString(NSString* value) {
    NSData* data = [NSJSONSerialization dataWithJSONObject:@[value] options:0 error:nil];
    NSString* json = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
    return std::string(json.UTF8String) + "[0]";
}

@implementation MGFXCodeEditor {
    std::unique_ptr<mgfx::WebView> _webview;
    void (^_messageHandler)(NSString*);
}
@synthesize messageHandler = _messageHandler;
- (instancetype)initWithView:(void*)view root:(NSString*)root width:(float)width height:(float)height {
    if (!(self = [super init])) return nil;
    mgfx::WebViewConfig config;
    config.opaque = false;
    config.enableDevTools = true;
    config.customUrlScheme = "mgfx";
    config.webRoot = root.UTF8String;
    _webview = std::make_unique<mgfx::WebView>(config);
    _webview->setMessageCallback([self](const std::string& message) {
        if (_messageHandler) _messageHandler([NSString stringWithUTF8String:message.c_str()]);
    });
    _webview->setReadyCallback([self] {
        // localhost keeps relative module/assets URLs within the same root.
        _webview->loadURL("mgfx://localhost/editor.html?embedded=1");
    });
    _webview->setNavigationCallback([](const std::string& url) {
        return url.starts_with("mgfx://localhost/");
    });
    if (!_webview->open(view, 0, 0, width, height)) { [self release]; return nil; }
    return self;
}
- (void)resizeWidth:(float)width height:(float)height {
    _webview->setBounds(0, 0, width, height);
}
- (void)setSource:(NSString*)source path:(NSString*)path {
    _webview->evaluateJS("setContent(" + jsonString(source) + ", " + jsonString(path) + ")");
}
- (void)setAutoApply:(BOOL)enabled {
    _webview->evaluateJS(enabled ? "setAutoApply(true)" : "setAutoApply(false)");
}
- (void)setRuntimeError:(NSString*)error appliedSource:(NSString*)source {
    _webview->evaluateJS("setRuntimeError(" + jsonString(error) + ", " + jsonString(source) + ")");
}
- (void)dealloc {
    _webview.reset();
    [_messageHandler release];
    [super dealloc];
}
@end
