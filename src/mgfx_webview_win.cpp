#include "mgfx_webview_win.h"
#include "mgfx_log.h"

#include <windows.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <choc/text/choc_JSON.h>
#include <cmath>
#include <filesystem>
#include <vector>

namespace mgfx {
namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

std::wstring wide(const std::string& text) {
    int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring result(length, 0);
    if (length) {
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), length);
        result.pop_back();
    }
    return result;
}

std::string utf8(const wchar_t* text) {
    if (!text) return {};
    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string result(length, 0);
    if (length) {
        WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
        result.pop_back();
    }
    return result;
}

struct ComString {
    LPWSTR value = nullptr;
    ~ComString() { CoTaskMemFree(value); }
    std::string str() const { return utf8(value); }
};

constexpr wchar_t bridge[] = LR"JS(
(() => {
    if (window !== window.top) return;
    const port = window.chrome.webview;
    const pending = new Map();
    let next = 0;
    port.addEventListener('message', ({data}) => {
        const request = pending.get(data.id);
        if (!request) return;
        pending.delete(data.id);
        if (data.error) request.reject(new Error(data.error));
        else request.resolve(data.result);
    });
    window.mgfx = {
        send(value) {
            port.postMessage({type:'message', json:JSON.stringify(value)});
        },
        invoke(method, args = {}) {
            return new Promise((resolve, reject) => {
                const id = ++next;
                port.postMessage({type:'invoke', id, method, json:JSON.stringify(args)});
                pending.set(id, {resolve, reject});
            });
        }
    };
    for (const type of ['keydown', 'keyup']) {
        document.addEventListener(type, e => {
            if (['INPUT','TEXTAREA'].includes(e.target.tagName) || e.target.isContentEditable) return;
            port.postMessage({type:'key', code:e.keyCode, down:type === 'keydown',
                              shift:e.shiftKey, ctrl:e.ctrlKey, alt:e.altKey, meta:e.metaKey});
        });
    }
})();
)JS";
} // namespace

// Each open gets a separate lifetime. WebView2 can complete operations long
// after close(), even after another open on the same WebView.
struct WebView::Impl::Session : std::enable_shared_from_this<Session> {
    Impl* owner;
    HWND host = nullptr;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    bool ready = false;
    bool hidden = false;
    std::vector<std::function<void(ICoreWebView2*)>> pending;
    std::string localPrefix;
    static constexpr auto origin = "https://mgfx.local/";

    explicit Session(Impl* impl) : owner(impl) {}
    ~Session() {
        if (controller) controller->Close();
        view.Reset();
        controller.Reset();
        if (IsWindow(host)) DestroyWindow(host);
        CoUninitialize();
    }

    template<class Interface, class F>
    auto callback(F fn) {
        return Callback<Interface>([weak = weak_from_this(), fn = std::move(fn)](auto a, auto b) -> HRESULT {
            try {
                if (auto self = weak.lock(); self && self->owner && IsWindow(self->host))
                    fn(*self, a, b);
            } catch (const std::exception& e) {
                log::error("WebView2 callback failed: {}", e.what());
            } catch (...) {
                log::error("WebView2 callback failed");
            }
            return S_OK;
        });
    }

    void run(std::function<void(ICoreWebView2*)> action) {
        if (ready) action(view.Get());
        else pending.push_back(std::move(action));
    }

    void check(HRESULT hr) {
        if (FAILED(hr)) {
            log::error("WebView2 initialization failed (HRESULT {:#x})", static_cast<unsigned>(hr));
            if (owner) owner->close();
        }
    }

    void resize() {
        RECT bounds{};
        if (controller && GetClientRect(host, &bounds)) {
            controller->put_Bounds(bounds);
            controller->NotifyParentWindowPositionChanged();
        }
    }

    void receive(ICoreWebView2WebMessageReceivedEventArgs* args) {
        ComString data;
        if (FAILED(args->get_WebMessageAsJson(&data.value))) return;
        auto msg = choc::json::parse(data.str());
        auto type = msg["type"].toString();
        if (type == "message") {
            if (auto fn = owner->messageCallback_) fn(msg["json"].toString());
        } else if (type == "key") {
            if (auto fn = owner->keyCallback_) {
                fn({msg["code"].getWithDefault<int>(0), msg["down"].getWithDefault(false),
                    msg["shift"].getWithDefault(false), msg["ctrl"].getWithDefault(false),
                    msg["alt"].getWithDefault(false), msg["meta"].getWithDefault(false)});
            }
        } else if (type == "invoke") {
            auto method = msg["method"].toString();
            auto id = msg["id"].getWithDefault<int>(0);
            std::string prefix = "{\"id\":" + std::to_string(id);
            std::string reply;
            try {
                auto it = owner->handlers_.find(method);
                if (it == owner->handlers_.end()) throw std::runtime_error("Unknown method: " + method);
                auto handler = it->second;
                auto result = handler(msg["json"].toString());
                reply = prefix + ",\"result\":" + (result.empty() ? "null" : result) + "}";
            } catch (const std::exception& e) {
                reply = prefix + ",\"error\":\"" + choc::json::addEscapeCharacters(std::string_view(e.what())) + "\"}";
            }
            if (owner && FAILED(view->PostWebMessageAsJson(wide(reply).c_str())))
                view->PostWebMessageAsJson(wide(prefix + ",\"error\":\"Invalid handler response\"}").c_str());
        }
    }

