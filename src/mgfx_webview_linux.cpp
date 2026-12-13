/**
 * @file mgfx_webview_linux.cpp
 * @brief Linux WebView implementation using WebKitGTK, rendered offscreen
 *
 * See mgfx_webview_linux.h. GTK runs on the thread that renders the parent
 * window (the main thread for Context::run()); its main loop is pumped once
 * per frame from the WebView's layer.
 */

#include "mgfx_webview_linux.h"

#ifdef MGFX_HAS_WEBVIEW
#if defined(__linux__)

#include "mgfx_events.h"
#include "mgfx_log.h"
#include "mgfx_window.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSamplingOptions.h"
#include "include/gpu/graphite/Image.h"

#include <SDL3/SDL.h>
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <unordered_set>

namespace mgfx {

namespace {

constexpr const char* kImplKey = "mgfx-webview-impl";

const char* const kInjectedJS = R"JS(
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

    // Clipboard. WebKitGTK's own clipboard doesn't work from an offscreen
    // window (copying empties it, pasting crashes), so MGFX handles the
    // shortcuts with these and keeps the text in SDL's clipboard.
    function _copy(cut) {
        var el = document.activeElement || document.body;
        var data = new DataTransfer();
        var ev = new ClipboardEvent(cut ? 'cut' : 'copy', { clipboardData: data, bubbles: true, cancelable: true });
        var text = '';
        if (el.dispatchEvent(ev)) {
            if ((el.tagName === 'INPUT' || el.tagName === 'TEXTAREA') && typeof el.selectionStart === 'number') {
                text = el.value.substring(el.selectionStart, el.selectionEnd);
            } else {
                text = String(window.getSelection());
            }
            if (cut && text) document.execCommand('delete');
        } else {
            text = data.getData('text/plain');
        }
        return text;
    }
    function _paste(text) {
        var el = document.activeElement || document.body;
        var data = new DataTransfer();
        data.setData('text/plain', text);
        var ev = new ClipboardEvent('paste', { clipboardData: data, bubbles: true, cancelable: true });
        if (el.dispatchEvent(ev)) document.execCommand('insertText', false, text);
    }

    return { send: send, invoke: invoke, _resolve: _resolve, _copy: _copy, _paste: _paste };
})();

