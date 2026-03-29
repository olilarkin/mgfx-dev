#include "particle_shapes.h"
#include "mcp_server.h"
#include "example_app.h"
#include "include/core/SkCanvas.h"
#include <chrono>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>

#ifdef MGFX_HAS_WEBVIEW
#include "mgfx_subview.h"
#include "mgfx_webview_subview.h"
#endif

namespace {

// Base64 decode for receiving binary shape data from WebView
std::vector<uint8_t> base64Decode(const std::string& encoded) {
    static const std::string chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> out;
    out.reserve(encoded.size() * 3 / 4);

    uint32_t val = 0;
    int bits = -8;
    for (char c : encoded) {
        if (c == '=' || c == '\n' || c == '\r') continue;
        auto pos = chars.find(c);
        if (pos == std::string::npos) continue;
        val = (val << 6) + static_cast<uint32_t>(pos);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

// Simple JSON string extraction: find "key":"value" and return value
std::string extractJsonString(const std::string& json, const std::string& key) {
    std::string searchKey = "\"" + key + "\":\"";
    auto start = json.find(searchKey);
    if (start == std::string::npos) return "";
    start += searchKey.length();

    std::string result;
    bool escaped = false;
    for (size_t i = start; i < json.size(); ++i) {
        if (escaped) {
            result += json[i];
            escaped = false;
        } else if (json[i] == '\\') {
            result += json[i];
            escaped = true;
        } else if (json[i] == '"') {
            break;
        } else {
            result += json[i];
        }
    }
    return result;
}

std::string escapeJS(const std::string& s) {
    std::string result;
    result.reserve(s.size() * 2);
    for (char c : s) {
        switch (c) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += c; break;
        }
    }
    return result;
}

} // namespace

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("particle_shapes_demo", "GPU particle shape morphing with AI code generation");
    bool mcpMode = false;
    int mcpPort = 0;
    args.addFlag("mcp", '\0', "Run as MCP stdio server", &mcpMode);
    args.addInt("mcp-port", '\0', "Run MCP HTTP server on this port (0 = auto)", &mcpPort);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // --mcp-port implies MCP mode
    if (mcpPort > 0) mcpMode = true;

    // Deferred pointers - tools are registered now but callbacks check these
    ParticleShapes* demoPtr = nullptr;
    mgfx::Context* ctxPtr = nullptr;
#ifdef MGFX_HAS_WEBVIEW
    mgfx::WebViewSubView* webViewPtr_mcp = nullptr;
#endif

