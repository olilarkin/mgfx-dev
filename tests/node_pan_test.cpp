#include <mgfx/mgfx_node_canvas.h>

int main() {
    using namespace mgfx;
    nodes::NodeCanvas canvas({0, 0, 400, 300});
    auto* node = canvas.graph().createNode<nodes::Node>();
    node->setPosition(40, 40);
    node->setSize(100, 80);
    auto drag = [&] {
        canvas.onMouseDown(80, 60, MouseButton::Left, {});
        canvas.onMouseDrag(90, 60, 10, 0, {});
        canvas.onMouseUp(90, 60, MouseButton::Left, {});
    };

    canvas.onKeyDown(WidgetKey::Space, {});
    if (canvas.onKeyUp(WidgetKey::Enter, {})) return 1;
    drag();
    if (canvas.panX() != 10 || node->x() != 40) return 2;
    if (!canvas.onKeyUp(WidgetKey::Space, {})) return 3;
    drag();
    if (canvas.panX() != 10 || node->x() != 50) return 4;
    canvas.onKeyDown(WidgetKey::Space, {});
    canvas.onFocusLost();
    drag();
    return canvas.panX() == 10 && node->x() == 60 ? 0 : 5;
}
