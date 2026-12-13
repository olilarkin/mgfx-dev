/**
 * Node Editor Demo
 *
 * Demonstrates the native MGFX node editor with:
 * - Creating and connecting nodes
 * - Pan and zoom navigation
 * - Context menu for adding nodes
 * - Save/load graph to JSON
 * - Built-in math and basic nodes
 *
 * Controls:
 *   Left drag on title: Move nodes
 *   Left drag on slot: Connect nodes
 *   Middle drag / Space+drag: Pan view
 *   Scroll wheel: Zoom
 *   Right click: Context menu
 *   Delete/Backspace: Delete selected
 *   Ctrl+A: Select all
 *   Home: Fit view to content
 *   Arrow keys: Move selected nodes
 *   Shift+Arrows: Navigate between nodes
 */

#include "example_app.h"
#include <mgfx/mgfx_node_editor.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_popup_menu.h>
#include <mgfx/mgfx_dialogs.h>

#include "include/core/SkCanvas.h"

#include <SDL3/SDL.h>

#include <fstream>

namespace {
mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    auto k = static_cast<uint32_t>(keycode);
    // Letters (SDL keycodes are lowercase ASCII)
    if (k >= SDLK_A && k <= SDLK_Z) {
        return static_cast<mgfx::WidgetKey>(
            static_cast<int>(mgfx::WidgetKey::A) + (k - SDLK_A));
    }
    // Numbers
    if (k >= SDLK_0 && k <= SDLK_9) {
        return static_cast<mgfx::WidgetKey>(
            static_cast<int>(mgfx::WidgetKey::Num0) + (k - SDLK_0));
    }
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_BACKSPACE: return mgfx::WidgetKey::Backspace;
        case SDLK_DELETE: return mgfx::WidgetKey::Delete;
        case SDLK_INSERT: return mgfx::WidgetKey::Insert;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_HOME: return mgfx::WidgetKey::Home;
        case SDLK_END: return mgfx::WidgetKey::End;
        case SDLK_PAGEUP: return mgfx::WidgetKey::PageUp;
        case SDLK_PAGEDOWN: return mgfx::WidgetKey::PageDown;
        default: return mgfx::WidgetKey::Unknown;
    }
}
} // namespace
#include <sstream>
#include <iostream>

namespace {

// Helper to get native window handle from SDL_Window
void* getNativeWindowHandle(SDL_Window* sdlWindow)
{
    if (!sdlWindow) return nullptr;

#ifdef __APPLE__
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
        nullptr
    );
#elif defined(_WIN32)
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );
#elif defined(__linux__)
    // On Linux, dialogs belong to the SDL window
    return sdlWindow;
#else
    return nullptr;
#endif
}

} // namespace

using namespace mgfx;
using namespace mgfx::nodes;

class NodeEditorDemo {
public:
    NodeEditorDemo(Context& ctx)
        : mWindow(ctx.windows()[0])
        , mDialogs(getNativeWindowHandle(mWindow->sdlWindow()))
    {
        // Register built-in nodes
        registerBuiltinNodes();

        // Create widget context
        mWidgetContext = std::make_unique<WidgetContext>(mWindow);

        // Create node canvas covering entire window
        mCanvas = mWidgetContext->root()->createChild<NodeCanvas>(
            Rect(0, 0, static_cast<float>(mWindow->width()),
                      static_cast<float>(mWindow->height()))
        );

        // Set up context menu
        mCanvas->setContextMenuCallback([this](float x, float y, NodeId nodeUnderCursor, LinkId linkUnderCursor) {
            showContextMenu(x, y, nodeUnderCursor, linkUnderCursor);
        });

        // Create some initial nodes
        createInitialGraph();

        // Set up Skia render callback
        mWindow->setSkiaRenderCallback([this](SkCanvas* skCanvas) {
            onRender(skCanvas);
        });

        // Handle events for widgets
        mWindow->setEventCallback([this](const Event& event) {
            onEvent(event);
        });
    }

    void onRender(SkCanvas* skCanvas) {
        // Execute graph to update values
        mCanvas->graph().execute();

        // Apply display scale for HiDPI
        float scale = mWindow->displayScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Create Canvas2D and draw widgets
        Canvas2D canvas(skCanvas);

        // Background
        canvas.setFillStyle(0xFF1a1a1a);
        canvas.fillRect(0, 0, static_cast<float>(mWindow->width()),
                              static_cast<float>(mWindow->height()));

        // Draw widget tree
        mWidgetContext->drawAll(canvas);

        skCanvas->restore();
    }

