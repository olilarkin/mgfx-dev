#include "mgfx_js_fetch.h"
#include "mgfx_resources.h"
#include "include/core/SkData.h"

#include <jsengine/jsengine.h>
#include <choc/memory/choc_Base64.h>
#include <choc/network/choc_MIMETypes.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#elif defined(MGFX_FETCH_CURL)
#include <curl/curl.h>
#endif
#if defined(_WIN32) || defined(MGFX_FETCH_CURL)
#include <thread>
#include <unordered_map>
#endif

namespace mgfx {
namespace {
using Context = jsengine::Context;
using Value = jsengine::Value;
using Args = std::span<const Value>;

#if defined(_WIN32) || defined(MGFX_FETCH_CURL)
// Workers only touch their own buffers. JS objects and the resource manager
// stay on the scripting thread, even during reload or window teardown.
struct Download {
    std::string url, headers, responseHeaders;
    bool head = false;
    int status = 0;
    std::vector<uint8_t> bytes;
    std::atomic<bool> ready{false};
    std::jthread worker; // joins before the buffers are destroyed

    void run(std::stop_token stop);
};

#ifdef _WIN32
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

std::wstring wide(const std::string& str) {
    const auto count = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (!count) return {};
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, result.data(), count);
    result.pop_back();
    return result;
}

void Download::run(std::stop_token stop) {
    auto address = wide(url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts)) return;
    std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path = parts.dwUrlPathLength ? std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) : L"/";
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    Handle session(WinHttpOpen(L"MGFX", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session) return;
    WinHttpSetTimeouts(session.get(), 5000, 5000, 10000, 10000);
    Handle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0), WinHttpCloseHandle);
    if (!connection) return;
    Handle request(WinHttpOpenRequest(connection.get(), head ? L"HEAD" : L"GET", path.c_str(),
        nullptr, nullptr, nullptr, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0), WinHttpCloseHandle);
    if (!request) return;
    DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled));
    auto headerText = wide(headers);
    if (stop.stop_requested() ||
        !WinHttpSendRequest(request.get(), headerText.c_str(), static_cast<DWORD>(headerText.size()), nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) return;

    DWORD code = 0, size = sizeof(code);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &code, &size, nullptr)) return;
    size = 0;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, nullptr, &size, nullptr);
    if (size) {
        std::vector<wchar_t> raw(size / sizeof(wchar_t));
        if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, raw.data(), &size, nullptr)) {
            for (auto ch : raw) if (ch) responseHeaders += static_cast<char>(ch);
        }
    }
    while (!head) {
        uint8_t block[32768];
        DWORD count = 0;
        if (stop.stop_requested() || !WinHttpReadData(request.get(), block, sizeof(block), &count)) return;
        if (!count) break;
        bytes.insert(bytes.end(), block, block + count);
    }
    status = static_cast<int>(code);
}
#else
void Download::run(std::stop_token stop) {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl) return;
    auto* handle = curl.get();
    curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle, CURLOPT_NOBODY, head ? 1L : 0L);
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(handle, CURLOPT_MAXREDIRS, 8L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(handle, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTP | CURLPROTO_HTTPS));
    curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS, long(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    curl_slist* list = nullptr;
    for (size_t pos = 0, end; (end = headers.find("\r\n", pos)) != std::string::npos; pos = end + 2)
        list = curl_slist_append(list, headers.substr(pos, end - pos).c_str());
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> owner(list, curl_slist_free_all);
    curl_easy_setopt(handle, CURLOPT_HTTPHEADER, list);
    curl_easy_setopt(handle, CURLOPT_HEADERDATA, this);
    curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, +[](char* data, size_t size, size_t n, void* dest) -> size_t {
        auto& out = static_cast<Download*>(dest)->responseHeaders;
        if (std::string_view(data, size*n).starts_with("HTTP/")) out.clear();
        out.append(data, size*n);
        return size*n;
    });
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, this);
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, +[](char* data, size_t size, size_t n, void* dest) -> size_t {
        auto& out = static_cast<Download*>(dest)->bytes;
        out.insert(out.end(), data, data + size*n);
        return size*n;
    });
    curl_easy_setopt(handle, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(handle, CURLOPT_XFERINFODATA, &stop);
    curl_easy_setopt(handle, CURLOPT_XFERINFOFUNCTION, +[](void* p, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int {
        return static_cast<std::stop_token*>(p)->stop_requested() ? 1 : 0;
    });
    if (curl_easy_perform(handle) == CURLE_OK) {
        long code = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &code);
        status = static_cast<int>(code);
    }
}
#endif