    void download(ICoreWebView2DownloadStartingEventArgs* args) {
        args->put_Cancel(TRUE);
        auto fn = owner->downloadCallback_;
        ComPtr<ICoreWebView2DownloadOperation> operation;
        if (!fn || FAILED(args->get_DownloadOperation(&operation))) return;
        ComString uri, path, mime;
        operation->get_Uri(&uri.value);
        operation->get_MimeType(&mime.value);
        args->get_ResultFilePath(&path.value);
        WebViewDownloadRequest request;
        request.url = uri.str();
        request.mimeType = mime.str();
        if (path.value) request.suggestedFilename = utf8(fs::path(path.value).filename().c_str());
        operation->get_TotalBytesToReceive(&request.expectedSize);
        auto destination = fn(request);
        if (!owner || destination.empty() || FAILED(args->put_ResultFilePath(wide(destination).c_str()))) return;
        args->put_Handled(TRUE);
        args->put_Cancel(FALSE);

        auto progress = [url = request.url, destination](Session& s, ICoreWebView2DownloadOperation* op, IUnknown*) {
            if (auto notify = s.owner->downloadProgressCallback_) {
                WebViewDownloadProgress p;
                p.url = url;
                p.destinationPath = destination;
                op->get_BytesReceived(&p.bytesReceived);
                op->get_TotalBytesToReceive(&p.totalBytes);
                COREWEBVIEW2_DOWNLOAD_STATE state{};
                op->get_State(&state);
                p.complete = state != COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS;
                if (state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
                    COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON reason{};
                    op->get_InterruptReason(&reason);
                    p.error = "Download interrupted (" + std::to_string(reason) + ")";
                }
                notify(p);
            }
        };
        EventRegistrationToken token{};
        operation->add_BytesReceivedChanged(callback<ICoreWebView2BytesReceivedChangedEventHandler>(progress).Get(), &token);
        operation->add_StateChanged(callback<ICoreWebView2StateChangedEventHandler>(progress).Get(), &token);
    }

    HRESULT initialize(ICoreWebView2Controller* created, const fs::path& root) {
        controller = created;
        HRESULT hr = controller->get_CoreWebView2(&view);
        if (FAILED(hr)) return hr;
        const auto& config = owner->config_;
        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(view->get_Settings(&settings)))
            settings->put_AreDevToolsEnabled(config.enableDevTools);
        ComPtr<ICoreWebView2Controller2> colors;
        if (SUCCEEDED(controller.As(&colors))) {
            auto rgb = config.backgroundColor;
            colors->put_DefaultBackgroundColor({static_cast<BYTE>(config.opaque ? 255 : 0),
                static_cast<BYTE>(rgb >> 16), static_cast<BYTE>(rgb >> 8), static_cast<BYTE>(rgb)});
        }
        resize();
        controller->put_IsVisible(!hidden);