// Page scripts' clipboard calls go through MGFX too
(function() {
    var clipboard = {
        writeText: function(text) { return mgfx.invoke('__mgfxClipboardWrite', { text: String(text) }).then(function() {}); },
        readText: function() { return mgfx.invoke('__mgfxClipboardRead', {}).then(function(r) { return r.text; }); }
    };
    try { Object.defineProperty(navigator, 'clipboard', { value: clipboard, configurable: true }); } catch (e) {}
    var execCommand = document.execCommand.bind(document);
    document.execCommand = function(command, showUI, value) {
        var c = String(command).toLowerCase();
        if (c === 'copy' || c === 'cut') {
            mgfx.invoke('__mgfxClipboardWrite', { text: mgfx._copy(c === 'cut') });
            return true;
        }
        if (c === 'paste') return false;
        return execCommand(command, showUI, value);
    };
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

// A JavaScript string literal (also valid JSON) holding the text
std::string jsString(const std::string& text) {
    std::string out = "\"";
    out.reserve(text.size() + 2);
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else if (c == 0xE2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
                           (static_cast<unsigned char>(text[i + 2]) == 0xA8 || static_cast<unsigned char>(text[i + 2]) == 0xA9)) {
                    // U+2028/U+2029 end a line in older JavaScript
                    out += static_cast<unsigned char>(text[i + 2]) == 0xA8 ? "\\u2028" : "\\u2029";
                    i += 2;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += "\"";
    return out;
}

const char* mimeTypeForPath(const std::string& path) {
    static const std::unordered_map<std::string, const char*> types = {
        {"html", "text/html"}, {"htm", "text/html"}, {"css", "text/css"},
        {"js", "application/javascript"}, {"mjs", "application/javascript"},
        {"json", "application/json"}, {"xml", "application/xml"}, {"svg", "image/svg+xml"},
        {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"},
        {"gif", "image/gif"}, {"webp", "image/webp"}, {"ico", "image/x-icon"},
        {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}, {"otf", "font/otf"},
        {"eot", "application/vnd.ms-fontobject"}, {"mp3", "audio/mpeg"}, {"wav", "audio/wav"},
        {"mp4", "video/mp4"}, {"webm", "video/webm"}, {"pdf", "application/pdf"},
        {"txt", "text/plain"}, {"wasm", "application/wasm"},
    };
    auto dot = path.find_last_of('.');
    if (dot != std::string::npos) {
        std::string ext = path.substr(dot + 1);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (auto it = types.find(ext); it != types.end()) return it->second;
    }
    return "application/octet-stream";
}

WebView::Impl* implFor(WebKitWebView* webView) {
    return webView ? static_cast<WebView::Impl*>(g_object_get_data(G_OBJECT(webView), kImplKey)) : nullptr;
}

std::string jsValueToString(JSCValue* value) {
    if (!value || jsc_value_is_undefined(value) || jsc_value_is_null(value)) return "";
    gchar* str = jsc_value_is_string(value) ? jsc_value_to_string(value) : jsc_value_to_json(value, 0);
    std::string result = str ? str : "";
    g_free(str);
    return result;
}

// GTK and WebKit setup shared by every WebView ----------------------------------

bool ensureGtk() {
    static int state = 0;  // 0 = not tried, 1 = ok, -1 = failed
    if (state == 0) {
        gtk_disable_setlocale();  // leave the app's locale (number formatting, ...) alone
        state = gtk_init_check(nullptr, nullptr) ? 1 : -1;
        if (state < 0) log::error("WebView: GTK could not be initialized (no display?)");
    }
    return state > 0;
}

// Runs whatever GTK and WebKit have queued, without blocking
void pumpGtk() {
    for (int i = 0; i < 64 && g_main_context_iteration(nullptr, FALSE); ++i) {}
}

void onSchemeRequest(WebKitURISchemeRequest* request, gpointer) {
    WebView::Impl* impl = implFor(webkit_uri_scheme_request_get_web_view(request));
    auto fail = [request](const char* message) {
        GError* error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_FOUND, message);
        webkit_uri_scheme_request_finish_error(request, error);
        g_error_free(error);
    };
    if (!impl) {
        fail("No WebView for this request");
        return;
    }

    // mgfx://index.html (the file is the host), mgfx:///dir/file.html and
    // mgfx://localhost/dir/file.html (the file is the path), as on macOS
    std::string uri = webkit_uri_scheme_request_get_uri(request);
    auto sep = uri.find("://");
    std::string rest = sep == std::string::npos ? uri : uri.substr(sep + 3);
    rest = rest.substr(0, rest.find_first_of("?#"));
    std::string host = rest.substr(0, rest.find('/'));
    std::string path = rest.find('/') == std::string::npos ? "" : rest.substr(rest.find('/') + 1);
    std::string relative = path.empty() ? host : path;

    gchar* unescaped = g_uri_unescape_string(relative.c_str(), nullptr);
    relative = unescaped ? unescaped : relative;
    g_free(unescaped);

    if (relative.find("..") != std::string::npos) {
        fail("Path outside the web root");
        return;
    }

    std::string filePath = impl->webRoot().empty() ? relative : impl->webRoot() + "/" + relative;
    gchar* contents = nullptr;
    gsize length = 0;
    if (!g_file_get_contents(filePath.c_str(), &contents, &length, nullptr)) {
        log::warn("[WebView] File not found: {}", filePath);
        fail("File not found");
        return;
    }

    GInputStream* stream = g_memory_input_stream_new_from_data(contents, static_cast<gssize>(length), g_free);
    WebKitURISchemeResponse* response = webkit_uri_scheme_response_new(stream, static_cast<gint64>(length));
    webkit_uri_scheme_response_set_content_type(response, mimeTypeForPath(filePath));
    // Pages loaded from the scheme can fetch() their own files
    SoupMessageHeaders* headers = soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
    soup_message_headers_append(headers, "Access-Control-Allow-Origin", "*");
    webkit_uri_scheme_response_set_http_headers(response, headers);  // takes the headers
    webkit_uri_scheme_request_finish_with_response(request, response);
    g_object_unref(response);
    g_object_unref(stream);
}

void registerScheme(const std::string& scheme) {
    static std::unordered_set<std::string> registered;
    if (scheme.empty() || registered.count(scheme)) return;
    registered.insert(scheme);
    WebKitWebContext* context = webkit_web_context_get_default();
    webkit_web_context_register_uri_scheme(context, scheme.c_str(), onSchemeRequest, nullptr, nullptr);
    WebKitSecurityManager* security = webkit_web_context_get_security_manager(context);
    webkit_security_manager_register_uri_scheme_as_secure(security, scheme.c_str());
    webkit_security_manager_register_uri_scheme_as_cors_enabled(security, scheme.c_str());
}

// Downloads ----------------------------------------------------------------------

struct DownloadState {
    std::string url;
    std::string destination;
};

WebView::Impl* implForDownload(WebKitDownload* download) {
    return implFor(webkit_download_get_web_view(download));
}

DownloadState* downloadState(WebKitDownload* download) {
    return static_cast<DownloadState*>(g_object_get_data(G_OBJECT(download), "mgfx-download"));
}

gboolean onDecideDestination(WebKitDownload* download, gchar* suggestedFilename, gpointer) {
    WebView::Impl* impl = implForDownload(download);
    if (!impl) {
        webkit_download_cancel(download);
        return TRUE;
    }
    WebViewDownloadRequest request;
    if (WebKitURIRequest* req = webkit_download_get_request(download)) {
        request.url = webkit_uri_request_get_uri(req);
    }
    request.suggestedFilename = suggestedFilename ? suggestedFilename : "";
    if (WebKitURIResponse* response = webkit_download_get_response(download)) {
        if (const char* mime = webkit_uri_response_get_mime_type(response)) request.mimeType = mime;
        guint64 length = webkit_uri_response_get_content_length(response);
        request.expectedSize = length > 0 ? static_cast<int64_t>(length) : -1;
    }

    std::string destination = impl->onDownloadRequest(request);
    if (destination.empty()) {
        webkit_download_cancel(download);
        return TRUE;
    }
    std::error_code ec;
    std::filesystem::remove(destination, ec);
    destination = std::filesystem::absolute(destination, ec).string();

    auto* state = new DownloadState{request.url, destination};
    g_object_set_data_full(G_OBJECT(download), "mgfx-download", state,
                           [](gpointer p) { delete static_cast<DownloadState*>(p); });
#if WEBKIT_CHECK_VERSION(2, 40, 0)
    webkit_download_set_destination(download, destination.c_str());
#else
    gchar* destUri = g_filename_to_uri(destination.c_str(), nullptr, nullptr);
    webkit_download_set_destination(download, destUri);
    g_free(destUri);
#endif
    return TRUE;
}

void reportDownload(WebKitDownload* download, bool complete, const std::string& error) {
    WebView::Impl* impl = implForDownload(download);
    DownloadState* state = downloadState(download);
    if (!impl || !state) return;
    WebViewDownloadProgress progress;
    progress.url = state->url;
    progress.destinationPath = state->destination;
    progress.bytesReceived = static_cast<int64_t>(webkit_download_get_received_data_length(download));
    if (WebKitURIResponse* response = webkit_download_get_response(download)) {
        guint64 length = webkit_uri_response_get_content_length(response);
        progress.totalBytes = length > 0 ? static_cast<int64_t>(length) : -1;
    }
    progress.complete = complete;
    progress.error = error;
    impl->onDownloadProgress(progress);
}

void onDownloadStarted(WebKitWebContext*, WebKitDownload* download, gpointer) {
    g_signal_connect(download, "decide-destination", G_CALLBACK(onDecideDestination), nullptr);
    g_signal_connect(download, "received-data", G_CALLBACK(+[](WebKitDownload* d, guint64, gpointer) {
        reportDownload(d, false, "");
    }), nullptr);
    g_signal_connect(download, "failed", G_CALLBACK(+[](WebKitDownload* d, GError* error, gpointer) {
        // A download the app denied is cancelled, which is not worth reporting
        if (g_error_matches(error, WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER)) return;
        reportDownload(d, true, error && error->message ? error->message : "Download failed");
        if (DownloadState* state = downloadState(d)) state->url.clear();  // "finished" follows
    }), nullptr);
    g_signal_connect(download, "finished", G_CALLBACK(+[](WebKitDownload* d, gpointer) {
        DownloadState* state = downloadState(d);
        if (state && !state->url.empty()) reportDownload(d, true, "");
    }), nullptr);
}

void ensureDownloadHandler() {
    static bool connected = false;
    if (connected) return;
    connected = true;
    g_signal_connect(webkit_web_context_get_default(), "download-started", G_CALLBACK(onDownloadStarted), nullptr);
}

// Signal handlers for one WebView -------------------------------------------------

void onLoadChanged(WebKitWebView* webView, WebKitLoadEvent event, gpointer) {
    if (event == WEBKIT_LOAD_FINISHED) {
        if (auto* impl = implFor(webView)) impl->onContentLoaded();
    }
}

gboolean onDecidePolicy(WebKitWebView* webView, WebKitPolicyDecision* decision,
                        WebKitPolicyDecisionType type, gpointer) {
    WebView::Impl* impl = implFor(webView);
    if (!impl) return FALSE;

    switch (type) {
        case WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION: {
            WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
                WEBKIT_NAVIGATION_POLICY_DECISION(decision));
            WebKitURIRequest* request = webkit_navigation_action_get_request(action);
            std::string url = request ? webkit_uri_request_get_uri(request) : "";
            if (!impl->shouldAllowNavigation(url)) {
                webkit_policy_decision_ignore(decision);
                return TRUE;
            }
            return FALSE;
        }
        case WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION: {
            // Links that target a new window open in the default browser
            WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
                WEBKIT_NAVIGATION_POLICY_DECISION(decision));
            WebKitURIRequest* request = webkit_navigation_action_get_request(action);
            if (request) SDL_OpenURL(webkit_uri_request_get_uri(request));
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
        case WEBKIT_POLICY_DECISION_TYPE_RESPONSE: {
            auto* responseDecision = WEBKIT_RESPONSE_POLICY_DECISION(decision);
            bool download = !webkit_response_policy_decision_is_mime_type_supported(responseDecision);
            if (!download) {
                WebKitURIResponse* response = webkit_response_policy_decision_get_response(responseDecision);
                if (SoupMessageHeaders* headers = response ? webkit_uri_response_get_http_headers(response) : nullptr) {
                    const char* disposition = soup_message_headers_get_one(headers, "Content-Disposition");
                    if (disposition) {
                        std::string d = disposition;
                        std::transform(d.begin(), d.end(), d.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                        download = d.find("attachment") != std::string::npos;
                    }
                }
            }
            if (download) {
                webkit_policy_decision_download(decision);
                return TRUE;
            }
            return FALSE;
        }
        default:
            return FALSE;
    }
}

// A script message channel (mgfxMessage, ...) of one WebView
struct ScriptChannel {
    WebView::Impl* impl;
    std::string name;
};

void onScriptMessageReceived(WebKitUserContentManager*, WebKitJavascriptResult* result, gpointer data) {
    auto* channel = static_cast<ScriptChannel*>(data);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    JSCValue* value = webkit_javascript_result_get_js_value(result);
    G_GNUC_END_IGNORE_DEPRECATIONS
    channel->impl->onScriptMessage(channel->name, jsValueToString(value));
}

// SDL key -> GDK keyval for the keys that don't type text
unsigned keyvalForSdlKey(SDL_Keycode key, bool shift) {
    switch (key) {
        case SDLK_RETURN: return GDK_KEY_Return;
        case SDLK_KP_ENTER: return GDK_KEY_KP_Enter;
        case SDLK_BACKSPACE: return GDK_KEY_BackSpace;
        case SDLK_TAB: return shift ? GDK_KEY_ISO_Left_Tab : GDK_KEY_Tab;
        case SDLK_ESCAPE: return GDK_KEY_Escape;
        case SDLK_DELETE: return GDK_KEY_Delete;
        case SDLK_INSERT: return GDK_KEY_Insert;
        case SDLK_HOME: return GDK_KEY_Home;
        case SDLK_END: return GDK_KEY_End;
        case SDLK_PAGEUP: return GDK_KEY_Page_Up;
        case SDLK_PAGEDOWN: return GDK_KEY_Page_Down;
        case SDLK_LEFT: return GDK_KEY_Left;
        case SDLK_RIGHT: return GDK_KEY_Right;
        case SDLK_UP: return GDK_KEY_Up;
        case SDLK_DOWN: return GDK_KEY_Down;
        case SDLK_F1: return GDK_KEY_F1;
        case SDLK_F2: return GDK_KEY_F2;
        case SDLK_F3: return GDK_KEY_F3;
        case SDLK_F4: return GDK_KEY_F4;
        case SDLK_F5: return GDK_KEY_F5;
        case SDLK_F6: return GDK_KEY_F6;
        case SDLK_F7: return GDK_KEY_F7;
        case SDLK_F8: return GDK_KEY_F8;
        case SDLK_F9: return GDK_KEY_F9;
        case SDLK_F10: return GDK_KEY_F10;
        case SDLK_F11: return GDK_KEY_F11;
        case SDLK_F12: return GDK_KEY_F12;
        case SDLK_LSHIFT: return GDK_KEY_Shift_L;
        case SDLK_RSHIFT: return GDK_KEY_Shift_R;
        case SDLK_LCTRL: return GDK_KEY_Control_L;
        case SDLK_RCTRL: return GDK_KEY_Control_R;
        case SDLK_LALT: return GDK_KEY_Alt_L;
        case SDLK_RALT: return GDK_KEY_Alt_R;
        case SDLK_LGUI: return GDK_KEY_Super_L;
        case SDLK_RGUI: return GDK_KEY_Super_R;
        default: return 0;
    }
}

bool isTextKey(SDL_Keycode key) {
    return key >= 0x20 && key < 0x7F;  // printable ASCII; these arrive as text input
}

GdkDevice* pointerDevice() {
    return gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default()));
}

GdkDevice* keyboardDevice() {
    return gdk_seat_get_keyboard(gdk_display_get_default_seat(gdk_display_get_default()));
}

} // namespace