    void onEvent(const Event& event) {
        // Convert SDL events to widget events
        switch (event.type) {
            case Event::Type::MouseButtonDown: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchMouseDown(
                    event.button.x, event.button.y,
                    static_cast<MouseButton>(1 << (event.button.button - 1)),
                    mods);
                break;
            }

            case Event::Type::MouseButtonUp: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchMouseUp(
                    event.button.x, event.button.y,
                    static_cast<MouseButton>(1 << (event.button.button - 1)),
                    mods);
                break;
            }

            case Event::Type::MouseMotion: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchMouseMove(
                    event.motion.x, event.motion.y,
                    mods);
                break;
            }

            case Event::Type::MouseWheel: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchMouseWheel(
                    event.wheel.mouseX, event.wheel.mouseY,
                    event.wheel.x, event.wheel.y,
                    mods);
                break;
            }

            case Event::Type::KeyDown: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchKeyDown(
                    sdlToWidgetKey(event.key.keycode),
                    mods);
                break;
            }

            case Event::Type::KeyUp: {
                Modifiers mods;
                mods.shift = (event.key.mod & KeyMod::Shift) != KeyMod::None;
                mods.ctrl = (event.key.mod & KeyMod::Ctrl) != KeyMod::None;
                mods.alt = (event.key.mod & KeyMod::Alt) != KeyMod::None;
                mods.gui = (event.key.mod & KeyMod::Gui) != KeyMod::None;
                mWidgetContext->dispatchKeyUp(
                    sdlToWidgetKey(event.key.keycode),
                    mods);
                break;
            }

            case Event::Type::WindowResized:
                mCanvas->setBounds(Rect(0, 0,
                    static_cast<float>(mWindow->width()),
                    static_cast<float>(mWindow->height())));
                break;

            default:
                break;
        }
    }

    void createInitialGraph() {
        auto& graph = mCanvas->graph();

        // Create a simple math graph: Number + Number = Watch
        auto num1 = std::make_unique<NumberNode>();
        num1->setPosition(50, 50);
        num1->setValue(10.0);
        NodeId num1Id = graph.addNode(std::move(num1));

        auto num2 = std::make_unique<NumberNode>();
        num2->setPosition(50, 150);
        num2->setValue(20.0);
        NodeId num2Id = graph.addNode(std::move(num2));

        auto add = std::make_unique<MathNode>(MathNode::Operation::Add);
        add->setPosition(250, 100);
        NodeId addId = graph.addNode(std::move(add));

        auto watch = std::make_unique<WatchNode>();
        watch->setPosition(450, 100);
        NodeId watchId = graph.addNode(std::move(watch));

        // Connect nodes
        graph.connect(num1Id, 0, addId, 0);  // num1 -> add.A
        graph.connect(num2Id, 0, addId, 1);  // num2 -> add.B
        graph.connect(addId, 0, watchId, 0); // add.Result -> watch

        // Execute to propagate values
        graph.execute();

        // Fit view to show all nodes
        mCanvas->fitToContent();
    }

    void showContextMenu(float graphX, float graphY, NodeId nodeUnderCursor, LinkId linkUnderCursor) {
        mPendingNodeX = graphX;
        mPendingNodeY = graphY;

        dialogs::PopupMenu menu;

        if (nodeUnderCursor != kInvalidNodeId) {
            // Node context menu
            menu.addItem("Delete", dialogs::MenuItemFlags::None, 200);
        } else if (linkUnderCursor != kInvalidLinkId) {
            // Link context menu
            auto count = mCanvas->selectedLinks().size();
            if (count > 1) {
                menu.addItem("Delete Connections", dialogs::MenuItemFlags::None, 200);
            } else {
                menu.addItem("Delete Connection", dialogs::MenuItemFlags::None, 200);
            }
        } else {
            // Empty space context menu
            menu.addTitle("Add Node");
            // Basic nodes
            menu.addItem("Number", dialogs::MenuItemFlags::None, 1);
            menu.addItem("Watch", dialogs::MenuItemFlags::None, 2);
            menu.addItem("Time", dialogs::MenuItemFlags::None, 3);
            menu.addSeparator();
            // Math nodes submenu
            auto mathSubmenu = std::make_unique<dialogs::PopupMenu>();
            mathSubmenu->addItem("Add", dialogs::MenuItemFlags::None, 10);
            mathSubmenu->addItem("Subtract", dialogs::MenuItemFlags::None, 11);
            mathSubmenu->addItem("Multiply", dialogs::MenuItemFlags::None, 12);
            mathSubmenu->addItem("Divide", dialogs::MenuItemFlags::None, 13);
            mathSubmenu->addItem("Power", dialogs::MenuItemFlags::None, 14);
            mathSubmenu->addItem("Modulo", dialogs::MenuItemFlags::None, 15);
            mathSubmenu->addItem("Min", dialogs::MenuItemFlags::None, 16);
            mathSubmenu->addItem("Max", dialogs::MenuItemFlags::None, 17);
            menu.addSubmenu("Math", std::move(mathSubmenu));
            menu.addSeparator();
            // File operations
            menu.addItem("Save Graph...", dialogs::MenuItemFlags::None, 100);
            menu.addItem("Load Graph...", dialogs::MenuItemFlags::None, 101);
        }

        // Get mouse position in screen coords
        float canvasX, canvasY;
        mCanvas->graphToCanvas(graphX, graphY, canvasX, canvasY);

        mDialogs.showPopupMenu(
            menu,
            canvasX,
            canvasY,
            [this](const dialogs::MenuSelection& selection) {
                onMenuSelection(selection.tag);
            }
        );
    }

    void onMenuSelection(int tag) {
        if (tag < 0) return;

        std::unique_ptr<Node> node;

        switch (tag) {
            case 1:  node = std::make_unique<NumberNode>(); break;
            case 2:  node = std::make_unique<WatchNode>(); break;
            case 3:  node = std::make_unique<TimeNode>(); break;
            case 10: node = std::make_unique<MathNode>(MathNode::Operation::Add); break;
            case 11: node = std::make_unique<MathNode>(MathNode::Operation::Subtract); break;
            case 12: node = std::make_unique<MathNode>(MathNode::Operation::Multiply); break;
            case 13: node = std::make_unique<MathNode>(MathNode::Operation::Divide); break;
            case 14: node = std::make_unique<MathNode>(MathNode::Operation::Power); break;
            case 15: node = std::make_unique<MathNode>(MathNode::Operation::Modulo); break;
            case 16: node = std::make_unique<MathNode>(MathNode::Operation::Min); break;
            case 17: node = std::make_unique<MathNode>(MathNode::Operation::Max); break;
            case 100: saveGraph(); return;
            case 101: loadGraph(); return;
            case 200: mCanvas->deleteSelected(); return;
            default: return;
        }

        if (node) {
            node->setPosition(mPendingNodeX, mPendingNodeY);
            NodeId id = mCanvas->graph().addNode(std::move(node));
            mCanvas->clearSelection();
            mCanvas->selectNode(id);
        }
    }

    void saveGraph() {
        auto path = mDialogs.promptForFile(
            dialogs::FileDialogMode::Save,
            "json",
            "graph.json"
        );
        if (path) {
            std::string json = mCanvas->graph().serialize();
            std::ofstream file(*path);
            if (file) {
                file << json;
                std::cout << "Saved graph to: " << path->string() << "\n";
            }
        }
    }

    void loadGraph() {
        auto path = mDialogs.promptForFile(
            dialogs::FileDialogMode::Open,
            "json"
        );
        if (path) {
            std::ifstream file(*path);
            if (!file) return;

            std::stringstream buffer;
            buffer << file.rdbuf();
            std::string json = buffer.str();

            bool success = mCanvas->graph().deserialize(json, [](const std::string& type) {
                return NodeRegistry::create(type);
            });

            if (success) {
                std::cout << "Loaded graph from: " << path->string() << "\n";
                mCanvas->graph().execute();
                mCanvas->fitToContent();
            }
        }
    }

private:
    Window* mWindow;
    dialogs::DialogContext mDialogs;
    std::unique_ptr<WidgetContext> mWidgetContext;
    NodeCanvas* mCanvas = nullptr;
    float mPendingNodeX = 0;
    float mPendingNodeY = 0;
};

int main(int argc, char* argv[]) {
    ArgParser args("node_editor_demo", "Native node graph editor demo");
    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    Config config;
    config.title = "Node Editor Demo";
    config.width = 1024;
    config.height = 768;
    args.applyToConfig(config);

    auto ctx = Context::Create(config);
    if (!ctx) return 1;

    NodeEditorDemo demo(*ctx);

    ctx->run(args.toRunOptions());
    return 0;
}