void registerHTTP(Context& ctx) {
    using Jobs = std::unordered_map<int, std::unique_ptr<Download>>;
    auto jobs = std::make_shared<Jobs>();
    ctx.setGlobal("_httpStart", ctx.function("_httpStart", [jobs](Context& c, Value, Args args) {
        if (args.size() < 4) return c.undefined();
        auto id = static_cast<int>(args[0].toNumber());
        if (jobs->contains(id)) return c.undefined();
        auto& job = (*jobs)[id];
        job = std::make_unique<Download>();
        job->url = args[1].toString();
        job->headers = args[2].toString();
        job->head = args[3].toBoolean();
        job->worker = std::jthread([task = job.get()](std::stop_token stop) {
            try { task->run(stop); } catch (...) { task->status = 0; }
            task->ready = true;
        });
        return c.undefined();
    }));
    ctx.setGlobal("_httpPoll", ctx.function("_httpPoll", [jobs](Context& c, Value, Args args) {
        if (args.size() < 2) return c.null();
        auto it = jobs->find(static_cast<int>(args[0].toNumber()));
        if (it == jobs->end()) return c.null();
        auto& job = *it->second;
        if (args[1].toBoolean()) job.worker.request_stop();
        if (!job.ready) return c.undefined();
        auto result = c.object();
        result.setProperty("status", c.number(job.status));
        result.setProperty("headers", c.string(job.responseHeaders));
        result.setProperty("data", c.newArrayBuffer(job.bytes.data(), job.bytes.size()));
        jobs->erase(it);
        return result;
    }));
}
#endif

// Context APIs copy exactly the view's byte span, including embedded NULs.
void registerAssets(Context& ctx, ResourceManager** manager, const std::filesystem::path* base) {
    ctx.setGlobal("_assetRead", ctx.function("_assetRead", [manager, base](Context& c, Value, Args args) {
        if (args.empty()) return c.null();
        auto path = args[0].toString();
        try {
            auto data = *manager ? (*manager)->loadData(path) : ResourceManager(base->string()).loadData(path);
            if (!data) return c.null();
            auto result = c.object();
            auto type = choc::network::getMIMETypeFromFilename(path, "application/octet-stream");
            if (path.ends_with(".gltf")) type = "model/gltf+json";
            if (path.ends_with(".glb")) type = "model/gltf-binary";
            if (path.ends_with(".hdr")) type = "image/vnd.radiance";
            result.setProperty("type", c.string(type));
            result.setProperty("data", c.newArrayBuffer(data->data(), data->size()));
            return result;
        } catch (const std::filesystem::filesystem_error&) {
            return c.null();
        }
    }));
    ctx.setGlobal("_assetDecode", ctx.function("_assetDecode", [](Context& c, Value, Args args) {
        size_t length = 0;
        auto* data = args.empty() ? nullptr : static_cast<const char*>(args[0].getArrayBufferData(&length));
        return c.string(data ? std::string_view(data, length) : std::string_view(""));
    }));
    ctx.setGlobal("_assetEncode", ctx.function("_assetEncode", [](Context& c, Value, Args args) {
        auto text = args.empty() ? std::string() : args[0].toString();
        return c.newArrayBuffer(text.data(), text.size());
    }));
    ctx.setGlobal("_assetBase64", ctx.function("_assetBase64", [](Context& c, Value, Args args) {
        if (args.empty()) return c.null();
        if (args[0].isArrayBuffer()) {
            size_t length = 0;
            auto* data = args[0].getArrayBufferData(&length);
            return c.string(choc::base64::encodeToString(data, length));
        }
        std::vector<uint8_t> bytes;
        if (!choc::base64::decodeToContainer(bytes, args[0].toString())) return c.null();
        return c.newArrayBuffer(bytes.data(), bytes.size());
    }));
}