// =============================================================================
// WebView::Impl
// =============================================================================

WebView::Impl::Impl(const WebViewConfig& config)
    : config_(config)
{
    webRoot_ = config_.webRoot;
    if (!webRoot_.empty() && webRoot_[0] != '/') {
        // Relative to the executable, as on macOS
        if (const char* base = SDL_GetBasePath()) {
            webRoot_ = std::string(base) + webRoot_;
        }
    }
    while (webRoot_.size() > 1 && webRoot_.back() == '/') webRoot_.pop_back();
}

WebView::Impl::~Impl() {
    close();
}

bool WebView::Impl::open(void* parentView, float x, float y, float w, float h, float /*scale*/) {
    if (webView_) return false;

    window_ = Window::fromSdlWindow(static_cast<SDL_Window*>(parentView));
    if (!window_) {
        log::error("WebView: open() needs the parent's SDL_Window* on Linux");
        return false;
    }
    if (!ensureGtk()) return false;

    registerScheme(config_.customUrlScheme);
    ensureDownloadHandler();

    WebKitUserContentManager* contentManager = webkit_user_content_manager_new();
    for (const char* channel : {"mgfxMessage", "mgfxInvoke", "mgfxKey"}) {
        webkit_user_content_manager_register_script_message_handler(contentManager, channel);
        std::string signal = std::string("script-message-received::") + channel;
        g_signal_connect_data(contentManager, signal.c_str(), G_CALLBACK(onScriptMessageReceived),
                              new ScriptChannel{this, channel},
                              [](gpointer data, GClosure*) { delete static_cast<ScriptChannel*>(data); },
                              GConnectFlags(0));
    }
    WebKitUserScript* script = webkit_user_script_new(kInjectedJS, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                                                      WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(contentManager, script);
    webkit_user_script_unref(script);

    webView_ = WEBKIT_WEB_VIEW(webkit_web_view_new_with_user_content_manager(contentManager));
    g_object_unref(contentManager);  // the view holds it
    g_object_set_data(G_OBJECT(webView_), kImplKey, this);

    WebKitSettings* settings = webkit_web_view_get_settings(webView_);
    // An offscreen window has no GL context, so WebKit has to paint in software
    webkit_settings_set_hardware_acceleration_policy(settings, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
    webkit_settings_set_enable_developer_extras(settings, config_.enableDevTools);
    webkit_settings_set_javascript_can_access_clipboard(settings, TRUE);
    webkit_settings_set_enable_write_console_messages_to_stdout(settings, config_.enableDevTools);

    GdkRGBA background;
    if (config_.opaque) {
        background = {((config_.backgroundColor >> 16) & 0xFF) / 255.0,
                      ((config_.backgroundColor >> 8) & 0xFF) / 255.0,
                      (config_.backgroundColor & 0xFF) / 255.0, 1.0};
    } else {
        background = {0, 0, 0, 0};
    }
    webkit_web_view_set_background_color(webView_, &background);

    g_signal_connect(webView_, "load-changed", G_CALLBACK(onLoadChanged), nullptr);
    g_signal_connect(webView_, "decide-policy", G_CALLBACK(onDecidePolicy), nullptr);
    // GTK menus (the context menu, <select> lists) can't open from an offscreen window
    g_signal_connect(webView_, "context-menu", G_CALLBACK(+[](WebKitWebView*, WebKitContextMenu*, GdkEvent*,
                                                              WebKitHitTestResult*, gpointer) -> gboolean {
        return TRUE;
    }), nullptr);
    g_signal_connect(webView_, "mouse-target-changed", G_CALLBACK(+[](WebKitWebView* wv, WebKitHitTestResult* hit,
                                                                       guint, gpointer) {
        if (auto* impl = implFor(wv)) {
            impl->onPointerTargetChanged(webkit_hit_test_result_context_is_link(hit),
                                         webkit_hit_test_result_context_is_editable(hit));
        }
    }), nullptr);

    offscreen_ = gtk_offscreen_window_new();
    gtk_container_add(GTK_CONTAINER(offscreen_), GTK_WIDGET(webView_));
    g_signal_connect(offscreen_, "damage-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer data) -> gboolean {
        static_cast<WebView::Impl*>(data)->onDamage();
        return FALSE;
    }), this);

    x_ = x; y_ = y; w_ = w; h_ = h;
    applySize();
    gtk_widget_show_all(offscreen_);

    layerId_ = window_->addLayer([this](SkCanvas* canvas) { draw(canvas); },
                                 [this](const Event& event) { return handleEvent(event); },
                                 [this] { onWindowDestroyed(); });

    if (readyCallback_) readyCallback_();
    return true;
}

