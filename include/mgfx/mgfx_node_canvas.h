#pragma once

/**
 * @ingroup NodeEditor
 * @file mgfx_node_canvas.h
 * @brief NodeCanvas widget for rendering and interacting with node graphs
 */

#include "mgfx_node_graph.h"
#include "mgfx_widget.h"

#include <set>
#include <string>

namespace mgfx::nodes {

// ─────────────────────────────────────────────────────────────────────────────
// NodeEditorStyle - Visual customization
// ─────────────────────────────────────────────────────────────────────────────

struct MGFX_API NodeEditorStyle {
    // Background
    uint32_t bgColor = 0xFF202020;
    uint32_t gridColor = 0xFF303030;
    uint32_t gridColorBold = 0xFF404040;
    float gridSize = 20.0f;
    float gridBoldEvery = 5.0f;  // Bold line every N grid lines
    bool drawGrid = true;

    // Nodes
    float nodeTitleHeight = 24.0f;
    float nodeRounding = 6.0f;
    float nodeBorderWidth = 1.0f;
    uint32_t nodeSelectedBorderColor = 0xFFFFAA00;
    uint32_t nodeHoverBorderColor = 0xFF888888;
    float nodeShadowSize = 8.0f;
    uint32_t nodeShadowColor = 0x40000000;
    bool drawNodeShadow = true;
    uint32_t nodeBorderColor = 0x00000000;  // always-on border (0 alpha = none)

    // Slots
    float slotRadius = 5.0f;
    float slotSpacing = 20.0f;
    float slotTextOffset = 12.0f;
    bool drawSlotLabels = true;

    // Links
    float linkWidth = 2.0f;
    float linkSelectedWidth = 3.0f;
    float linkHitDistance = 8.0f;  // Distance threshold for clicking links
    uint32_t linkHoverColor = 0xFFCCCCCC;
    uint32_t linkSelectedColor = 0xFFFFAA00;
    enum class LinkStyle { Spline, Linear } linkStyle = LinkStyle::Spline;
    float linkCurvature = 0.5f;  // 0 = straight, 1 = very curved

    // Selection
    uint32_t selectionBoxFill = 0x20FFFFFF;
    uint32_t selectionBoxStroke = 0xFFFFFFFF;

    // Connection preview
    uint32_t connectionPreviewColor = 0xAAFFFFFF;
    uint32_t connectionPreviewInvalidColor = 0xAAFF4444;

    // Text (title + slot labels + per-node content)
    uint32_t titleTextColor = 0xFFFFFFFF;
    std::string titleFontFamily = "sans-serif";
    float titleFontPx = 13.0f;
    uint32_t slotLabelColor = 0xFFCCCCCC;
    std::string slotLabelFontFamily = "sans-serif";
    float slotLabelFontPx = 11.0f;
    uint32_t connectedSlotStroke = 0xFFFFFFFF;
    uint32_t contentTextColor = 0xFFCCCCCC;
    std::string contentFontFamily = "sans-serif";
    float contentFontPx = 11.0f;

