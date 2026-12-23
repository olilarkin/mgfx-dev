#pragma once

/**
 * @defgroup NodeEditor Node Editor
 * @brief Native node graph editor with litegraph.js-like functionality
 *
 * A native C++ node editor built on the MGFX widget system with full keyboard
 * control, mouse zoom/pan, and customization.
 *
 * @see mgfx::nodes::NodeGraph
 * @see mgfx::nodes::Node
 * @see mgfx::nodes::NodeCanvas
 */

#include "mgfx_types.h"

#include <any>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Forward declarations for JSON serialization
namespace nlohmann {
template<typename T, typename SFINAE>
struct adl_serializer;
class json;
}

namespace mgfx {
class Canvas2D;
}

namespace mgfx::nodes {

// Forward declaration — defined in mgfx_node_canvas.h
struct NodeEditorStyle;

// ─────────────────────────────────────────────────────────────────────────────
// Type Aliases
// ─────────────────────────────────────────────────────────────────────────────

using NodeId = int;
using LinkId = int;
using SlotIndex = int;

constexpr NodeId kInvalidNodeId = -1;
constexpr LinkId kInvalidLinkId = -1;

// ─────────────────────────────────────────────────────────────────────────────
// SlotType - Input or Output
// ─────────────────────────────────────────────────────────────────────────────

enum class SlotType {
    Input,
    Output
};

// ─────────────────────────────────────────────────────────────────────────────
// Slot - A connection point on a node
// ─────────────────────────────────────────────────────────────────────────────

struct MGFX_API Slot {
    std::string name;
    std::string dataType;    // "number", "string", "vec2", "color", "*" for any
    uint32_t color = 0xFFAAAAAA;  // ARGB color for slot circle

    // Connection state
    LinkId link = kInvalidLinkId;         // For inputs: single link
    std::vector<LinkId> links;             // For outputs: multiple links

    Slot() = default;
    Slot(std::string name_, std::string dataType_, uint32_t color_ = 0xFFAAAAAA)
        : name(std::move(name_)), dataType(std::move(dataType_)), color(color_) {}

    bool isConnected() const { return link != kInvalidLinkId || !links.empty(); }
};

// ─────────────────────────────────────────────────────────────────────────────
// Link - A connection between two slots
// ─────────────────────────────────────────────────────────────────────────────

struct MGFX_API Link {
    LinkId id = kInvalidLinkId;
    NodeId srcNode = kInvalidNodeId;
    SlotIndex srcSlot = -1;
    NodeId dstNode = kInvalidNodeId;
    SlotIndex dstSlot = -1;
    uint32_t color = 0xFFAAAAAA;  // ARGB color for link line

    Link() = default;
    Link(LinkId id_, NodeId src, SlotIndex srcSlot_, NodeId dst, SlotIndex dstSlot_)
        : id(id_), srcNode(src), srcSlot(srcSlot_), dstNode(dst), dstSlot(dstSlot_) {}
};

// ─────────────────────────────────────────────────────────────────────────────
// Node - A node in the graph
// ─────────────────────────────────────────────────────────────────────────────

class NodeGraph;

class MGFX_API Node {
public:
    Node();
    virtual ~Node();

    // Non-copyable, movable
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;
    Node(Node&&) noexcept;
    Node& operator=(Node&&) noexcept;

    // ─────────────────────────────────────────────────────────────────────────
    // Identity
    // ─────────────────────────────────────────────────────────────────────────

    NodeId id() const { return mId; }
    const std::string& type() const { return mType; }
    const std::string& title() const { return mTitle; }

    void setType(const std::string& type) { mType = type; }
    void setTitle(const std::string& title) { mTitle = title; }

    // ─────────────────────────────────────────────────────────────────────────
    // Geometry
    // ─────────────────────────────────────────────────────────────────────────

    float x() const { return mPosX; }
    float y() const { return mPosY; }
    float width() const { return mWidth; }
    float height() const { return mHeight; }