void WebView::Impl::close() {
    if (window_ && layerId_) {
        window_->removeLayer(layerId_);
    }
    layerId_ = 0;
    if (focused_) setFocused(false);

    if (snapshotCancel_) {
        g_cancellable_cancel(G_CANCELLABLE(snapshotCancel_));
        snapshotCancel_ = nullptr;
    }
    snapshotPending_ = false;
    if (webView_) {
        g_object_set_data(G_OBJECT(webView_), kImplKey, nullptr);
        webkit_web_view_stop_loading(webView_);
        // Messages already queued must not reach this Impl
        WebKitUserContentManager* contentManager = webkit_web_view_get_user_content_manager(webView_);
        g_signal_handlers_disconnect_matched(contentManager, G_SIGNAL_MATCH_DETAIL, 0,
                                             g_quark_from_static_string("mgfxMessage"), nullptr, nullptr, nullptr);
        g_signal_handlers_disconnect_matched(contentManager, G_SIGNAL_MATCH_DETAIL, 0,
                                             g_quark_from_static_string("mgfxInvoke"), nullptr, nullptr, nullptr);
        g_signal_handlers_disconnect_matched(contentManager, G_SIGNAL_MATCH_DETAIL, 0,
                                             g_quark_from_static_string("mgfxKey"), nullptr, nullptr, nullptr);
        for (const char* channel : {"mgfxMessage", "mgfxInvoke", "mgfxKey"}) {
            webkit_user_content_manager_unregister_script_message_handler(contentManager, channel);
        }
        webView_ = nullptr;
    }
    if (offscreen_) {
        gtk_widget_destroy(offscreen_);  // destroys the WebKitWebView too
        offscreen_ = nullptr;
    }
    image_.reset();
    pixels_.clear();
    window_ = nullptr;
}

void WebView::Impl::onWindowDestroyed() {
    // The WebView stays usable (loading, scripts) but is no longer drawn
    window_ = nullptr;
    layerId_ = 0;
    focused_ = false;
    pointerInside_ = false;
    buttonsHeld_ = 0;
}

void WebView::Impl::hide(bool hidden) {
    hidden_ = hidden;
    if (hidden && focused_) setFocused(false);
    if (window_) window_->invalidate();
}

void WebView::Impl::setBounds(float x, float y, float w, float h, float /*scale*/) {
    x_ = x; y_ = y; w_ = w; h_ = h;
    applySize();
}

