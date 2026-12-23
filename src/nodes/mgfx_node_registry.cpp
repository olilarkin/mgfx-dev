#include "mgfx_node_registry.h"
#include "mgfx_canvas.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <limits>
#include <locale>
#include <map>
#include <sstream>
#include <set>

namespace mgfx::nodes {

// ─────────────────────────────────────────────────────────────────────────────
// Registry Implementation
// ─────────────────────────────────────────────────────────────────────────────

namespace {

struct RegistryEntry {
    NodeRegistry::FactoryFunc factory;
    NodeTypeInfo info;
};

std::map<std::string, RegistryEntry>& getRegistry() {
    static std::map<std::string, RegistryEntry> registry;
    return registry;
}

std::string extractCategory(const std::string& type) {
    size_t pos = type.rfind('/');
    if (pos != std::string::npos) {
        return type.substr(0, pos);
    }
    return "";
}

std::string extractTitle(const std::string& type) {
    size_t pos = type.rfind('/');
    if (pos != std::string::npos) {
        return type.substr(pos + 1);
    }
    return type;
}

} // anonymous namespace

void NodeRegistry::registerType(const std::string& type,
                                FactoryFunc factory,
                                const std::string& title,
                                const std::string& description) {
    RegistryEntry entry;
    entry.factory = std::move(factory);
    entry.info.type = type;
    entry.info.category = extractCategory(type);
    entry.info.title = title.empty() ? extractTitle(type) : title;
    entry.info.description = description;

    getRegistry()[type] = std::move(entry);
}

bool NodeRegistry::hasType(const std::string& type) {
    return getRegistry().count(type) > 0;
}

std::unique_ptr<Node> NodeRegistry::create(const std::string& type) {
    auto& registry = getRegistry();
    auto it = registry.find(type);
    if (it != registry.end()) {
        return it->second.factory();
    }
    return nullptr;
}

std::vector<std::string> NodeRegistry::typeNames() {
    std::vector<std::string> names;
    for (const auto& [type, entry] : getRegistry()) {
        names.push_back(type);
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<NodeTypeInfo> NodeRegistry::typeInfos() {
    std::vector<NodeTypeInfo> infos;
    for (const auto& [type, entry] : getRegistry()) {
        infos.push_back(entry.info);
    }
    std::sort(infos.begin(), infos.end(),
              [](const NodeTypeInfo& a, const NodeTypeInfo& b) { return a.type < b.type; });
    return infos;
}

std::vector<NodeTypeInfo> NodeRegistry::typesInCategory(const std::string& category) {
    std::vector<NodeTypeInfo> infos;
    for (const auto& [type, entry] : getRegistry()) {
        if (entry.info.category == category) {
            infos.push_back(entry.info);
        }
    }
    std::sort(infos.begin(), infos.end(),
              [](const NodeTypeInfo& a, const NodeTypeInfo& b) { return a.type < b.type; });
    return infos;
}

std::vector<std::string> NodeRegistry::categories() {
    std::set<std::string> cats;
    for (const auto& [type, entry] : getRegistry()) {
        if (!entry.info.category.empty()) {
            cats.insert(entry.info.category);
        }
    }
    return std::vector<std::string>(cats.begin(), cats.end());
}

void NodeRegistry::unregister(const std::string& type) {
    getRegistry().erase(type);
}

void NodeRegistry::clear() {
    getRegistry().clear();
}

// ─────────────────────────────────────────────────────────────────────────────
// Built-in Node Registration
// ─────────────────────────────────────────────────────────────────────────────

void registerBuiltinNodes() {
    // Basic nodes
    NodeRegistry::registerType("basic/number", []() {
        return std::make_unique<NumberNode>();
    }, "Number", "Outputs a constant number");

    NodeRegistry::registerType("basic/watch", []() {
        return std::make_unique<WatchNode>();
    }, "Watch", "Displays input value");

    NodeRegistry::registerType("basic/time", []() {
        return std::make_unique<TimeNode>();
    }, "Time", "Outputs current time in seconds");

    // Math nodes
    NodeRegistry::registerType("math/add", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Add);
    }, "Add", "Adds two numbers");

    NodeRegistry::registerType("math/subtract", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Subtract);
    }, "Subtract", "Subtracts B from A");

    NodeRegistry::registerType("math/multiply", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Multiply);
    }, "Multiply", "Multiplies two numbers");

    NodeRegistry::registerType("math/divide", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Divide);
    }, "Divide", "Divides A by B");

    NodeRegistry::registerType("math/power", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Power);
    }, "Power", "Raises A to the power of B");

    NodeRegistry::registerType("math/modulo", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Modulo);
    }, "Modulo", "Remainder of A divided by B");

    NodeRegistry::registerType("math/min", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Min);
    }, "Min", "Returns smaller of A and B");

    NodeRegistry::registerType("math/max", []() {
        return std::make_unique<MathNode>(MathNode::Operation::Max);
    }, "Max", "Returns larger of A and B");
}

// ─────────────────────────────────────────────────────────────────────────────
// NumberNode
// ─────────────────────────────────────────────────────────────────────────────

NumberNode::NumberNode() {
    setType("basic/number");
    setTitle("Number");
    setBgColor(0xFF355535);  // Greenish tint
    addOutput("Value", "number", 0xFF88FF88);
    setSize(140, 70);
}

void NumberNode::setValue(double v) {
    mValue = v;
}

std::optional<std::string> NumberNode::saveState() const {
    return std::format("{}", mValue);
}