    // Content state palette (for custom drawContent use)
    uint32_t contentErrorColor = 0xFFFF4444;
    uint32_t contentLoadingColor = 0xFFFFBB55;
};

// ─────────────────────────────────────────────────────────────────────────────
// NodeCanvas - Widget for node graph editing
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API NodeCanvas : public Container {
public:
    explicit NodeCanvas(const Rect& bounds);
    ~NodeCanvas() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Graph Access
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the node graph
    NodeGraph& graph() { return mGraph; }
    const NodeGraph& graph() const { return mGraph; }

    // ─────────────────────────────────────────────────────────────────────────
    // Style
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the editor style
    NodeEditorStyle& style() { return mStyle; }
    const NodeEditorStyle& style() const { return mStyle; }

    // ─────────────────────────────────────────────────────────────────────────
    // View Transform
    // ─────────────────────────────────────────────────────────────────────────

    /// Get pan offset in graph space
    float panX() const { return mPanX; }
    float panY() const { return mPanY; }

    /// Set pan offset
    void setPan(float x, float y) { mPanX = x; mPanY = y; setDirty(); }

    /// Get zoom level (1.0 = 100%)
    float zoom() const { return mZoom; }

    /// Set zoom level
    void setZoom(float zoom);

    /// Set zoom limits
    void setZoomLimits(float minZoom, float maxZoom) {
        mMinZoom = minZoom;
        mMaxZoom = maxZoom;
    }

    /// Reset view to default
    void resetView();

    /// Fit view to show all nodes
    void fitToContent();

    /// Center view on a specific node
    void centerOnNode(NodeId id);

    // ─────────────────────────────────────────────────────────────────────────
    // Coordinate Conversion
    // ─────────────────────────────────────────────────────────────────────────

    /// Convert canvas (widget) coordinates to graph coordinates
    void canvasToGraph(float canvasX, float canvasY, float& graphX, float& graphY) const;

    /// Convert graph coordinates to canvas (widget) coordinates
    void graphToCanvas(float graphX, float graphY, float& canvasX, float& canvasY) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Selection
    // ─────────────────────────────────────────────────────────────────────────

    /// Get selected node IDs
    const std::set<NodeId>& selectedNodes() const { return mSelectedNodes; }

    /// Check if a node is selected
    bool isNodeSelected(NodeId id) const { return mSelectedNodes.count(id) > 0; }

    /// Select a node
    void selectNode(NodeId id, bool addToSelection = false);

    /// Deselect a node
    void deselectNode(NodeId id);

    /// Get selected link IDs
    const std::set<LinkId>& selectedLinks() const { return mSelectedLinks; }

    /// Check if a link is selected
    bool isLinkSelected(LinkId id) const { return mSelectedLinks.count(id) > 0; }

    /// Select a link
    void selectLink(LinkId id, bool addToSelection = false);

    /// Deselect a link
    void deselectLink(LinkId id);

    /// Clear selection (nodes and links)
    void clearSelection();

    /// Select all nodes
    void selectAll();

    /// Delete selected nodes and links
    void deleteSelected();

    // ─────────────────────────────────────────────────────────────────────────
    // Node Operations
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the node under the cursor (in graph coordinates)
    Node* nodeAtGraphPosition(float x, float y);

    /// Move selected nodes by delta
    void moveSelectedNodes(float dx, float dy);

    /// Bring node to front (render last)
    void bringToFront(NodeId id);

    // ─────────────────────────────────────────────────────────────────────────
    // Context Menu
    // ─────────────────────────────────────────────────────────────────────────

    using ContextMenuCallback = std::function<void(float graphX, float graphY, NodeId nodeUnderCursor, LinkId linkUnderCursor)>;

    /// Set callback for right-click context menu
    void setContextMenuCallback(ContextMenuCallback cb) { mContextMenuCallback = std::move(cb); }

    // ─────────────────────────────────────────────────────────────────────────
    // Selection Change
    // ─────────────────────────────────────────────────────────────────────────

    using SelectionChangedCallback = std::function<void(const std::set<NodeId>&)>;

    /// Set callback for when node selection changes
    void setSelectionChangedCallback(SelectionChangedCallback cb) { mSelectionChangedCallback = std::move(cb); }

    // ─────────────────────────────────────────────────────────────────────────
    // Widget Overrides
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton button, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton button, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    void onMouseMove(float x, float y, Modifiers mods) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onDoubleClick(float x, float y, MouseButton button, Modifiers mods) override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;
    bool onKeyUp(WidgetKey key, Modifiers mods) override;
    void onFocusGained() override;
    void onFocusLost() override;
    bool isFocusable() const override { return true; }

private:
    void updateHoverCursor();

    // ─────────────────────────────────────────────────────────────────────────
    // Rendering
    // ─────────────────────────────────────────────────────────────────────────

    void drawBackground(Canvas2D& canvas) override;
    void drawGrid(Canvas2D& canvas);
    void drawLinks(Canvas2D& canvas);
    void drawNodes(Canvas2D& canvas);
    void drawNode(Canvas2D& canvas, Node& node, bool selected, bool hovered);
    void drawConnectionPreview(Canvas2D& canvas);
    void drawSelectionBox(Canvas2D& canvas);

    // Draw a bezier link between two points
    void drawLink(Canvas2D& canvas, float x1, float y1, float x2, float y2,
                  uint32_t color, float width, bool selected = false);

    // ─────────────────────────────────────────────────────────────────────────
    // Hit Testing
    // ─────────────────────────────────────────────────────────────────────────

    struct SlotHit {
        NodeId nodeId = kInvalidNodeId;
        SlotType slotType = SlotType::Input;
        SlotIndex slotIndex = -1;
        float x = 0, y = 0;  // Slot position in graph coords
    };

    SlotHit hitTestSlot(float graphX, float graphY) const;
    bool hitTestNodeTitle(const Node& node, float graphX, float graphY) const;
    LinkId hitTestLink(float graphX, float graphY) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Keyboard Navigation
    // ─────────────────────────────────────────────────────────────────────────

    void navigateToAdjacentNode(int dx, int dy);
    Node* findNearestNode(float x, float y, int dx, int dy);

    // ─────────────────────────────────────────────────────────────────────────
    // State
    // ─────────────────────────────────────────────────────────────────────────

    NodeGraph mGraph;
    NodeEditorStyle mStyle;

    // View transform
    float mPanX = 0;
    float mPanY = 0;
    float mZoom = 1.0f;
    float mMinZoom = 0.1f;
    float mMaxZoom = 5.0f;

    // Selection
    std::set<NodeId> mSelectedNodes;
    std::set<LinkId> mSelectedLinks;

    // Interaction state
    enum class State {
        None,
        Panning,
        DraggingNode,
        ConnectingLink,
        BoxSelecting
    };
    State mState = State::None;

    // Drag state
    float mDragStartX = 0;
    float mDragStartY = 0;
    float mDragLastX = 0;
    float mDragLastY = 0;

    // Connection state
    SlotHit mConnectionStart;
    float mConnectionEndX = 0;
    float mConnectionEndY = 0;
    bool mConnectionValid = false;

    // Selection box
    float mSelectionBoxStartX = 0;
    float mSelectionBoxStartY = 0;
    float mSelectionBoxEndX = 0;
    float mSelectionBoxEndY = 0;

    // Hover state
    NodeId mHoveredNode = kInvalidNodeId;
    SlotHit mHoveredSlot;
    LinkId mHoveredLink = kInvalidLinkId;

    // Space key for panning
    bool mSpaceHeld = false;

    // Callbacks
    ContextMenuCallback mContextMenuCallback;
    SelectionChangedCallback mSelectionChangedCallback;

    void notifySelectionChanged();
};

} // namespace mgfx::nodes