float WebView::Impl::pixelScale() const {
    if (!window_ || window_->width() <= 0) return 1.0f;
    float s = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->width());
    return s > 0.0f ? s : 1.0f;
}

void WebView::Impl::applySize() {
    if (!webView_) return;
    scale_ = pixelScale();
    gdkScale_ = std::max(1, gtk_widget_get_scale_factor(GTK_WIDGET(webView_)));
    // WebKit renders at the widget's size times GDK's scale. Size the widget
    // (and zoom the page by the same factor, so CSS pixels stay logical
    // pixels) to make that the window's pixel size for these bounds.
    zoom_ = scale_ / static_cast<float>(gdkScale_);
    const int widgetW = std::max(1, static_cast<int>(std::lround(w_ * zoom_)));
    const int widgetH = std::max(1, static_cast<int>(std::lround(h_ * zoom_)));
    webkit_web_view_set_zoom_level(webView_, zoom_);
    gtk_widget_set_size_request(GTK_WIDGET(webView_), widgetW, widgetH);
    gtk_window_resize(GTK_WINDOW(offscreen_), widgetW, widgetH);
    dirty_ = true;
    if (window_) window_->invalidate();
}

void WebView::Impl::setPixels(cairo_surface_t* surface) {
    cairo_surface_flush(surface);
    const int w = cairo_image_surface_get_width(surface);
    const int h = cairo_image_surface_get_height(surface);
    const int stride = cairo_image_surface_get_stride(surface);
    const uint8_t* data = cairo_image_surface_get_data(surface);
    if (!data || w <= 0 || h <= 0) return;

    pixelW_ = w;
    pixelH_ = h;
    pixels_.resize(static_cast<size_t>(w) * h * 4);
    for (int row = 0; row < h; ++row) {
        std::memcpy(pixels_.data() + static_cast<size_t>(row) * w * 4,
                    data + static_cast<size_t>(row) * stride, static_cast<size_t>(w) * 4);
    }
    // Cairo's ARGB32 is premultiplied BGRA in memory (little-endian)
    SkImageInfo info = SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType);
    image_ = SkImages::RasterFromData(info, SkData::MakeWithCopy(pixels_.data(), pixels_.size()),
                                      static_cast<size_t>(w) * 4);
    uploadNeeded_ = true;
    if (window_) window_->invalidate();
}

void WebView::Impl::captureNow() {
    GtkAllocation alloc;
    gtk_widget_get_allocation(GTK_WIDGET(webView_), &alloc);
    if (alloc.width <= 1 || alloc.height <= 1) return;  // not laid out yet

    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                          alloc.width * gdkScale_, alloc.height * gdkScale_);
    cairo_surface_set_device_scale(surface, gdkScale_, gdkScale_);
    cairo_t* cr = cairo_create(surface);
    gtk_widget_draw(GTK_WIDGET(webView_), cr);
    cairo_destroy(cr);
    setPixels(surface);
    cairo_surface_destroy(surface);
    dirty_ = false;
}

void WebView::Impl::requestSnapshot() {
    if (snapshotPending_) return;
    snapshotPending_ = true;
    dirty_ = false;  // damage from here on needs another snapshot
    GCancellable* cancel = g_cancellable_new();
    snapshotCancel_ = cancel;
    webkit_web_view_get_snapshot(
        webView_, WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_TRANSPARENT_BACKGROUND, cancel,
        [](GObject* source, GAsyncResult* result, gpointer data) {
            GError* error = nullptr;
            cairo_surface_t* surface = webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(source), result, &error);
            const bool cancelled = error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
            if (error) g_error_free(error);
            g_object_unref(G_CANCELLABLE(data));
            if (cancelled) {  // closed: the Impl may be gone
                if (surface) cairo_surface_destroy(surface);
                return;
            }
            WebView::Impl* impl = implFor(WEBKIT_WEB_VIEW(source));
            if (impl) {
                impl->snapshotPending_ = false;
                impl->snapshotCancel_ = nullptr;
                if (!surface) {
                    impl->dirty_ = true;  // try again next frame
                }
            }
            if (!surface) return;
            if (impl) {
                if (cairo_surface_get_type(surface) == CAIRO_SURFACE_TYPE_IMAGE) {
                    impl->setPixels(surface);
                } else {
                    double sx = 1, sy = 1;
                    cairo_surface_get_device_scale(surface, &sx, &sy);
                    // Copy into an image surface at the same pixel size
                    cairo_surface_t* image = cairo_image_surface_create(
                        CAIRO_FORMAT_ARGB32, std::max(1, static_cast<int>(std::lround(impl->w_ * impl->scale_))),
                        std::max(1, static_cast<int>(std::lround(impl->h_ * impl->scale_))));
                    cairo_t* cr = cairo_create(image);
                    cairo_scale(cr, sx, sy);
                    cairo_set_source_surface(cr, surface, 0, 0);
                    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
                    cairo_paint(cr);
                    cairo_destroy(cr);
                    impl->setPixels(image);
                    cairo_surface_destroy(image);
                }
            }
            cairo_surface_destroy(surface);
        },
        cancel);
}

void WebView::Impl::draw(SkCanvas* canvas) {
    pumpGtk();
    if (!webView_ || hidden_) return;

    if (std::fabs(pixelScale() - scale_) > 0.001f) applySize();
    if (dirty_) {
        if (config_.opaque) captureNow();
        else requestSnapshot();
    }
    // Graphite draws textures, not raster images
    if (uploadNeeded_ && image_ && canvas->recorder()) {
        if (auto texture = SkImages::TextureFromImage(canvas->recorder(), image_.get())) image_ = texture;
        uploadNeeded_ = false;
    }
    if (!image_) return;

    SkRect dst = SkRect::MakeXYWH(x_ * scale_, y_ * scale_, w_ * scale_, h_ * scale_);
    canvas->drawImageRect(image_, dst, SkSamplingOptions(SkFilterMode::kLinear));
}

void WebView::Impl::onDamage() {
    dirty_ = true;
    if (window_) window_->invalidate();
}

void WebView::Impl::onPointerTargetChanged(bool link, bool editable) {
    overLink_ = link;
    overEditable_ = editable;
    if (window_ && pointerInside_) {
        window_->setCursor(link ? CursorType::Hand : editable ? CursorType::IBeam : CursorType::Arrow);
    }
}

// -----------------------------------------------------------------------------
// Input
// -----------------------------------------------------------------------------