bool NumberNode::loadState(const std::string& state) {
    if (state == "inf" || state == "-inf") {
        setValue(std::copysign(std::numeric_limits<double>::infinity(), state[0] == '-' ? -1 : 1));
        return true;
    }
    if (state == "nan" || state == "-nan") {
        setValue(std::numeric_limits<double>::quiet_NaN());
        return true;
    }
    std::istringstream input(state);
    input.imbue(std::locale::classic());
    double value;
    if (!(input >> value) || !input.eof()) return false;
    setValue(value);
    return true;
}

void NumberNode::onExecute() {
    setOutputData(0, mValue);
}

void NumberNode::drawContent(Canvas2D& canvas, float x, float y, float w, float h,
                             const NodeEditorStyle& style) {
    (void)h;
    (void)style;

    // Draw value
    char buf[32];
    snprintf(buf, sizeof(buf), "%.3f", mValue);

    canvas.setFillStyle(0xFFFFFFFF);
    canvas.setFont("14px monospace");
    canvas.setTextAlign(TextAlign::Center);
    canvas.setTextBaseline(TextBaseline::Middle);
    canvas.fillText(buf, x + w * 0.5f, y + h * 0.5f);
}

// ─────────────────────────────────────────────────────────────────────────────
// MathNode
// ─────────────────────────────────────────────────────────────────────────────

MathNode::MathNode(Operation op) : mOperation(op) {
    setType("math/operation");
    setBgColor(0xFF553555);  // Purple tint

    addInput("A", "number", 0xFFFF8888);
    addInput("B", "number", 0xFFFF8888);
    addOutput("Result", "number", 0xFF88FF88);

    setOperation(op);
    setSize(140, 80);
}

void MathNode::setOperation(Operation op) {
    mOperation = op;

    switch (op) {
        case Operation::Add:      setTitle("Add"); setType("math/add"); break;
        case Operation::Subtract: setTitle("Subtract"); setType("math/subtract"); break;
        case Operation::Multiply: setTitle("Multiply"); setType("math/multiply"); break;
        case Operation::Divide:   setTitle("Divide"); setType("math/divide"); break;
        case Operation::Power:    setTitle("Power"); setType("math/power"); break;
        case Operation::Modulo:   setTitle("Modulo"); setType("math/modulo"); break;
        case Operation::Min:      setTitle("Min"); setType("math/min"); break;
        case Operation::Max:      setTitle("Max"); setType("math/max"); break;
    }
}

void MathNode::onExecute() {
    double a = 0.0, b = 0.0;

    auto aVal = getInputData(0);
    auto bVal = getInputData(1);

    if (aVal.has_value()) {
        try { a = std::any_cast<double>(aVal); } catch (...) {}
    }
    if (bVal.has_value()) {
        try { b = std::any_cast<double>(bVal); } catch (...) {}
    }

    double result = 0.0;
    switch (mOperation) {
        case Operation::Add:      result = a + b; break;
        case Operation::Subtract: result = a - b; break;
        case Operation::Multiply: result = a * b; break;
        case Operation::Divide:   result = (b != 0) ? a / b : 0; break;
        case Operation::Power:    result = std::pow(a, b); break;
        case Operation::Modulo:   result = (b != 0) ? std::fmod(a, b) : 0; break;
        case Operation::Min:      result = std::min(a, b); break;
        case Operation::Max:      result = std::max(a, b); break;
    }

    setOutputData(0, result);
}

// ─────────────────────────────────────────────────────────────────────────────
// WatchNode
// ─────────────────────────────────────────────────────────────────────────────

WatchNode::WatchNode() {
    setType("basic/watch");
    setTitle("Watch");
    setBgColor(0xFF353555);  // Blue tint
    addInput("Value", "*", 0xFFAAAAFF);
    setSize(140, 70);
}

void WatchNode::onExecute() {
    auto val = getInputData(0);

    if (!val.has_value()) {
        mDisplayText = "---";
        return;
    }

    // Try to convert to string
    try {
        double d = std::any_cast<double>(val);
        char buf[32];
        snprintf(buf, sizeof(buf), "%.4f", d);
        mDisplayText = buf;
    } catch (...) {
        try {
            mDisplayText = std::any_cast<std::string>(val);
        } catch (...) {
            mDisplayText = "[?]";
        }
    }
}

void WatchNode::drawContent(Canvas2D& canvas, float x, float y, float w, float h,
                            const NodeEditorStyle& style) {
    (void)style;
    canvas.setFillStyle(0xFFFFFFFF);
    canvas.setFont("14px monospace");
    canvas.setTextAlign(TextAlign::Center);
    canvas.setTextBaseline(TextBaseline::Middle);
    canvas.fillText(mDisplayText.c_str(), x + w * 0.5f, y + h * 0.5f);
}

// ─────────────────────────────────────────────────────────────────────────────
// TimeNode
// ─────────────────────────────────────────────────────────────────────────────

namespace {
auto startTime = std::chrono::steady_clock::now();
}

TimeNode::TimeNode() {
    setType("basic/time");
    setTitle("Time");
    setBgColor(0xFF555535);  // Yellow tint
    addOutput("Seconds", "number", 0xFFFFFF88);
    setSize(100, 60);
}

void TimeNode::onExecute() {
    auto now = std::chrono::steady_clock::now();
    double seconds = std::chrono::duration<double>(now - startTime).count();
    setOutputData(0, seconds);
}

} // namespace mgfx::nodes
