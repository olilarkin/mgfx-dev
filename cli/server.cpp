#include "session.h"
#include "bundle.h"
#include "protocol_output.h"
#include <choc/text/choc_JSON.h>
#include <format>

namespace mgfx_cli {
namespace {
using View = choc::value::ValueView;
using mgfx::js_detail::jsonString;
using choc::json::toString;

struct Error : std::runtime_error {
    int code;
    Error(int c, const std::string& msg) : std::runtime_error(msg), code(c) {}
};

std::string stringArg(View params, std::string_view name) {
    auto item = params[name];
    if (!item.isString() || item.getString().empty() || item.getString().find('\0') != std::string::npos)
        throw Error(-32602, "Expected string " + std::string(name));
    return std::string(item.getString());
}

class Server {
    std::string file;
    RenderOptions settings;
    std::optional<bundle::TempDirectory> unpacked;
    std::unique_ptr<Session> session;
    std::vector<Input> events;

    std::string status() const {
        return std::format(R"({{"frame":{},"timeMs":{},"width":{},"height":{}}})", session->frame,
            std::max(0, session->frame - 1) * 1000.0 / settings.fps, settings.width, settings.height);
    }

    std::string load() {
        // Widget bindings belong to one context at a time.
        session.reset();
        unpacked.reset();
        events.clear();
        clearDiagnostic();
        fs::path script = file;
        if (script.extension() == ".bundle" || bundle::hasFooter(script)) {
            unpacked.emplace(fs::temp_directory_path());
            script = bundle::extract(script, unpacked->path, false);
        }
        auto next = std::make_unique<Session>();
        if (!next->load(script, settings)) throw Error(-32001, "Sketch load failed");
        session = std::move(next);
        return status();
    }

public:
    bool stopping = false;

    std::string call(std::string_view method, View params) {
        if (method == "shutdown") { stopping = true; return "null"; }
        if (method == "errors") return lastDiagnostic().empty() ? "null" : std::string(lastDiagnostic());
        if (method == "load") {
            auto path = stringArg(params, "path");
            std::vector<std::string> args{"-o", "unused.png"};
            for (auto key : {"width", "height", "seed", "fps"}) {
                if (params.hasObjectMember(key)) {
                    if (!params[key].isInt()) throw Error(-32602, "Expected integers");
                    args.insert(args.end(), {"--" + std::string(key), toString(params[key])});
                }
            }
            if (params.hasObjectMember("preset")) args.insert(args.end(), {"--params", stringArg(params, "preset")});
            try { settings = parseRender(args, false); }
            catch (const std::exception& e) { throw Error(-32602, e.what()); }
            file = path;
            return load();
        }
        if (method == "reload" && !file.empty()) return load();
        if (method != "inspect" && method != "input" && method != "step" && method != "capture" &&
            method != "set" && method != "reload") throw Error(-32601, "Method not found");
        if (!session || session->failed) throw Error(-32002, "Load or reload a sketch first");
        if (method == "inspect") {
            std::string details;
            if (!session->js.evaluateString(
                "JSON.stringify({params:mgfx.params.list(),state:typeof mgfx.inspect === 'function' ? mgfx.inspect() : null})",
                details)) throw Error(-32003, "Inspection failed");
            return R"({"runtime":)" + status() + R"(,"sketch":)" + toString(choc::json::parse(details)) + "}";
        }
        if (method == "set") {
            if (!params["values"].isObject()) throw Error(-32602, "Expected values object");
            auto data = jsonString(toString(params["values"]));
            std::string error;
            if (!session->js.evaluateString("(() => { try { mgfx.params.apply(JSON.parse(" + data +
                    ")); return ''; } catch(e) { return String(e); } })()", error))
                throw Error(-32003, "Parameter update failed");
            if (!error.empty()) throw Error(-32602, error);
        } else if (method == "input") {
            std::istringstream line("1 " + stringArg(params, "event"));
            Input input;
            std::string extra;
            if (!readEvent(line, input) || (line >> extra)) throw Error(-32602, "Invalid input");
            events.push_back(input);
        } else if (method == "step") {
            int64_t count = 1;
            if (params.hasObjectMember("frames")) {
                if (!params["frames"].isInt()) throw Error(-32602, "Expected integer frames");
                count = params["frames"].getInt64();
            }
            if (count < 1 || count > 10000 || count > std::numeric_limits<int>::max() - session->frame)
                throw Error(-32602, "Expected 1..10000 frames");
            while (count-- > 0) {
                if (!session->step(session->frame * 1000.0 / settings.fps, events))
                    throw Error(-32003, "Frame failed");
                events.clear();
            }
        } else if (method == "capture") {
            auto target = stringArg(params, "path");
            if (!target.ends_with(".png") || (fs::exists(target) && fs::equivalent(target, file)))
                throw Error(-32602, "Choose a separate PNG file");
            if (!mgfx::Screenshot::save(session->bitmap.pixmap(), target, 90, {}, false))
                throw Error(-32004, "Cannot write capture");
        }
        return status();
    }
};
}

int serve() {
    ProtocolOutput replies;
    enableJsonDiagnostics();
    if (mgfx::JsContext::defaultEngineType() == mgfx::JsEngineType::JavaScriptCore)
        std::cerr.setstate(std::ios_base::failbit);
    Server server;
    for (std::string line; !server.stopping && std::getline(std::cin, line);) {
        std::string id = "null", body;
        bool notification = false;
        auto error = [&](int code, std::string_view message) {
            return std::format(R"("error":{{"code":{},"message":{}}})", code, jsonString(message));
        };
        try {
            auto request = choc::json::parseValue(line);
            if (!request.isObject() || !request["jsonrpc"].isString() ||
                request["jsonrpc"].getString() != "2.0" || !request["method"].isString())
                throw Error(-32600, "Invalid request");
            notification = !request.hasObjectMember("id");
            if (!notification) {
                auto value = request["id"];
                if (!value.isInt() && !value.isString() && !value.isVoid())
                    throw Error(-32600, "Invalid id");
                id = toString(value);
            }
            auto params = request.hasObjectMember("params") ? choc::value::Value(request["params"]) : choc::json::create();
            if (!params.isObject()) throw Error(-32602, "Expected named parameters");
            body = R"("result":)" + server.call(request["method"].getString(), params);
        } catch (const choc::json::ParseError&) {
            body = error(-32700, "Parse error");
        } catch (const Error& e) {
            body = error(e.code, e.what());
        } catch (const ModuleError& e) {
            report("compile", e.what(), {}, 0, 0, e.stack);
            body = error(-32001, e.what());
        } catch (const std::exception& e) {
            body = error(-32000, e.what());
        }
        if (!notification) replies.send(R"({"jsonrpc":"2.0","id":)" + id + "," + body + "}");
    }
    return 0;
}
}