const char* fetchPreamble = R"JS(
(() => {
function view(input) {
    if (input instanceof ArrayBuffer) return new Uint8Array(input);
    if (ArrayBuffer.isView(input)) return new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
    throw new TypeError('Expected a BufferSource');
}
function join(parts) {
    if (parts.length === 1) return parts[0];
    const bytes = new Uint8Array(parts.reduce((sum, p) => sum + p.length, 0));
    let offset = 0;
    for (const part of parts) {
        bytes.set(part, offset);
        offset += part.length;
    }
    return bytes;
}
class TextEncoder {
    get encoding() { return 'utf-8'; }
    encode(value = '') {
        // jsengine converts native strings via a NUL-terminated API.
        const chunks = String(value).split('\0');
        const parts = [];
        for (const chunk of chunks) {
            if (parts.length) parts.push(Uint8Array.of(0));
            parts.push(new Uint8Array(_assetEncode(chunk)));
        }
        return join(parts);
    }
}
class TextDecoder {
    constructor(label = 'utf-8', options = {}) {
        if (!/^utf-?8$/i.test(label.trim())) throw new RangeError('Only UTF-8 is supported');
        this.encoding = 'utf-8';
        this.ignoreBOM = !!options.ignoreBOM;
        this.fatal = !!options.fatal;
    }
    decode(input = new Uint8Array()) {
        const bytes = view(input);
        const text = _assetDecode(bytes);
        if (this.fatal && text.includes('\ufffd')) {
            const encoded = new TextEncoder().encode(text);
            if (encoded.length !== bytes.length || encoded.some((v,i) => v !== bytes[i]))
                throw new TypeError('Invalid UTF-8');
        }
        return !this.ignoreBOM && text.charCodeAt(0) === 0xfeff ? text.slice(1) : text;
    }
}

function fromBase64(input) {
    let code = String(input).replace(/[\t\n\f\r ]/g, '');
    if (code.length % 4 && !code.includes('=')) code = code.padEnd(Math.ceil(code.length / 4) * 4, '=');
    if (code.length % 4 || !/^[a-zA-Z0-9+/]*={0,2}$/.test(code)) throw new TypeError('Invalid base64');
    const data = _assetBase64(code);
    if (!data) throw new TypeError('Invalid base64');
    return data;
}
function atob(input) {
    const bytes = new Uint8Array(fromBase64(input));
    let text = '';
    for (let i = 0; i < bytes.length; i += 8192) text += String.fromCharCode(...bytes.subarray(i, i + 8192));
    return text;
}
function btoa(value) {
    const text = String(value);
    if (/[^\x00-\xff]/.test(text)) throw new TypeError('Expected Latin-1');
    return _assetBase64(Uint8Array.from(text, ch => ch.charCodeAt(0)).buffer);
}
function bodyBytes(value) {
    if (value instanceof Blob) return value._data.slice();
    if (value instanceof ArrayBuffer || ArrayBuffer.isView(value)) return view(value).slice();
    return new TextEncoder().encode(String(value));
}
class Blob {
    constructor(parts = [], options = {}) {
        this.type = String(options.type || '').toLowerCase();
        this._data = join(Array.from(parts, bodyBytes));
    }
    get size() { return this._data.byteLength; }
    async arrayBuffer() { return this._data.slice().buffer; }
    async bytes() { return this._data.slice(); }
    async text() { return new TextDecoder().decode(this._data); }
    slice(start, end, type = '') { return new Blob([this._data.subarray(start, end)], {type}); }
}
const objects = new Map();
let objectId = 0;
class URL {
    constructor(url, base) {
        let href = String(url);
        if (base && !/^[a-z][\w+.-]*:/i.test(href)) {
            const root = String(base).split(/[?#]/)[0];
            const origin = root.match(/^[a-z]+:\/\/[^/]*/i)?.[0] || '';
            href = href.startsWith('/') ? origin + href : (root === origin ? root + '/' : root.slice(0, root.lastIndexOf('/') + 1)) + href;
        }
        this.href = href;
        this.protocol = href.match(/^[\w+.-]+:/)?.[0] || '';
        this.origin = href.match(/^https?:\/\/[^/]+/i)?.[0] || 'null';
        this.pathname = href.split(/[?#]/)[0].replace(/^https?:\/\/[^/]+/i, '');
        this.search = href.match(/\?[^#]*/)?.[0] || '';
        this.hash = href.match(/#.*/)?.[0] || '';
    }
    toString() { return this.href; }
    static createObjectURL(blob) {
        if (!(blob instanceof Blob)) throw new TypeError('Expected Blob');
        const id = 'blob:mgfx/' + ++objectId;
        objects.set(id, blob);
        return id;
    }
    static revokeObjectURL(id) { objects.delete(String(id)); }
}
function inlineAsset(url) {
    if (/^blob:/i.test(url)) {
        const blob = objects.get(url);
        if (!blob) throw new TypeError('Unknown or revoked blob URL');
        return {data: blob._data.buffer, type: blob.type};
    }
    const comma = url.indexOf(',');
    if (comma < 0) throw new TypeError('Malformed data URL');
    const meta = url.slice(5, comma);
    const input = url.slice(comma + 1);
    const type = meta.replace(/;base64$/i, '') || 'text/plain;charset=US-ASCII';
    if (/;base64$/i.test(meta)) return {type, data: fromBase64(decodeURIComponent(input))};
    const bytes = new TextEncoder().encode(input);
    let pos = 0;
    for (let i = 0; i < bytes.length; i++) {
        if (bytes[i] === 37 && i + 2 < bytes.length) {
            const hex = String.fromCharCode(bytes[i+1], bytes[i+2]);
            if (/^[0-9a-f]{2}$/i.test(hex)) {
                bytes[pos++] = parseInt(hex, 16);
                i += 2;
                continue;
            }
        }
        bytes[pos++] = bytes[i];
    }
    return {type, data: bytes.slice(0, pos).buffer};
}

class AbortSignal {
    constructor() {
        this._aborted = false;
        this._listeners = new Set();
    }
    get aborted() {
        if (!this._aborted && this._sources) {
            const source = this._sources.find(s => s.aborted);
            if (source) this._abort(source.reason);
        }
        return this._aborted;
    }
    get reason() { return this.aborted ? this._reason : undefined; }
    set onabort(fn) { this._onabort = fn; this._watch(); }
    get onabort() { return this._onabort; }
    _watch() {
        if (!this._sources || this._listener || this.aborted) return;
        this._listener = e => this._abort(e.target.reason);
        for (const source of this._sources) source.addEventListener('abort', this._listener);
    }
    addEventListener(type, cb) {
        if (type === 'abort') { this._listeners.add(cb); this._watch(); }
    }
    removeEventListener(type, cb) { if (type === 'abort') this._listeners.delete(cb); }
    throwIfAborted() { if (this.aborted) throw this.reason; }
    _abort(reason) {
        if (this._aborted) return;
        this._aborted = true;
        if (this._listener) {
            for (const source of this._sources) source.removeEventListener('abort', this._listener);
        }
        this._sources = null;
        this._reason = reason === undefined ? Object.assign(new Error('Aborted'), {name:'AbortError'}) : reason;
        const event = {type:'abort', target:this};
        this.onabort?.(event);
        for (const fn of this._listeners) fn.call(this, event);
        this._listeners.clear();
    }
    static abort(reason) {
        const signal = new AbortSignal();
        signal._abort(reason);
        return signal;
    }
    static any(signals) {
        const merged = new AbortSignal();
        // FileLoader creates one composite per asset. Polling composites
        // must not accumulate listeners on the long-lived LoadingManager.
        merged._sources = Array.from(signals);
        return merged;
    }
}
class AbortController {
    constructor() { this.signal = new AbortSignal(); }
    abort(reason) { this.signal._abort(reason); }
}

class Headers {
    constructor(init) {
        this._map = new Map();
        if (init) {
            for (const pair of init[Symbol.iterator] ? init : Object.entries(init)) {
                if (pair.length !== 2) throw new TypeError('Expected header pair');
                this.append(...pair);
            }
        }
    }
    set(key, value) {
        key = String(key).toLowerCase();
        if (!/^[a-z0-9!#$%&'*+.^_|~-]+$/.test(key) || /[\0\r\n]/.test(String(value)))
            throw new TypeError('Invalid header');
        this._map.set(key, String(value).trim());
    }
    append(key, value) {
        const old = this.get(key);
        this.set(key, old === null ? value : old + ', ' + value);
    }
    get(key) { return this._map.get(String(key).toLowerCase()) ?? null; }
    has(key) { return this.get(key) !== null; }
    delete(key) { this._map.delete(String(key).toLowerCase()); }
    keys() { return this._map.keys(); }
    values() { return this._map.values(); }
    entries() { return this._map.entries(); }
    [Symbol.iterator]() { return this.entries(); }
    forEach(fn, receiver) { for (const [k,v] of this) fn.call(receiver, v, k, this); }
}

)JS"
R"JS(
// Asset responses are buffered. The reader surface lets FileLoader forward
// the completed chunk as a ProgressEvent and re-wrap it in a Response.
class ProgressEvent {
    constructor(type, init = {}) {
        this.type = type;
        this.lengthComputable = !!init.lengthComputable;
        this.loaded = init.loaded ?? 0;
        this.total = init.total ?? 0;
    }
}
class ReadableStream {
    constructor(source = {}) {
        this.locked = false;
        this._queue = [];
        this._waiting = [];
        this._closed = false;
        const controller = {
            enqueue: value => {
                if (this._closed) throw new TypeError('Stream is closed');
                const reader = this._waiting.shift();
                if (reader) reader.resolve({value, done:false});
                else this._queue.push(value);
            },
            close: () => {
                this._closed = true;
                for (const r of this._waiting.splice(0)) r.resolve({done:true});
            },
            error: reason => {
                this._error = reason;
                this._closed = true;
                this._queue.length = 0;
                for (const r of this._waiting.splice(0)) r.reject(reason);
            }
        };
        this._cancel = reason => {
            this._queue.length = 0;
            controller.close();
            return source.cancel?.(reason);
        };
        Promise.resolve(source.start?.(controller)).catch(controller.error);
    }
    getReader() {
        if (this.locked) throw new TypeError('Stream already locked');
        this.locked = true;
        let active = true;
        return {
            read: async () => {
                if (!active) throw new TypeError('Reader released');
                this._onRead?.();
                if (this._error !== undefined) throw this._error;
                if (this._queue.length) return {value:this._queue.shift(), done:false};
                if (this._closed) return {done:true};
                return new Promise((resolve, reject) => this._waiting.push({resolve, reject}));
            },
            cancel: async reason => {
                if (!active) throw new TypeError('Reader released');
                this._onRead?.();
                return this._cancel(reason);
            },
            releaseLock: () => {
                if (!active) return;
                active = this.locked = false;
                for (const r of this._waiting.splice(0)) r.reject(new TypeError('Reader released'));
            }
        };
    }
}

class Body {
    constructor(input, headers) {
        this.headers = new Headers(headers);
        this.bodyUsed = false;
        this._stream = input instanceof ReadableStream ? input : null;
        this._bytes = input == null || this._stream !== null ? null : bodyBytes(input);
        if (!this.headers.has('content-type')) {
            if (typeof input === 'string') this.headers.set('content-type', 'text/plain;charset=UTF-8');
            if (input instanceof Blob && input.type) this.headers.set('content-type', input.type);
        }
    }
    get body() {
        if (!this._stream && this._bytes) {
            const bytes = this._bytes;
            this._stream = new ReadableStream({start(controller) {
                if (bytes.length) controller.enqueue(bytes);
                controller.close();
            }});
        }
        if (this._stream) this._stream._onRead = () => {
            this.signal?.throwIfAborted();
            this.bodyUsed = true;
            this._bytes = null;
        };
        return this._stream;
    }
    _check() {
        if (this.bodyUsed || this._stream?.locked) throw new TypeError('Body already consumed');
    }
    async _take() {
        this._check();
        this.signal?.throwIfAborted();
        if (!this._stream && !this._bytes) return new Uint8Array();
        this.bodyUsed = true;
        if (!this._stream) {
            const bytes = this._bytes;
            this._bytes = null;
            return bytes;
        }
        const reader = this.body.getReader();
        const chunks = [];
        while (true) {
            const {done, value} = await reader.read();
            if (done) return join(chunks);
            chunks.push(view(value));
        }
    }
    async arrayBuffer() {
        const bytes = await this._take();
        return bytes.byteLength === bytes.buffer.byteLength ? bytes.buffer : bytes.slice().buffer;
    }
    async bytes() { return this._take(); }
    async text() { return new TextDecoder().decode(await this._take()); }
    async json() { return JSON.parse(await this.text()); }
    async blob() { return new Blob([await this._take()], {type:this.headers.get('content-type')}); }
}
class Request extends Body {
    constructor(input, options = {}) {
        const other = input instanceof Request ? input : null;
        other?._check();
        super(options.body ?? other?._bytes, options.headers ?? other?.headers);
        this.url = other?.url ?? String(input);
        this.method = String(options.method ?? other?.method ?? 'GET').toUpperCase();
        if (this._bytes && ['GET','HEAD'].includes(this.method)) throw new TypeError('Unexpected request body');
        this.signal = options.signal ?? other?.signal ?? new AbortSignal();
        this.credentials = options.credentials ?? other?.credentials ?? 'same-origin';
    }
    clone() { return new Request(this); }
}
class Response extends Body {
    constructor(input = null, init = {}) {
        super(input, init.headers);
        this.status = init.status ?? 200;
        this.statusText = init.statusText ?? '';
        if (!Number.isInteger(this.status) || this.status < 200 || this.status > 599)
            throw new RangeError('Invalid response status');
        if ([204,205,304].includes(this.status) && this._bytes) throw new TypeError('Unexpected response body');
        this.ok = this.status < 300;
        this.url = init.url ?? '';
        this.signal = init.signal;
    }
    clone() {
        this._check();
        if (this._stream && !this._bytes) throw new TypeError('Cannot clone a streaming body');
        return new Response(this._bytes, this);
    }
    static json(value, init = {}) {
        const headers = new Headers(init.headers);
        if (!headers.has('content-type')) headers.set('content-type', 'application/json');
        return new Response(JSON.stringify(value), {...init, headers});
    }
}
)JS"
R"JS(
let requestID = 0;
async function http(request, url, head) {
    if (typeof _httpStart === 'undefined') throw new TypeError('HTTP transport unavailable in this build');
    const id = ++requestID;
    let headers = '';
    for (const [key, value] of request.headers) headers += key + ': ' + value + '\r\n';
    _httpStart(id, url, headers, head);
    const signal = request.signal;
    return new Promise((resolve, reject) => {
        let cancelled = false;
        function poll() {
            if (signal.aborted && !cancelled) { cancelled = true; reject(signal.reason); }
            const result = _httpPoll(id, signal.aborted);
            if (result === undefined) { setTimeout(poll, 1); return; }
            if (cancelled) return;
            if (!result?.status) { reject(new TypeError('Failed to fetch ' + url)); return; }
            try {
                const lines = result.headers.split(/\r?\n/);
                const statusText = lines.shift().split(' ').slice(2).join(' ');
                const headers = new Headers();
                for (const line of lines) {
                    const colon = line.indexOf(':');
                    if (colon > 0) headers.append(line.slice(0, colon), line.slice(colon + 1));
                }
                const body = head || [204,205,304].includes(result.status) ? null : result.data;
                resolve(new Response(body, {url, status:result.status, statusText, headers, signal}));
            } catch (e) { reject(e); }
        }
        poll();
    });
}

function localPath(url) {
    const path = decodeURIComponent(url.split(/[?#]/)[0]);
    if (path.includes('\0')) throw new TypeError('Invalid path');
    return path.replace(/^file:\/\/(?:localhost)?(?=\/)/i, '').replace(/^\/([a-z]:\/)/i, '$1');
}
async function fetch(input, options) {
    const req = new Request(input, options);
    const {method, signal} = req;
    const url = req.url.split('#')[0];
    const head = method === 'HEAD';
    if (!head && method !== 'GET') throw new TypeError('Asset fetch supports GET and HEAD');
    signal.throwIfAborted();
    if (/^https?:\/\//i.test(url)) return http(req, url, head);
    if (/^[a-z][\w+.-]+:/i.test(url) && !/^(?:res|file|blob|data):/i.test(url))
        throw new TypeError('Unsupported URL scheme');
    const inline = /^(blob|data):/i.test(url);
    // Capture a blob before its URL can be revoked, but allow cancellation
    // in the calling turn before doing file I/O.
    const snapshot = inline ? inlineAsset(url) : null;
    await Promise.resolve();
    signal.throwIfAborted();
    const asset = snapshot || _assetRead(localPath(url));
    if (!asset) return new Response(null, {url, status:404, statusText:'Not Found', signal});
    const headers = {'Content-Length': asset.data.byteLength, 'Content-Type':asset.type};
    return new Response(head ? null : asset.data, {url, statusText:'OK', headers, signal});
}

class ImageBitmap {
    constructor(image) { this._image = image; }
    _pixels() { return this._image; }
    get width() { return this._image?.width ?? 0; }
    get height() { return this._image?.height ?? 0; }
    close() { this._image = null; }
}
async function createImageBitmap(source, options = {}) {
    if (typeof options !== 'object' || arguments.length > 2) throw new TypeError('Image cropping is unsupported');
    const image = source instanceof Blob ? _loadImageData(source._data.buffer) : source._pixels?.();
    if (!image) throw new TypeError('Cannot decode image');
    const data = new Uint8Array(image.data);
    if (options.imageOrientation === 'flipY') {
        const stride = image.width * 4;
        for (let i = 0; i < Math.floor(image.height / 2); i++) {
            const start = i * stride, end = data.length - stride - start;
            const row = data.slice(start, start + stride);
            data.copyWithin(start, end, end + stride);
            data.set(row, end);
        }
    }
    return new ImageBitmap({...image, data});
}
const api = {ReadableStream, ProgressEvent, TextEncoder, TextDecoder, Blob, URL, atob, btoa, Headers, Request, Response,
             fetch, AbortController, AbortSignal, createImageBitmap, ImageBitmap};
Object.assign(globalThis, api);
Object.assign(window, api);
navigator.userAgent ??= 'MGFX';
globalThis._assetImageSource = url => /^(blob|data):/i.test(url) ? inlineAsset(url).data : localPath(url);
})();
)JS";
} // namespace

void registerFetchBindings(jsengine::Context& ctx, ResourceManager** manager, const std::filesystem::path* base) {
    registerAssets(ctx, manager, base);
#if defined(_WIN32) || defined(MGFX_FETCH_CURL)
    registerHTTP(ctx);
#endif
    ctx.eval(fetchPreamble, "fetch-preamble");
}
} // namespace mgfx