bool WebView::Impl::contains(float x, float y) const {
    return x >= x_ && y >= y_ && x < x_ + w_ && y < y_ + h_;
}

// Inside the bounds and, for a transparent view, over something it drew
bool WebView::Impl::hitsContent(float x, float y) const {
    if (!contains(x, y)) return false;
    if (config_.opaque || pixels_.empty()) return true;
    int px = std::clamp(static_cast<int>((x - x_) * scale_), 0, pixelW_ - 1);
    int py = std::clamp(static_cast<int>((y - y_) * scale_), 0, pixelH_ - 1);
    return pixels_[(static_cast<size_t>(py) * pixelW_ + px) * 4 + 3] != 0;
}

unsigned WebView::Impl::modifierState() const {
    unsigned state = 0;
    auto has = [this](KeyMod m) { return (sdlMods_ & static_cast<unsigned>(m)) != 0; };
    if (has(KeyMod::Shift)) state |= GDK_SHIFT_MASK;
    if (has(KeyMod::Ctrl)) state |= GDK_CONTROL_MASK;
    if (has(KeyMod::LAlt) || has(KeyMod::RAlt)) state |= GDK_MOD1_MASK;
    if (has(KeyMod::LGui) || has(KeyMod::RGui)) state |= GDK_SUPER_MASK;
    if (buttonsHeld_ & (1u << 1)) state |= GDK_BUTTON1_MASK;
    if (buttonsHeld_ & (1u << 2)) state |= GDK_BUTTON2_MASK;
    if (buttonsHeld_ & (1u << 3)) state |= GDK_BUTTON3_MASK;
    return state;
}

void WebView::Impl::setFocused(bool focused) {
    if (focused == focused_ || !webView_) {
        focused_ = focused;
        return;
    }
    focused_ = focused;
    if (focused) gtk_widget_grab_focus(GTK_WIDGET(webView_));
    GdkEvent* event = gdk_event_new(GDK_FOCUS_CHANGE);
    event->focus_change.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
    event->focus_change.in = focused;
    gdk_event_set_device(event, keyboardDevice());
    gtk_widget_send_focus_change(GTK_WIDGET(webView_), event);
    gdk_event_free(event);

    if (window_ && window_->sdlWindow()) {
        if (focused) SDL_StartTextInput(window_->sdlWindow());
        else SDL_StopTextInput(window_->sdlWindow());
    }
}

void WebView::Impl::sendCrossing(bool enter, float x, float y) {
    GdkEvent* event = gdk_event_new(enter ? GDK_ENTER_NOTIFY : GDK_LEAVE_NOTIFY);
    event->crossing.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
    event->crossing.time = GDK_CURRENT_TIME;
    event->crossing.x = (x - x_) * zoom_;
    event->crossing.y = (y - y_) * zoom_;
    event->crossing.mode = GDK_CROSSING_NORMAL;
    event->crossing.detail = GDK_NOTIFY_NONLINEAR;
    event->crossing.state = modifierState();
    gdk_event_set_device(event, pointerDevice());
    gtk_widget_event(GTK_WIDGET(webView_), event);
    gdk_event_free(event);
}

void WebView::Impl::sendMotion(float x, float y) {
    GdkEvent* event = gdk_event_new(GDK_MOTION_NOTIFY);
    event->motion.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
    event->motion.time = GDK_CURRENT_TIME;
    event->motion.x = (x - x_) * zoom_;
    event->motion.y = (y - y_) * zoom_;
    event->motion.state = modifierState();
    gdk_event_set_device(event, pointerDevice());
    gtk_widget_event(GTK_WIDGET(webView_), event);
    gdk_event_free(event);
}

void WebView::Impl::sendButton(int button, bool down, int clicks, float x, float y) {
    auto send = [&](GdkEventType type) {
        GdkEvent* event = gdk_event_new(type);
        event->button.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
        event->button.time = GDK_CURRENT_TIME;
        event->button.x = (x - x_) * zoom_;
        event->button.y = (y - y_) * zoom_;
        event->button.button = static_cast<guint>(button);
        event->button.state = modifierState();
        gdk_event_set_device(event, pointerDevice());
        gtk_widget_event(GTK_WIDGET(webView_), event);
        gdk_event_free(event);
    };
    if (!down) {
        send(GDK_BUTTON_RELEASE);
        return;
    }
    // GTK sends a plain press for every click, then a double/triple press
    send(GDK_BUTTON_PRESS);
    if (clicks == 2) send(GDK_2BUTTON_PRESS);
    else if (clicks >= 3) send(GDK_3BUTTON_PRESS);
}

void WebView::Impl::sendScroll(float dx, float dy, float x, float y) {
    GdkEvent* event = gdk_event_new(GDK_SCROLL);
    event->scroll.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
    event->scroll.time = GDK_CURRENT_TIME;
    event->scroll.x = (x - x_) * zoom_;
    event->scroll.y = (y - y_) * zoom_;
    event->scroll.direction = GDK_SCROLL_SMOOTH;
    event->scroll.delta_x = dx;
    event->scroll.delta_y = dy;
    event->scroll.state = modifierState();
    gdk_event_set_device(event, pointerDevice());
    gtk_widget_event(GTK_WIDGET(webView_), event);
    gdk_event_free(event);
}

void WebView::Impl::sendKey(unsigned keyval, bool down, unsigned state) {
    GdkEvent* event = gdk_event_new(down ? GDK_KEY_PRESS : GDK_KEY_RELEASE);
    event->key.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(GTK_WIDGET(webView_))));
    event->key.time = GDK_CURRENT_TIME;
    event->key.keyval = keyval;
    event->key.state = state;
    GdkKeymapKey* keys = nullptr;
    gint count = 0;
    if (gdk_keymap_get_entries_for_keyval(gdk_keymap_get_for_display(gdk_display_get_default()),
                                          keyval, &keys, &count) && count > 0) {
        event->key.hardware_keycode = static_cast<guint16>(keys[0].keycode);
        event->key.group = static_cast<guint8>(keys[0].group);
    }
    g_free(keys);
    if (gunichar c = gdk_keyval_to_unicode(keyval); c && !(state & (GDK_CONTROL_MASK | GDK_MOD1_MASK))) {
        char utf8[8] = {};
        int length = g_unichar_to_utf8(c, utf8);
        event->key.string = g_strndup(utf8, static_cast<gsize>(length));
        event->key.length = length;
    }
    gdk_event_set_device(event, keyboardDevice());
    gtk_widget_event(GTK_WIDGET(webView_), event);
    gdk_event_free(event);
}