    void setPosition(float x, float y) { mPosX = x; mPosY = y; }
    void setSize(float w, float h) { mWidth = w; mHeight = h; }
    void move(float dx, float dy) { mPosX += dx; mPosY += dy; }

    // ─────────────────────────────────────────────────────────────────────────
    // Slots
    // ─────────────────────────────────────────────────────────────────────────

    size_t inputCount() const { return mInputs.size(); }
    size_t outputCount() const { return mOutputs.size(); }

    const Slot& input(SlotIndex idx) const { return mInputs[idx]; }
    const Slot& output(SlotIndex idx) const { return mOutputs[idx]; }
    Slot& input(SlotIndex idx) { return mInputs[idx]; }
    Slot& output(SlotIndex idx) { return mOutputs[idx]; }

    const std::vector<Slot>& inputs() const { return mInputs; }
    const std::vector<Slot>& outputs() const { return mOutputs; }

    SlotIndex addInput(const std::string& name, const std::string& dataType,
                       uint32_t color = 0xFFAAAAAA);
    SlotIndex addOutput(const std::string& name, const std::string& dataType,
                        uint32_t color = 0xFFAAAAAA);

    void removeInput(SlotIndex idx);
    void removeOutput(SlotIndex idx);

    // Get slot position in node-local coordinates
    void getInputSlotPosition(SlotIndex idx, float& x, float& y) const;
    void getOutputSlotPosition(SlotIndex idx, float& x, float& y) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Properties
    // ─────────────────────────────────────────────────────────────────────────

    template<typename T>
    void setProperty(const std::string& key, T value) {
        mProperties[key] = std::any(std::move(value));
    }