    // Start MCP server immediately (before GPU init which takes seconds)
    // Tools are registered with all schemas so tools/list works right away
    std::unique_ptr<McpServer> mcpServer;
    if (mcpMode) {
        auto transport = (mcpPort > 0) ? McpServer::Transport::Http : McpServer::Transport::Stdio;
        mcpServer = std::make_unique<McpServer>(transport, mcpPort > 0 ? mcpPort : 0);

        mcpServer->addTool(
            "set_shape",
            "Set particle shape using a JavaScript function. The function shape(i, count) "
            "should return {x, y, z, r, g, b} for each particle index i (0 to count-1). "
            "Coordinates should be in roughly [-2, 2] range. Colors are [0, 1]. "
            "Optional animation fields: vx/vy/vz (velocity oscillation amplitude), "
            "orbitSpeed (rad/s), orbitRadius (orbit distance from target position).",
            R"json({"type":"object","properties":{"code":{"type":"string","description":"JavaScript shape(i, count) function returning {x, y, z, r, g, b} and optionally {vx, vy, vz, orbitSpeed, orbitRadius} for per-particle GPU animation"}},"required":["code"]})json",
            [&](const std::string& argsJson) -> std::string {
                if (!demoPtr) return "App still initializing, please retry in a moment";
                std::string code = McpServer::extractString(argsJson, "code");
                if (code.empty()) return "Error: 'code' parameter is required";

                std::string error = demoPtr->evaluateShapeCode(code);
                if (!error.empty()) return "Error: " + error;

#ifdef MGFX_HAS_WEBVIEW
                if (webViewPtr_mcp && ctxPtr) {
                    ctxPtr->postUpdate([wv = webViewPtr_mcp, code]() {
                        std::string escaped = escapeJS(code);
                        wv->evaluateJS("if(editor) editor.setValue(\"" + escaped + "\")");
                    });
                }
#endif
                return "Shape applied to " + std::to_string(demoPtr->particleCount()) + " particles";
            }
        );

        mcpServer->addTool(
            "set_params",
            "Adjust particle visualization parameters.",
            R"json({"type":"object","properties":{"lerp_speed":{"type":"number","description":"Morphing speed 0.01-0.3"},"particle_size":{"type":"number","description":"Particle size 0.003-0.05"}}})json",
            [&](const std::string& argsJson) -> std::string {
                if (!demoPtr) return "App still initializing, please retry in a moment";
                auto tryFloat = [&](const std::string& key, float& target) {
                    auto val = McpServer::extractRaw(argsJson, key);
                    if (val != "null" && !val.empty()) try { target = std::stof(val); } catch (...) {}
                };
                tryFloat("lerp_speed", demoPtr->lerpSpeed_);
                tryFloat("particle_size", demoPtr->particleSize_);
                return "Parameters updated";
            }
        );

        mcpServer->addTool(
            "set_svg",
            "Set particle shape from SVG path data. Particles are distributed along the vector paths "
            "using exact Bezier curve sampling (no rasterization). Accepts SVG 'd' attribute strings.",
            R"json({"type":"object","properties":{"path_data":{"type":"string","description":"SVG path 'd' attribute string(s). Multiple paths separated by newlines."},"r":{"type":"number","description":"Red color 0-1 (default 1)"},"g":{"type":"number","description":"Green color 0-1 (default 1)"},"b":{"type":"number","description":"Blue color 0-1 (default 1)"},"depth":{"type":"number","description":"Z extrusion amount (default 0 = flat)"}},"required":["path_data"]})json",
            [&](const std::string& argsJson) -> std::string {
                if (!demoPtr) return "App still initializing, please retry in a moment";
                std::string pathData = McpServer::extractString(argsJson, "path_data");
                if (pathData.empty()) return "Error: 'path_data' parameter is required";

                float r = 1.0f, g = 1.0f, b = 1.0f, depth = 0.0f;
                auto rv = McpServer::extractRaw(argsJson, "r");
                auto gv = McpServer::extractRaw(argsJson, "g");
                auto bv = McpServer::extractRaw(argsJson, "b");
                auto dv = McpServer::extractRaw(argsJson, "depth");
                if (rv != "null" && !rv.empty()) try { r = std::stof(rv); } catch (...) {}
                if (gv != "null" && !gv.empty()) try { g = std::stof(gv); } catch (...) {}
                if (bv != "null" && !bv.empty()) try { b = std::stof(bv); } catch (...) {}
                if (dv != "null" && !dv.empty()) try { depth = std::stof(dv); } catch (...) {}

                std::string error = demoPtr->setSVGShape(pathData, r, g, b, depth);
                if (!error.empty()) return "Error: " + error;
                return "SVG shape applied to " + std::to_string(demoPtr->particleCount()) + " particles";
            }
        );

        mcpServer->addTool(
            "set_text",
            "Set particle shape from text string. Uses system fonts to extract glyph outlines "
            "and distributes particles along the letterforms. Supports filled mode for solid text "
            "and Z extrusion for 3D depth.",
            R"json({"type":"object","properties":{"text":{"type":"string","description":"Text to render as particles"},"font":{"type":"string","description":"Font family name (e.g. 'Helvetica', 'Georgia'). Empty = system default."},"size":{"type":"number","description":"Font size in points (default 64). Larger = more outline detail."},"r":{"type":"number","description":"Red color 0-1 (default 1)"},"g":{"type":"number","description":"Green color 0-1 (default 1)"},"b":{"type":"number","description":"Blue color 0-1 (default 1)"},"depth":{"type":"number","description":"Z extrusion depth (default 0 = flat)"},"filled":{"type":"boolean","description":"Fill glyph interiors with particles (default false = outline only)"}},"required":["text"]})json",
            [&](const std::string& argsJson) -> std::string {
                if (!demoPtr) return "App still initializing, please retry in a moment";
                std::string text = McpServer::extractString(argsJson, "text");
                if (text.empty()) return "Error: 'text' parameter is required";

                std::string fontFamily = McpServer::extractString(argsJson, "font");
                float fontSize = 64.0f;
                float r = 1.0f, g = 1.0f, b = 1.0f, depth = 0.0f;
                bool filled = false;

                auto tryFloat = [&](const std::string& key, float& target) {
                    auto val = McpServer::extractRaw(argsJson, key);
                    if (val != "null" && !val.empty()) try { target = std::stof(val); } catch (...) {}
                };
                tryFloat("size", fontSize);
                tryFloat("r", r);
                tryFloat("g", g);
                tryFloat("b", b);
                tryFloat("depth", depth);

                auto filledVal = McpServer::extractRaw(argsJson, "filled");
                if (filledVal == "true") filled = true;

                std::string error = demoPtr->setTextShape(text, fontFamily, fontSize, r, g, b, depth, filled);
                if (!error.empty()) return "Error: " + error;
                return "Text shape '" + text + "' applied to " + std::to_string(demoPtr->particleCount()) + " particles"
                    + (filled ? " (filled)" : " (outline)");
            }
        );

        mcpServer->addTool(
            "set_sliders",
            "Add custom ImGui sliders that control animation parameters in real-time. "
            "Each slider is bound to a scale factor: velocityScale (wave amplitude), "
            "waveSpeedScale (wave speed), spinScale (rotation speed), orbitScale (orbit speed/radius). "
            "Call with an empty sliders array to clear all custom sliders.",
            R"json({"type":"object","properties":{"sliders":{"type":"array","items":{"type":"object","properties":{"name":{"type":"string","description":"Slider label"},"target":{"type":"string","enum":["velocityScale","waveSpeedScale","spinScale","orbitScale"],"description":"Which animation scale factor this controls"},"min":{"type":"number","description":"Minimum value (default 0)"},"max":{"type":"number","description":"Maximum value (default 2)"},"value":{"type":"number","description":"Initial value (default 1)"}},"required":["name","target"]},"description":"Array of slider definitions"}},"required":["sliders"]})json",
            [&](const std::string& argsJson) -> std::string {
                if (!demoPtr) return "App still initializing, please retry in a moment";

                // Clear existing sliders
                demoPtr->clearSliders();
                // Reset scale factors to 1.0
                demoPtr->velocityScale_ = 1.0f;
                demoPtr->waveSpeedScale_ = 1.0f;
                demoPtr->spinScale_ = 1.0f;
                demoPtr->orbitScale_ = 1.0f;

                // Parse slider array manually from JSON
                // Find "sliders":[ ... ]
                auto slidersStart = argsJson.find("\"sliders\"");
                if (slidersStart == std::string::npos) return "No sliders array found";

                auto arrStart = argsJson.find('[', slidersStart);
                if (arrStart == std::string::npos) return "Invalid sliders format";

                // Parse each slider object
                int sliderIdx = 0;
                size_t pos = arrStart + 1;
                while (pos < argsJson.size() && sliderIdx < ParticleShapes::kMaxSliders) {
                    auto objStart = argsJson.find('{', pos);
                    if (objStart == std::string::npos) break;
                    auto objEnd = argsJson.find('}', objStart);
                    if (objEnd == std::string::npos) break;

                    std::string obj = argsJson.substr(objStart, objEnd - objStart + 1);

                    std::string name = McpServer::extractString(obj, "name");
                    std::string target = McpServer::extractString(obj, "target");
                    if (name.empty() || target.empty()) { pos = objEnd + 1; continue; }

                    float minVal = 0.0f, maxVal = 2.0f, value = 1.0f;
                    auto mv = McpServer::extractRaw(obj, "min");
                    auto xv = McpServer::extractRaw(obj, "max");
                    auto vv = McpServer::extractRaw(obj, "value");
                    if (mv != "null" && !mv.empty()) try { minVal = std::stof(mv); } catch (...) {}
                    if (xv != "null" && !xv.empty()) try { maxVal = std::stof(xv); } catch (...) {}
                    if (vv != "null" && !vv.empty()) try { value = std::stof(vv); } catch (...) {}

                    auto& s = demoPtr->sliders_[sliderIdx];
                    s.name = name;
                    s.target = target;
                    s.min = minVal;
                    s.max = maxVal;
                    s.value = value;
                    s.active = true;

                    // Apply initial value
                    float* scalePtr = demoPtr->scaleForTarget(target);
                    if (scalePtr) *scalePtr = value;

                    sliderIdx++;
                    pos = objEnd + 1;
                }

                return "Added " + std::to_string(sliderIdx) + " custom slider(s)";
            }
        );

        mcpServer->start();
        std::cerr << "MCP server ready\n";
    }