void WebView::Impl::sendText(const char* utf8) {
    if (!utf8) return;
    const unsigned state = modifierState() & GDK_SHIFT_MASK;
    for (const char* p = utf8; *p; p = g_utf8_next_char(p)) {
        unsigned keyval = gdk_unicode_to_keyval(g_utf8_get_char(p));
        sendKey(keyval, true, state);
        sendKey(keyval, false, state);
    }
}

bool WebView::Impl::handleEvent(const Event& event) {
    using Type = Event::Type;
    if (!webView_) return false;

    if (event.type == Type::KeyDown || event.type == Type::KeyUp) {
        sdlMods_ = static_cast<unsigned>(event.key.mod);
    }
    if (hidden_ || !interactionEnabled_) return false;

    switch (event.type) {
        case Type::MouseMotion: {
            const float x = event.motion.x, y = event.motion.y;
            lastX_ = x; lastY_ = y;
            const bool inside = hitsContent(x, y);
            if (inside && !pointerInside_) {
                pointerInside_ = true;
                sendCrossing(true, x, y);
            } else if (!inside && pointerInside_ && !buttonsHeld_) {
                pointerInside_ = false;
                sendCrossing(false, x, y);
                window_->setCursor(CursorType::Arrow);
            }
            if (inside || buttonsHeld_) {
                sendMotion(x, y);
                return true;
            }
            return false;
        }
        case Type::MouseButtonDown: {
            const float x = event.button.x, y = event.button.y;
            if (!hitsContent(x, y)) {
                setFocused(false);  // a click elsewhere takes the focus away
                return false;
            }
            setFocused(true);
            // A middle click would paste the primary selection through WebKit's
            // clipboard, which crashes from an offscreen window
            if (event.button.button == 2) return true;
            buttonsHeld_ |= 1u << event.button.button;
            sendButton(event.button.button, true, event.button.clicks, x, y);
            return true;
        }
        case Type::MouseButtonUp: {
            const uint32_t bit = 1u << event.button.button;
            if (!(buttonsHeld_ & bit)) return false;
            buttonsHeld_ &= ~bit;
            sendButton(event.button.button, false, 1, event.button.x, event.button.y);
            if (!buttonsHeld_ && !hitsContent(event.button.x, event.button.y) && pointerInside_) {
                pointerInside_ = false;
                sendCrossing(false, event.button.x, event.button.y);
            }
            return true;
        }
        case Type::MouseWheel: {
            const float x = event.wheel.mouseX, y = event.wheel.mouseY;
            if (!hitsContent(x, y)) return false;
            const float flip = event.wheel.flipped ? -1.0f : 1.0f;
            // SDL: +y is away from the user (scroll up); GDK: +delta_y scrolls down
            sendScroll(event.wheel.x * flip, -event.wheel.y * flip, x, y);
            return true;
        }
        case Type::WindowMouseLeave:
            if (pointerInside_ && !buttonsHeld_) {
                pointerInside_ = false;
                sendCrossing(false, lastX_, lastY_);
            }
            return false;
        case Type::WindowFocusLost:
            if (focused_) {
                setFocused(false);
                focused_ = true;  // give it back when the window gets the focus again
            }
            return false;
        case Type::WindowFocusGained:
            if (focused_) {
                focused_ = false;
                setFocused(true);
            }
            return false;
        case Type::KeyDown:
        case Type::KeyUp: {
            if (!focused_) return false;
            const bool down = event.type == Type::KeyDown;
            const SDL_Keycode key = static_cast<SDL_Keycode>(event.key.keycode);
            const unsigned state = modifierState();

            if (config_.enableDevTools && down &&
                (key == SDLK_F12 || (key == SDLK_I && (state & GDK_CONTROL_MASK) && (state & GDK_SHIFT_MASK)))) {
                webkit_web_inspector_show(webkit_web_view_get_inspector(webView_));
                return true;
            }

            const bool ctrl = state & GDK_CONTROL_MASK, shift = state & GDK_SHIFT_MASK;
            if ((ctrl && key == SDLK_C) || (ctrl && key == SDLK_INSERT)) {
                if (down) copyToClipboard(false);
                return true;
            }
            if ((ctrl && key == SDLK_X) || (shift && key == SDLK_DELETE)) {
                if (down) copyToClipboard(true);
                return true;
            }
            if ((ctrl && key == SDLK_V) || (shift && key == SDLK_INSERT)) {
                if (down) pasteFromClipboard();
                return true;
            }

            if (isTextKey(key)) {
                // Plain typing comes as text input; shortcuts (Ctrl+A, ...) as keys
                if (!(state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK))) return true;
                sendKey(gdk_unicode_to_keyval(static_cast<guint32>(key)), down, state);
                return true;
            }
            if (unsigned keyval = keyvalForSdlKey(key, state & GDK_SHIFT_MASK)) {
                sendKey(keyval, down, state);
            }
            return true;
        }
        case Type::TextInput:
            if (!focused_) return false;
            sendText(event.text.text);
            return true;
        default:
            return false;
    }
}

// -----------------------------------------------------------------------------
// Content
// -----------------------------------------------------------------------------

void WebView::Impl::copyToClipboard(bool cut) {
    evaluateJS(cut ? "mgfx._copy(true)" : "mgfx._copy(false)", [](const std::string& text) {
        if (!text.empty()) SDL_SetClipboardText(text.c_str());
    });
}

void WebView::Impl::pasteFromClipboard() {
    char* text = SDL_GetClipboardText();
    std::string content = text ? text : "";
    SDL_free(text);
    if (!content.empty()) evaluateJS("mgfx._paste(" + jsString(content) + ")", nullptr);
}

void WebView::Impl::loadHTML(const std::string& html) {
    if (webView_) webkit_web_view_load_html(webView_, html.c_str(), nullptr);
}

void WebView::Impl::loadURL(const std::string& url) {
    if (webView_) webkit_web_view_load_uri(webView_, url.c_str());
}

void WebView::Impl::loadFile(const std::string& relativePath) {
    if (config_.customUrlScheme.empty()) {
        std::string fullPath = webRoot_;
        if (!fullPath.empty() && fullPath.back() != '/') fullPath += '/';
        fullPath += relativePath;
        loadURL("file://" + std::filesystem::absolute(fullPath).string());
    } else {
        loadURL(config_.customUrlScheme + "://" + relativePath);
    }
}

