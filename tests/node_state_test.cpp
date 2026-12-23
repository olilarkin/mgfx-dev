#include <mgfx/mgfx_node_registry.h>

using namespace mgfx::nodes;

struct TextNode : Node {
    std::string text;
    std::optional<std::string> saveState() const override { return text; }
    bool loadState(const std::string& value) override { text = value; return true; }
};

int main() {
    registerBuiltinNodes();
    NodeGraph graph;
    auto* number = graph.createNode<NumberNode>();
    auto* watch = graph.createNode<WatchNode>();
    graph.connect(number->id(), 0, watch->id(), 0);

    for (double value : {42.0, -1.234567890123456e-90, 0.0}) {
        number->setValue(value);
        NodeGraph copy;
        if (!copy.deserialize(graph.serialize(), NodeRegistry::create)) return 1;
        if (copy.nodes().size() != 2 || copy.links().size() != 1) return 2;
        auto* restored = dynamic_cast<NumberNode*>(copy.nodes().front().get());
        if (!restored || restored->value() != value) return 3;
        copy.execute();
        if (std::any_cast<double>(restored->getOutputData(0)) != value) return 4;
        if (std::any_cast<double>(copy.nodes().back()->getInputData(0)) != value) return 5;
    }

    NodeGraph custom;
    auto* text = custom.createNode<TextNode>();
    text->text = "a\n\"\\\b\f\x01";
    NodeGraph restored;
    if (!restored.deserialize(custom.serialize(), [](const auto&) {
            return std::make_unique<TextNode>();
        })) return 8;
    if (static_cast<TextNode*>(restored.nodes().at(0).get())->text != text->text) return 9;

    NodeGraph legacy;
    if (!legacy.deserialize(R"({"nodes":[{"id":1,"type":"basic/number"}],"links":[]})",
                            NodeRegistry::create)) return 6;
    auto* original = dynamic_cast<NumberNode*>(legacy.nodes().at(0).get());
    return original && original->value() == 0 ? 0 : 7;
}