    mgfx::Config config;
    config.title = "Particle Shapes";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    ParticleShapes demo(*ctx);

    // Wire up deferred MCP pointers now that demo exists
    demoPtr = &demo;
    ctxPtr = ctx.get();

    auto lastTime = std::chrono::high_resolution_clock::now();

#ifdef MGFX_HAS_WEBVIEW
    // Get API key from environment
    const char* apiKeyEnv = std::getenv("ANTHROPIC_API_KEY");
    std::string apiKey = apiKeyEnv ? apiKeyEnv : "";

    // Editor panel width (right side)
    float editorWidth = static_cast<float>(window->width()) * 0.38f;
    bool editorVisible = false;

    mgfx::WebViewSubView* webView = nullptr;

    // Create WebView for the editor panel
    mgfx::WebViewConfig webConfig{};
    webConfig.opaque = false;
    webConfig.enableDevTools = true;
    webConfig.customUrlScheme = "mgfx";
    webConfig.webRoot = "particles_web";

    auto webViewPtr = std::make_unique<mgfx::WebViewSubView>(webConfig);
    webView = webViewPtr.get();

    // Handle messages from WebView
    webView->setMessageCallback([&](const std::string& json) {
        if (json.find("\"type\":\"ready\"") != std::string::npos) {
            if (!apiKey.empty()) {
                webView->evaluateJS("setApiKey(\"" + escapeJS(apiKey) + "\")");
            } else {
                webView->evaluateJS("setApiKey('')");
            }
            webView->evaluateJS("setParticleCount(" + std::to_string(demo.particleCount()) + ")");
        }
        else if (json.find("\"type\":\"shape_data\"") != std::string::npos) {
            std::string b64 = extractJsonString(json, "data");
            auto bytes = base64Decode(b64);

            int count = demo.particleCount();
            size_t expectedSize = static_cast<size_t>(count) * 6 * sizeof(float);

            if (bytes.size() >= expectedSize) {
                const auto* floatData = reinterpret_cast<const float*>(bytes.data());
                demo.setCustomTargets(floatData, count);
            }
        }
        else if (json.find("\"type\":\"error\"") != std::string::npos) {
            std::string msg = extractJsonString(json, "message");
            std::cerr << "[Shape Error] " << msg << "\n";
        }
    });