    template<typename T>
    std::optional<T> getProperty(const std::string& key) const {
        auto it = mProperties.find(key);
        if (it != mProperties.end()) {
            try {
                return std::any_cast<T>(it->second);
            } catch (const std::bad_any_cast&) {
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    bool hasProperty(const std::string& key) const {
        return mProperties.find(key) != mProperties.end();
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Data Flow
    // ─────────────────────────────────────────────────────────────────────────

    // Get data from an input slot (follows link to source output)
    std::any getInputData(SlotIndex slot) const;

    // Set data on an output slot
    void setOutputData(SlotIndex slot, std::any data);

    // Get output data directly
    std::any getOutputData(SlotIndex slot) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Execution (override in custom nodes)
    // ─────────────────────────────────────────────────────────────────────────

    /// Optional node-specific text stored as a JSON string. Omit transient execution data.
    virtual std::optional<std::string> saveState() const { return std::nullopt; }

    /// Called only for saved state, after factory construction. Return false for invalid state.
    virtual bool loadState(const std::string&) { return true; }

    /// Called when the graph executes. Override to implement node logic.
    virtual void onExecute() {}

    /// Called to draw custom content inside the node body.
    /// The canvas is already translated to node position. The editor style
    /// is passed so subclasses can read theme colors/fonts.
    virtual void drawContent(Canvas2D& /*canvas*/, float /*contentX*/, float /*contentY*/,
                             float /*contentWidth*/, float /*contentHeight*/,
                             const NodeEditorStyle& /*style*/) {}

    // ─────────────────────────────────────────────────────────────────────────
    // Appearance
    // ─────────────────────────────────────────────────────────────────────────

    uint32_t bgColor() const { return mBgColor; }
    uint32_t titleBgColor() const { return mTitleBgColor; }
    void setBgColor(uint32_t color) { mBgColor = color; }
    void setTitleBgColor(uint32_t color) { mTitleBgColor = color; }

    bool isCollapsed() const { return mCollapsed; }
    void setCollapsed(bool collapsed) { mCollapsed = collapsed; }

protected:
    friend class NodeGraph;

    void setId(NodeId id) { mId = id; }
    void setGraph(NodeGraph* graph) { mGraph = graph; }

    // Node data
    NodeId mId = kInvalidNodeId;
    std::string mType;
    std::string mTitle;

    // Geometry
    float mPosX = 0;
    float mPosY = 0;
    float mWidth = 140;
    float mHeight = 80;

    // Slots
    std::vector<Slot> mInputs;
    std::vector<Slot> mOutputs;
    std::vector<std::any> mOutputData;  // Data for each output slot

    // Properties
    std::map<std::string, std::any> mProperties;

    // Appearance
    uint32_t mBgColor = 0xFF353535;
    uint32_t mTitleBgColor = 0xFF454545;
    bool mCollapsed = false;

    // Parent graph
    NodeGraph* mGraph = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
// NodeGraph - Container for nodes and links
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API NodeGraph {
public:
    NodeGraph();
    ~NodeGraph();

    // Non-copyable, movable
    NodeGraph(const NodeGraph&) = delete;
    NodeGraph& operator=(const NodeGraph&) = delete;
    NodeGraph(NodeGraph&&) noexcept;
    NodeGraph& operator=(NodeGraph&&) noexcept;

    // ─────────────────────────────────────────────────────────────────────────
    // Node Management
    // ─────────────────────────────────────────────────────────────────────────

    /// Add a node to the graph. Takes ownership.
    /// @return The node ID
    NodeId addNode(std::unique_ptr<Node> node);

    /// Create and add a node of a specific type
    template<typename T, typename... Args>
    T* createNode(Args&&... args) {
        auto node = std::make_unique<T>(std::forward<Args>(args)...);
        auto* ptr = node.get();
        addNode(std::move(node));
        return ptr;
    }

    /// Remove a node by ID (also removes connected links)
    void removeNode(NodeId id);

    /// Get a node by ID (nullptr if not found)
    Node* getNode(NodeId id);
    const Node* getNode(NodeId id) const;

    /// Get all nodes
    const std::vector<std::unique_ptr<Node>>& nodes() const { return mNodes; }

    /// Find node at position
    Node* nodeAtPosition(float x, float y);

    // ─────────────────────────────────────────────────────────────────────────
    // Link Management
    // ─────────────────────────────────────────────────────────────────────────

    /// Connect two nodes
    /// @return Link ID, or kInvalidLinkId if connection failed
    LinkId connect(NodeId srcNode, SlotIndex srcSlot,
                   NodeId dstNode, SlotIndex dstSlot);

    /// Disconnect a link by ID
    void disconnect(LinkId id);

    /// Disconnect all links from a slot
    void disconnectSlot(NodeId nodeId, SlotType slotType, SlotIndex slotIdx);

    /// Get a link by ID
    Link* getLink(LinkId id);
    const Link* getLink(LinkId id) const;

    /// Get all links
    std::vector<Link>& links() { return mLinks; }
    const std::vector<Link>& links() const { return mLinks; }

    /// Check if two slots can be connected (type compatibility)
    bool canConnect(NodeId srcNode, SlotIndex srcSlot,
                    NodeId dstNode, SlotIndex dstSlot) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Graph Operations
    // ─────────────────────────────────────────────────────────────────────────

    /// Execute all nodes in topological order
    void execute();

    /// Clear all nodes and links
    void clear();

    // ─────────────────────────────────────────────────────────────────────────
    // Serialization
    // ─────────────────────────────────────────────────────────────────────────

    /// Serialize graph to JSON string
    std::string serialize() const;

    /// Deserialize graph from JSON string
    /// @param json The JSON string
    /// @param nodeFactory Function to create nodes by type name
    /// @return true if successful
    bool deserialize(const std::string& json,
                     std::function<std::unique_ptr<Node>(const std::string& type)> nodeFactory);

    // ─────────────────────────────────────────────────────────────────────────
    // Change Notification
    // ─────────────────────────────────────────────────────────────────────────

    using ChangeCallback = std::function<void()>;
    void setChangeCallback(ChangeCallback cb) { mChangeCallback = std::move(cb); }

private:
    void notifyChange() { if (mChangeCallback) mChangeCallback(); }

    std::vector<std::unique_ptr<Node>> mNodes;
    std::vector<Link> mLinks;
    NodeId mNextNodeId = 0;
    LinkId mNextLinkId = 0;
    ChangeCallback mChangeCallback;
};

} // namespace mgfx::nodes
