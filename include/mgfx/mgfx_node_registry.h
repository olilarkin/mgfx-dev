#pragma once

/**
 * @ingroup NodeEditor
 * @file mgfx_node_registry.h
 * @brief Node type registration system
 *
 * Allows registering custom node types that can be created by name.
 *
 * @code
 * // Register a custom node type
 * mgfx::nodes::NodeRegistry::registerType("math/add", []() {
 *     auto node = std::make_unique<mgfx::nodes::Node>();
 *     node->setType("math/add");
 *     node->setTitle("Add");
 *     node->addInput("A", "number");
 *     node->addInput("B", "number");
 *     node->addOutput("Result", "number");
 *     return node;
 * });
 *
 * // Create a node by type name
 * auto node = mgfx::nodes::NodeRegistry::create("math/add");
 * @endcode
 */

#include "mgfx_node_graph.h"
#include "mgfx_types.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mgfx::nodes {

// ─────────────────────────────────────────────────────────────────────────────
// NodeTypeInfo - Metadata about a registered node type
// ─────────────────────────────────────────────────────────────────────────────

struct MGFX_API NodeTypeInfo {
    std::string type;        // e.g., "math/add"
    std::string category;    // e.g., "math" (derived from type)
    std::string title;       // Display name, e.g., "Add"
    std::string description; // Optional description
};

// ─────────────────────────────────────────────────────────────────────────────
// NodeRegistry - Registry for node type factories
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API NodeRegistry {
public:
    using FactoryFunc = std::function<std::unique_ptr<Node>()>;

    /// Register a node type
    /// @param type The type identifier (e.g., "math/add")
    /// @param factory Function that creates a new instance
    /// @param title Optional display title (defaults to last component of type)
    /// @param description Optional description
    static void registerType(const std::string& type,
                             FactoryFunc factory,
                             const std::string& title = "",
                             const std::string& description = "");

    /// Check if a type is registered
    static bool hasType(const std::string& type);

    /// Create a node by type name
    /// @return New node instance, or nullptr if type not registered
    static std::unique_ptr<Node> create(const std::string& type);

    /// Get all registered type names
    static std::vector<std::string> typeNames();

    /// Get info about all registered types
    static std::vector<NodeTypeInfo> typeInfos();

    /// Get types in a specific category
    static std::vector<NodeTypeInfo> typesInCategory(const std::string& category);

    /// Get all category names
    static std::vector<std::string> categories();

    /// Unregister a type
    static void unregister(const std::string& type);

    /// Clear all registered types
    static void clear();

private:
    NodeRegistry() = delete;  // Static-only class
};

// ─────────────────────────────────────────────────────────────────────────────
// Built-in Node Types
// ─────────────────────────────────────────────────────────────────────────────

/// Register the built-in node types (math, basic, etc.)
MGFX_API void registerBuiltinNodes();

// ─────────────────────────────────────────────────────────────────────────────
// NumberNode - Outputs a constant number
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API NumberNode : public Node {
public:
    NumberNode();

    double value() const { return mValue; }
    void setValue(double v);
    std::optional<std::string> saveState() const override;
    bool loadState(const std::string& state) override;

    void onExecute() override;
    void drawContent(Canvas2D& canvas, float x, float y, float w, float h,
                     const NodeEditorStyle& style) override;

private:
    double mValue = 0.0;
};

// ─────────────────────────────────────────────────────────────────────────────
// MathNode - Performs a math operation on two inputs
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API MathNode : public Node {
public:
    enum class Operation {
        Add,
        Subtract,
        Multiply,
        Divide,
        Power,
        Modulo,
        Min,
        Max
    };

    explicit MathNode(Operation op = Operation::Add);

    Operation operation() const { return mOperation; }
    void setOperation(Operation op);

    void onExecute() override;

private:
    Operation mOperation = Operation::Add;
};

// ─────────────────────────────────────────────────────────────────────────────
// WatchNode - Displays its input value
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API WatchNode : public Node {
public:
    WatchNode();

    void onExecute() override;
    void drawContent(Canvas2D& canvas, float x, float y, float w, float h,
                     const NodeEditorStyle& style) override;

private:
    std::string mDisplayText = "---";
};

// ─────────────────────────────────────────────────────────────────────────────
// TimeNode - Outputs the current time
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API TimeNode : public Node {
public:
    TimeNode();

    void onExecute() override;
};

} // namespace mgfx::nodes