void WebView::Impl::reload() {
    if (webView_) webkit_web_view_reload(webView_);
}

void WebView::Impl::evaluateJS(const std::string& script, JsResultCallback callback) {
    if (!webView_) return;
    auto* heldCallback = callback ? new JsResultCallback(std::move(callback)) : nullptr;
    webkit_web_view_evaluate_javascript(
        webView_, script.c_str(), static_cast<gssize>(script.size()), nullptr, nullptr, nullptr,
        [](GObject* source, GAsyncResult* result, gpointer data) {
            std::unique_ptr<JsResultCallback> cb(static_cast<JsResultCallback*>(data));
            GError* error = nullptr;
            JSCValue* value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source), result, &error);
            std::string text = jsValueToString(value);
            if (value) g_object_unref(value);
            if (error) g_error_free(error);
            if (cb && *cb) (*cb)(text);
        },
        heldCallback);
}

void WebView::Impl::registerHandler(const std::string& name, WebViewRequestHandler handler) {
    handlers_[name] = std::move(handler);
}

void WebView::Impl::unregisterHandler(const std::string& name) {
    handlers_.erase(name);
}

void WebView::Impl::setInteractionEnabled(bool enabled) {
    interactionEnabled_ = enabled;
    if (!enabled) {
        if (focused_) setFocused(false);
        if (pointerInside_) {
            pointerInside_ = false;
            sendCrossing(false, lastX_, lastY_);
        }
        buttonsHeld_ = 0;
    }
}

// -----------------------------------------------------------------------------
// Callbacks from GTK
// -----------------------------------------------------------------------------

void WebView::Impl::onContentLoaded() {
    if (contentLoadedCallback_) contentLoadedCallback_();
}

void WebView::Impl::onScriptMessage(const std::string& channel, const std::string& body) {
    if (channel == "mgfxMessage") {
        if (messageCallback_) messageCallback_(body);
        return;
    }

    // mgfxInvoke and mgfxKey carry a JSON object; parse it in the page's own
    // JavaScript engine rather than adding a JSON library here
    JSCContext* jsContext = jsc_context_new();
    JSCValue* object = jsc_value_new_from_json(jsContext, body.c_str());
    auto member = [&](const char* name) -> JSCValue* {
        return object && jsc_value_is_object(object) ? jsc_value_object_get_property(object, name) : nullptr;
    };
    auto takeInt = [&](const char* name) {
        JSCValue* v = member(name);
        int result = v && jsc_value_is_number(v) ? jsc_value_to_int32(v) : 0;
        if (v) g_object_unref(v);
        return result;
    };
    auto takeBool = [&](const char* name) {
        JSCValue* v = member(name);
        bool result = v && jsc_value_to_boolean(v);
        if (v) g_object_unref(v);
        return result;
    };

    if (channel == "mgfxInvoke") {
        const int requestId = takeInt("id");
        JSCValue* methodValue = member("method");
        std::string method = methodValue && jsc_value_is_string(methodValue) ? jsValueToString(methodValue) : "";
        if (methodValue) g_object_unref(methodValue);
        JSCValue* argsValue = member("args");
        std::string args = "{}";
        if (argsValue && !jsc_value_is_undefined(argsValue)) {
            gchar* json = jsc_value_to_json(argsValue, 0);
            if (json) args = json;
            g_free(json);
        }
        if (argsValue) g_object_unref(argsValue);

        auto it = handlers_.find(method);
        if (method == "__mgfxClipboardWrite" || method == "__mgfxClipboardRead") {
            resolveInvoke(requestId, clipboardRequest(method, args));
        } else if (it == handlers_.end()) {
            resolveInvoke(requestId, "", "Unknown method: " + method);
        } else {
            try {
                resolveInvoke(requestId, it->second(args));
            } catch (const std::exception& e) {
                resolveInvoke(requestId, "", e.what());
            }
        }
    } else if (channel == "mgfxKey") {
        WebViewKeyEvent keyEvent;
        keyEvent.keyCode = takeInt("keyCode");
        keyEvent.isDown = takeBool("down");
        keyEvent.shift = takeBool("shift");
        keyEvent.ctrl = takeBool("ctrl");
        keyEvent.alt = takeBool("alt");
        keyEvent.meta = takeBool("meta");
        if (keyCallback_) keyCallback_(keyEvent);
    }

    if (object) g_object_unref(object);
    g_object_unref(jsContext);
}

std::string WebView::Impl::clipboardRequest(const std::string& method, const std::string& argsJson) {
    if (method == "__mgfxClipboardRead") {
        char* text = SDL_GetClipboardText();
        std::string result = "{\"text\":" + jsString(text ? text : "") + "}";
        SDL_free(text);
        return result;
    }
    // __mgfxClipboardWrite {text: "..."}
    JSCContext* jsContext = jsc_context_new();
    JSCValue* args = jsc_value_new_from_json(jsContext, argsJson.c_str());
    JSCValue* text = args && jsc_value_is_object(args) ? jsc_value_object_get_property(args, "text") : nullptr;
    if (text && jsc_value_is_string(text)) {
        std::string value = jsValueToString(text);
        if (!value.empty()) SDL_SetClipboardText(value.c_str());
    }
    if (text) g_object_unref(text);
    if (args) g_object_unref(args);
    g_object_unref(jsContext);
    return "null";
}

bool WebView::Impl::shouldAllowNavigation(const std::string& url) {
    return navigationCallback_ ? navigationCallback_(url) : true;
}

std::string WebView::Impl::onDownloadRequest(const WebViewDownloadRequest& request) {
    // No callback set - deny downloads by default
    return downloadCallback_ ? downloadCallback_(request) : "";
}

void WebView::Impl::onDownloadProgress(const WebViewDownloadProgress& progress) {
    if (downloadProgressCallback_) downloadProgressCallback_(progress);
}

void WebView::Impl::resolveInvoke(int requestId, const std::string& result, const std::string& error) {
    if (!webView_) return;
    auto escapeJS = [](const std::string& s) {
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
    std::string js = error.empty()
        ? "mgfx._resolve(" + std::to_string(requestId) + ", " + (result.empty() ? "null" : result) + ", null);"
        : "mgfx._resolve(" + std::to_string(requestId) + ", null, \"" + escapeJS(error) + "\");";
    evaluateJS(js, nullptr);
}

} // namespace mgfx

#endif // __linux__
#endif // MGFX_HAS_WEBVIEW