        // A virtual HTTPS origin supports relative assets, fetch and ES modules.
        // Keep the configured scheme at the MGFX API boundary.
        ComPtr<ICoreWebView2_4> browser;
        if (FAILED(hr = view.As(&browser))) return hr;
        if (!config.customUrlScheme.empty()) localPrefix = config.customUrlScheme + "://";
        if (!config.webRoot.empty()) {
            hr = browser->SetVirtualHostNameToFolderMapping(L"mgfx.local", root.c_str(),
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
            if (FAILED(hr)) return hr;
        }

        EventRegistrationToken token{};
        hr = browser->add_DownloadStarting(callback<ICoreWebView2DownloadStartingEventHandler>(
            [](Session& s, auto*, auto* args) { s.download(args); }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = view->add_NavigationStarting(callback<ICoreWebView2NavigationStartingEventHandler>(
            [](Session& s, auto*, auto* args) {
                if (auto fn = s.owner->navigationCallback_) {
                    ComString uri;
                    args->get_Uri(&uri.value);
                    auto url = uri.str();
                    if (!s.localPrefix.empty() && url.starts_with(origin))
                        url.replace(0, std::char_traits<char>::length(origin), s.localPrefix);
                    args->put_Cancel(!fn(url));
                }
            }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = view->add_NavigationCompleted(callback<ICoreWebView2NavigationCompletedEventHandler>(
            [](Session& s, auto*, auto* args) {
                BOOL success = FALSE;
                args->get_IsSuccess(&success);
                if (auto fn = s.owner->contentLoadedCallback_; success && fn) fn();
            }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = view->add_WebMessageReceived(callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [](Session& s, auto*, auto* args) { s.receive(args); }).Get(), &token);
        if (FAILED(hr)) return hr;
        return view->AddScriptToExecuteOnDocumentCreated(bridge,
            callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [](Session& s, HRESULT result, LPCWSTR) {
                    if (FAILED(result)) return s.check(result);
                    s.ready = true;
                    for (auto& action : s.pending) {
                        if (!s.owner) return;
                        action(s.view.Get());
                    }
                    s.pending.clear();
                    if (s.owner) {
                        if (auto fn = s.owner->readyCallback_) fn();
                    }
                }).Get());
    }
};

bool WebView::Impl::open(void* parent, float x, float y, float w, float h, float scale) {
    if (session_ || !IsWindow(static_cast<HWND>(parent))) return false;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        log::error("WebView2 requires an STA UI thread");
        return false;
    }
    auto s = session_ = std::make_shared<Session>(this);
    // A dedicated child lets us move and disable one controller independently.
    // Leave the background to the parent for transparent views.
    s->host = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | SS_OWNERDRAW,
        0, 0, 0, 0, static_cast<HWND>(parent), nullptr, nullptr, nullptr);
    if (!s->host) {
        close();
        return false;
    }
    setBounds(x, y, w, h, scale);
    setInteractionEnabled(interactive_);

    ComString appData;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appData.value))) {
        close();
        return false;
    }
    std::wstring exe(32768, 0);
    exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
    auto profile = fs::path(appData.value) / L"MGFX" / fs::path(exe).filename() / L"WebView2";
    auto root = fs::path(exe).parent_path() / wide(config_.webRoot);
    hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
        s->callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [root](Session& current, HRESULT result, ICoreWebView2Environment* env) {
                if (FAILED(result)) return current.check(result);
                current.check(env->CreateCoreWebView2Controller(current.host,
                    current.callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [root](Session& active, HRESULT status, ICoreWebView2Controller* created) {
                            active.check(FAILED(status) ? status : active.initialize(created, root));
                        }).Get()));
            }).Get());
    s->check(hr);
    return SUCCEEDED(hr);
}

void WebView::Impl::close() {
    if (session_) session_->owner = nullptr;
    session_.reset();
}

void WebView::Impl::hide(bool hidden) {
    if (auto s = session_) {
        s->hidden = hidden;
        ShowWindow(s->host, hidden ? SW_HIDE : SW_SHOWNA);
        if (s->controller) s->controller->put_IsVisible(!hidden);
    }
}

void WebView::Impl::setBounds(float x, float y, float w, float h, float scale) {
    if (auto s = session_) {
        auto px = [scale](float value) { return static_cast<int>(std::round(value * scale)); };
        SetWindowPos(s->host, nullptr, px(x), px(y), px(w), px(h), SWP_NOZORDER | SWP_NOACTIVATE);
        s->resize();
    }
}

void WebView::Impl::setInteractionEnabled(bool enabled) {
    interactive_ = enabled;
    if (session_) EnableWindow(session_->host, enabled);
}

bool WebView::Impl::isInteractionEnabled() const { return interactive_; }
void* WebView::Impl::nativeHandle() const { return session_ ? session_->view.Get() : nullptr; }

void WebView::Impl::loadHTML(const std::string& html) {
    if (session_) session_->run([text = wide(html)](auto* browser) { browser->NavigateToString(text.c_str()); });
}

void WebView::Impl::loadURL(const std::string& url) {
    if (!config_.customUrlScheme.empty() && url.starts_with(config_.customUrlScheme + "://"))
        return loadFile(url.substr(config_.customUrlScheme.size() + 3));
    if (session_) session_->run([uri = wide(url)](auto* browser) { browser->Navigate(uri.c_str()); });
}

void WebView::Impl::loadFile(const std::string& path) {
    if (!session_) return;
    if (config_.webRoot.empty()) {
        auto file = fs::absolute(wide(path)).generic_wstring();
        session_->run([uri = L"file:///" + file](auto* browser) { browser->Navigate(uri.c_str()); });
    } else {
        session_->run([uri = wide(Session::origin + path)](auto* browser) { browser->Navigate(uri.c_str()); });
    }
}

void WebView::Impl::reload() {
    if (session_) session_->run([](auto* browser) { browser->Reload(); });
}

void WebView::Impl::evaluateJS(const std::string& script, JsResultCallback fn) {
    if (!session_) return;
    auto done = session_->callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [fn = std::move(fn)](Session&, HRESULT hr, LPCWSTR json) {
            if (!fn) return;
            auto value = SUCCEEDED(hr) ? utf8(json) : std::string{};
            if (value.starts_with('"')) value = choc::json::parseValue(value).toString();
            fn(value);
        });
    session_->run([code = wide(script), done](auto* browser) { browser->ExecuteScript(code.c_str(), done.Get()); });
}

void WebView::Impl::registerHandler(const std::string& name, WebViewRequestHandler handler) {
    handlers_[name] = std::move(handler);
}

void WebView::Impl::unregisterHandler(const std::string& name) { handlers_.erase(name); }

} // namespace mgfx