    webView->setReadyCallback([webView]() {
        webView->loadFile("editor.html");
    });

    // Attach WebView as right-side panel
    mgfx::SubViewConfig subConfig{};
    subConfig.x = static_cast<float>(window->width()) - editorWidth;
    subConfig.y = 0;
    subConfig.width = editorWidth;
    subConfig.height = static_cast<float>(window->height());
    subConfig.transparent = false;
    subConfig.interactionEnabled = true;

    if (window->addSubView(std::move(webViewPtr), subConfig)) {
        demo.setHasEditor(true);
        // Start collapsed - press Escape to show
        window->subViewAt(0)->hide();
        std::cerr << "Particle Shapes - press Escape to toggle editor\n";
    }
#endif

    // Set WebView pointer for MCP editor sync
#ifdef MGFX_HAS_WEBVIEW
    webViewPtr_mcp = webView;
#endif

    // Skia render callback (enables postprocess pipeline path in window)
    window->setSkiaRenderCallback([](SkCanvas*) {
        // Intentionally empty — particle rendering happens in the WebGPU callback below.
        // This callback's existence triggers the window's postprocess pipeline integration.
    });

    // Render callback
    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        demo.onUpdate(dt);
        demo.onRender(encoder);
    });

    window->setImGuiCallback([&]() {
        demo.onImGui();
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);

#ifdef MGFX_HAS_WEBVIEW
        // Handle resize
        if (event.type == mgfx::Event::Type::WindowResized) {
            if (editorVisible && window->subViewCount() > 0) {
                editorWidth = static_cast<float>(window->width()) * 0.38f;
                float x = static_cast<float>(window->width()) - editorWidth;
                window->subViewAt(0)->setBounds(x, 0, editorWidth,
                                                static_cast<float>(window->height()));
            }
        }

        // Escape toggles editor
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 27) {
            if (window->subViewCount() > 0) {
                editorVisible = !editorVisible;
                auto* sv = window->subViewAt(0);
                if (editorVisible) {
                    editorWidth = static_cast<float>(window->width()) * 0.38f;
                    float x = static_cast<float>(window->width()) - editorWidth;
                    sv->setBounds(x, 0, editorWidth, static_cast<float>(window->height()));
                    sv->show();
                } else {
                    sv->hide();
                }
            }
        }
#endif
    });

    ctx->run(args.toRunOptions());

    if (mcpServer) {
        mcpServer->stop();
    }

    return 0;
}
