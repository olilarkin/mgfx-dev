#include "mgfx_node_canvas.h"
#include "mgfx_canvas.h"
#include "mgfx_fonts.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace mgfx::nodes {

// ─────────────────────────────────────────────────────────────────────────────
// Constants
// ─────────────────────────────────────────────────────────────────────────────

namespace {
constexpr float kZoomSpeed = 0.1f;
constexpr float kPanSpeed = 20.0f;
constexpr float kFastPanSpeed = 60.0f;
}

// ─────────────────────────────────────────────────────────────────────────────
// Construction
// ─────────────────────────────────────────────────────────────────────────────

NodeCanvas::NodeCanvas(const Rect& bounds)
    : Container(bounds)
{
    // Set up graph change callback to redraw
    mGraph.setChangeCallback([this]() {
        setDirty();
    });
}

NodeCanvas::~NodeCanvas() = default;

// ─────────────────────────────────────────────────────────────────────────────
// View Transform
// ─────────────────────────────────────────────────────────────────────────────

void NodeCanvas::setZoom(float zoom) {
    mZoom = std::clamp(zoom, mMinZoom, mMaxZoom);
    setDirty();
}

void NodeCanvas::resetView() {
    mPanX = 0;
    mPanY = 0;
    mZoom = 1.0f;
    setDirty();
}

void NodeCanvas::fitToContent() {
    if (mGraph.nodes().empty()) {
        resetView();
        return;
    }

    // Find bounding box of all nodes
    float minX = std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float maxY = std::numeric_limits<float>::lowest();

    for (const auto& node : mGraph.nodes()) {
        minX = std::min(minX, node->x());
        minY = std::min(minY, node->y());
        maxX = std::max(maxX, node->x() + node->width());
        maxY = std::max(maxY, node->y() + node->height());
    }

    // Add padding
    float padding = 50.0f;
    minX -= padding;
    minY -= padding;
    maxX += padding;
    maxY += padding;

    // Calculate zoom to fit
    float contentWidth = maxX - minX;
    float contentHeight = maxY - minY;
    float scaleX = bounds().width() / contentWidth;
    float scaleY = bounds().height() / contentHeight;
    mZoom = std::clamp(std::min(scaleX, scaleY), mMinZoom, mMaxZoom);

    // Center the content
    float centerX = (minX + maxX) * 0.5f;
    float centerY = (minY + maxY) * 0.5f;
    mPanX = bounds().width() * 0.5f / mZoom - centerX;
    mPanY = bounds().height() * 0.5f / mZoom - centerY;

    setDirty();
}

void NodeCanvas::centerOnNode(NodeId id) {
    const Node* node = mGraph.getNode(id);
    if (!node) return;

    float centerX = node->x() + node->width() * 0.5f;
    float centerY = node->y() + node->height() * 0.5f;

    mPanX = bounds().width() * 0.5f / mZoom - centerX;
    mPanY = bounds().height() * 0.5f / mZoom - centerY;

    setDirty();
}

// ─────────────────────────────────────────────────────────────────────────────
// Coordinate Conversion
// ─────────────────────────────────────────────────────────────────────────────

void NodeCanvas::canvasToGraph(float canvasX, float canvasY, float& graphX, float& graphY) const {
    // Canvas coords are relative to widget bounds
    // Graph = (Canvas / zoom) - pan
    graphX = (canvasX - bounds().left) / mZoom - mPanX;
    graphY = (canvasY - bounds().top) / mZoom - mPanY;
}

void NodeCanvas::graphToCanvas(float graphX, float graphY, float& canvasX, float& canvasY) const {
    // Canvas = (Graph + pan) * zoom
    canvasX = (graphX + mPanX) * mZoom + bounds().left;
    canvasY = (graphY + mPanY) * mZoom + bounds().top;
}

// ─────────────────────────────────────────────────────────────────────────────
// Selection
// ─────────────────────────────────────────────────────────────────────────────

void NodeCanvas::notifySelectionChanged() {
    if (mSelectionChangedCallback) {
        mSelectionChangedCallback(mSelectedNodes);
    }
}

void NodeCanvas::selectNode(NodeId id, bool addToSelection) {
    if (!addToSelection) {
        mSelectedNodes.clear();
        mSelectedLinks.clear();
    }
    mSelectedLinks.clear();
    mSelectedNodes.insert(id);
    setDirty();
    notifySelectionChanged();
}

void NodeCanvas::deselectNode(NodeId id) {
    mSelectedNodes.erase(id);
    setDirty();
    notifySelectionChanged();
}

void NodeCanvas::selectLink(LinkId id, bool addToSelection) {
    if (!addToSelection) {
        mSelectedLinks.clear();
        auto prevNodes = mSelectedNodes;
        mSelectedNodes.clear();
        if (!prevNodes.empty()) notifySelectionChanged();
    }
    mSelectedLinks.insert(id);
    setDirty();
}

void NodeCanvas::deselectLink(LinkId id) {
    mSelectedLinks.erase(id);
    setDirty();
}

void NodeCanvas::clearSelection() {
    bool hadNodes = !mSelectedNodes.empty();
    mSelectedNodes.clear();
    mSelectedLinks.clear();
    setDirty();
    if (hadNodes) notifySelectionChanged();
}

void NodeCanvas::selectAll() {
    for (const auto& node : mGraph.nodes()) {
        mSelectedNodes.insert(node->id());
    }
    setDirty();
    notifySelectionChanged();
}

void NodeCanvas::deleteSelected() {
    for (LinkId id : mSelectedLinks) {
        mGraph.disconnect(id);
    }
    mSelectedLinks.clear();
    for (NodeId id : mSelectedNodes) {
        mGraph.removeNode(id);
    }
    mSelectedNodes.clear();
    setDirty();
    notifySelectionChanged();
}

// ─────────────────────────────────────────────────────────────────────────────
// Node Operations
// ─────────────────────────────────────────────────────────────────────────────

Node* NodeCanvas::nodeAtGraphPosition(float x, float y) {
    return mGraph.nodeAtPosition(x, y);
}

void NodeCanvas::moveSelectedNodes(float dx, float dy) {
    for (NodeId id : mSelectedNodes) {
        if (Node* node = mGraph.getNode(id)) {
            node->move(dx, dy);
        }
    }
    setDirty();
}

void NodeCanvas::bringToFront(NodeId id) {
    // Find and move node to end of vector (rendered last = on top)
    auto& nodes = const_cast<std::vector<std::unique_ptr<Node>>&>(mGraph.nodes());
    auto it = std::find_if(nodes.begin(), nodes.end(),
        [id](const auto& node) { return node->id() == id; });

    if (it != nodes.end() && it != nodes.end() - 1) {
        auto node = std::move(*it);
        nodes.erase(it);
        nodes.push_back(std::move(node));
    }
    setDirty();
}

// ─────────────────────────────────────────────────────────────────────────────
// Drawing
// ─────────────────────────────────────────────────────────────────────────────

void NodeCanvas::draw(Canvas2D& canvas) {
    // Save canvas state
    canvas.save();

    // Clip to bounds
    canvas.beginPath();
    canvas.rect(bounds().left, bounds().top, bounds().width(), bounds().height());
    canvas.clip();

    // Draw layers in order
    drawBackground(canvas);
    if (mStyle.drawGrid) {
        drawGrid(canvas);
    }

    // Apply view transform for graph elements
    canvas.translate(bounds().left, bounds().top);
    canvas.scale(mZoom, mZoom);
    canvas.translate(mPanX, mPanY);

    drawLinks(canvas);
    drawNodes(canvas);
    drawConnectionPreview(canvas);

    // Restore transform for selection box (drawn in canvas coords)
    canvas.restore();

    if (mState == State::BoxSelecting) {
        drawSelectionBox(canvas);
    }

    // Note: We don't call Container::draw() here because we've already
    // handled all drawing. Embedded child widgets would need special handling.
}

void NodeCanvas::drawBackground(Canvas2D& canvas) {
    canvas.setFillStyle(mStyle.bgColor);
    canvas.fillRect(bounds().left, bounds().top, bounds().width(), bounds().height());
}

void NodeCanvas::drawGrid(Canvas2D& canvas) {
    // Multi-level adaptive grid: draw multiple grid levels with opacity that
    // fades smoothly based on zoom. As you zoom out, fine grids fade away
    // while coarser levels remain visible, so the grid never just vanishes.
    int boldN = static_cast<int>(mStyle.gridBoldEvery);
    if (boldN < 2) boldN = 5;

    // Build grid levels: base, base*N, base*N*N, ...
    // Each level is N times coarser than the previous
    struct GridLevel {
        float spacing;   // graph-space spacing
        float screenPx;  // pixel spacing at current zoom
        float alpha;     // opacity [0,1]
    };

    constexpr int kMaxLevels = 5;
    constexpr float kMinPx = 6.0f;   // below this, fully transparent
    constexpr float kFullPx = 30.0f;  // above this, fully opaque

    GridLevel levels[kMaxLevels];
    int numLevels = 0;

    float spacing = mStyle.gridSize;
    for (int i = 0; i < kMaxLevels; ++i) {
        float screenPx = spacing * mZoom;
        if (screenPx > 400.0f) break;  // too coarse to be useful

        // Smooth fade: 0 at kMinPx, 1 at kFullPx
        float alpha = std::clamp((screenPx - kMinPx) / (kFullPx - kMinPx), 0.0f, 1.0f);
        if (alpha > 0.0f) {
            levels[numLevels++] = {spacing, screenPx, alpha};
        }
        spacing *= boldN;
    }

    if (numLevels == 0) return;

    // Helper to extract ARGB channels and apply alpha
    auto applyAlpha = [](uint32_t color, float alpha) -> uint32_t {
        uint32_t a = (color >> 24) & 0xFF;
        a = static_cast<uint32_t>(a * alpha);
        return (a << 24) | (color & 0x00FFFFFF);
    };

    canvas.setLineWidth(1.0f);

    // Draw from coarsest to finest so fine lines draw on top
    for (int lvl = numLevels - 1; lvl >= 0; --lvl) {
        float sp = levels[lvl].spacing;
        float screenSp = levels[lvl].screenPx;
        float alpha = levels[lvl].alpha;

        // Use bold color for coarser levels, normal for the finest visible
        uint32_t baseColor = (lvl == 0) ? mStyle.gridColor : mStyle.gridColorBold;
        uint32_t color = applyAlpha(baseColor, alpha);
        canvas.setStrokeStyle(color);

        float offsetX = std::fmod(mPanX * mZoom + bounds().left, screenSp);
        float offsetY = std::fmod(mPanY * mZoom + bounds().top, screenSp);

        // Skip lines that belong to a coarser level (they'll be drawn by that level)
        int coarserN = (lvl < numLevels - 1) ? boldN : 0;
        float startGridX = -mPanX - bounds().left / mZoom;
        float startGridY = -mPanY - bounds().top / mZoom;
        int startLineX = static_cast<int>(std::floor(startGridX / sp));
        int startLineY = static_cast<int>(std::floor(startGridY / sp));

        // Vertical lines
        int lineIdx = 0;
        for (float x = offsetX; x < bounds().width(); x += screenSp) {
            if (coarserN > 0 && (startLineX + lineIdx) % coarserN == 0) {
                lineIdx++;
                continue;
            }
            canvas.beginPath();
            canvas.moveTo(bounds().left + x, bounds().top);
            canvas.lineTo(bounds().left + x, bounds().bottom);
            canvas.stroke();
            lineIdx++;
        }

        // Horizontal lines
        lineIdx = 0;
        for (float y = offsetY; y < bounds().height(); y += screenSp) {
            if (coarserN > 0 && (startLineY + lineIdx) % coarserN == 0) {
                lineIdx++;
                continue;
            }
            canvas.beginPath();
            canvas.moveTo(bounds().left, bounds().top + y);
            canvas.lineTo(bounds().right, bounds().top + y);
            canvas.stroke();
            lineIdx++;
        }
    }
}

void NodeCanvas::drawLinks(Canvas2D& canvas) {
    for (const auto& link : mGraph.links()) {
        const Node* srcNode = mGraph.getNode(link.srcNode);
        const Node* dstNode = mGraph.getNode(link.dstNode);
        if (!srcNode || !dstNode) continue;

        float x1, y1, x2, y2;
        srcNode->getOutputSlotPosition(link.srcSlot, x1, y1);
        x1 += srcNode->x();
        y1 += srcNode->y();

        dstNode->getInputSlotPosition(link.dstSlot, x2, y2);
        x2 += dstNode->x();
        y2 += dstNode->y();

        bool selected = mSelectedLinks.count(link.id) > 0;
        bool hovered = link.id == mHoveredLink;
        uint32_t color = selected ? mStyle.linkSelectedColor : (hovered ? mStyle.linkHoverColor : link.color);
        float width = selected ? mStyle.linkSelectedWidth : (hovered ? mStyle.linkSelectedWidth : mStyle.linkWidth);

        drawLink(canvas, x1, y1, x2, y2, color, width, selected);
    }
}

void NodeCanvas::drawLink(Canvas2D& canvas, float x1, float y1, float x2, float y2,
                          uint32_t color, float width, bool selected) {
    canvas.setStrokeStyle(color);
    canvas.setLineWidth(selected ? mStyle.linkSelectedWidth : width);
    canvas.beginPath();

    if (mStyle.linkStyle == NodeEditorStyle::LinkStyle::Spline) {
        // Cubic bezier curve
        float dx = std::abs(x2 - x1) * mStyle.linkCurvature;
        float cp1x = x1 + dx;
        float cp1y = y1;
        float cp2x = x2 - dx;
        float cp2y = y2;

        canvas.moveTo(x1, y1);
        canvas.bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x2, y2);
    } else {
        canvas.moveTo(x1, y1);
        canvas.lineTo(x2, y2);
    }

    canvas.stroke();
}

void NodeCanvas::drawNodes(Canvas2D& canvas) {
    // Draw non-selected nodes first, then selected (so selected are on top)
    for (const auto& nodePtr : mGraph.nodes()) {
        if (!mSelectedNodes.count(nodePtr->id())) {
            bool hovered = nodePtr->id() == mHoveredNode;
            drawNode(canvas, *nodePtr, false, hovered);
        }
    }
    for (NodeId id : mSelectedNodes) {
        if (Node* node = mGraph.getNode(id)) {
            bool hovered = node->id() == mHoveredNode;
            drawNode(canvas, *node, true, hovered);
        }
    }
}

void NodeCanvas::drawNode(Canvas2D& canvas, Node& node, bool selected, bool hovered) {
    float x = node.x();
    float y = node.y();
    float w = node.width();
    float h = node.height();
    float r = mStyle.nodeRounding;
    float titleH = mStyle.nodeTitleHeight;

    // Shadow
    if (mStyle.drawNodeShadow && mStyle.nodeShadowSize > 0) {
        canvas.setShadowColor(mStyle.nodeShadowColor);
        canvas.setShadowBlur(mStyle.nodeShadowSize);
        canvas.setShadowOffsetX(2);
        canvas.setShadowOffsetY(2);
    }

    // Body background
    canvas.setFillStyle(node.bgColor());
    canvas.beginPath();
    canvas.roundRect(x, y, w, h, r);
    canvas.fill();

    // Clear shadow for rest
    canvas.setShadowBlur(0);

    // Title bar
    canvas.setFillStyle(node.titleBgColor());
    canvas.beginPath();
    canvas.moveTo(x + r, y);
    canvas.lineTo(x + w - r, y);
    canvas.arcTo(x + w, y, x + w, y + r, r);
    canvas.lineTo(x + w, y + titleH);
    canvas.lineTo(x, y + titleH);
    canvas.lineTo(x, y + r);
    canvas.arcTo(x, y, x + r, y, r);
    canvas.closePath();
    canvas.fill();

    // Always-on border (e.g. Pd-style 1px black outline)
    if ((mStyle.nodeBorderColor >> 24) > 0) {
        canvas.setStrokeStyle(mStyle.nodeBorderColor);
        canvas.setLineWidth(mStyle.nodeBorderWidth);
        canvas.beginPath();
        canvas.roundRect(x, y, w, h, r);
        canvas.stroke();
    }

    // Selected / hovered border (drawn on top)
    if (selected || hovered) {
        canvas.setStrokeStyle(selected ? mStyle.nodeSelectedBorderColor : mStyle.nodeHoverBorderColor);
        canvas.setLineWidth(mStyle.nodeBorderWidth * 2);
        canvas.beginPath();
        canvas.roundRect(x, y, w, h, r);
        canvas.stroke();
    }

    // Title text
    {
        std::string titleFont = std::to_string(static_cast<int>(mStyle.titleFontPx)) + "px " + mStyle.titleFontFamily;
        canvas.setFillStyle(mStyle.titleTextColor);
        canvas.setFont(titleFont.c_str());
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(node.title().c_str(), x + w * 0.5f, y + titleH * 0.5f);
    }

    // Input slots
    std::string slotFont = std::to_string(static_cast<int>(mStyle.slotLabelFontPx)) + "px " + mStyle.slotLabelFontFamily;
    canvas.setFont(slotFont.c_str());
    canvas.setTextAlign(TextAlign::Left);
    for (size_t i = 0; i < node.inputCount(); ++i) {
        const Slot& slot = node.input(static_cast<SlotIndex>(i));
        float slotX, slotY;
        node.getInputSlotPosition(static_cast<SlotIndex>(i), slotX, slotY);
        slotX += x;
        slotY += y;

        // Slot circle
        canvas.setFillStyle(slot.color);
        canvas.beginPath();
        canvas.arc(slotX, slotY, mStyle.slotRadius, 0, 2 * 3.14159f);
        canvas.fill();

        // Connected indicator
        if (slot.isConnected()) {
            canvas.setStrokeStyle(mStyle.connectedSlotStroke);
            canvas.setLineWidth(1.5f);
            canvas.stroke();
        }

        // Label
        if (mStyle.drawSlotLabels) {
            canvas.setFillStyle(mStyle.slotLabelColor);
            canvas.fillText(slot.name.c_str(), slotX + mStyle.slotTextOffset, slotY);
        }
    }

    // Output slots
    canvas.setTextAlign(TextAlign::Right);
    for (size_t i = 0; i < node.outputCount(); ++i) {
        const Slot& slot = node.output(static_cast<SlotIndex>(i));
        float slotX, slotY;
        node.getOutputSlotPosition(static_cast<SlotIndex>(i), slotX, slotY);
        slotX += x;
        slotY += y;

        // Slot circle
        canvas.setFillStyle(slot.color);
        canvas.beginPath();
        canvas.arc(slotX, slotY, mStyle.slotRadius, 0, 2 * 3.14159f);
        canvas.fill();

        // Connected indicator
        if (slot.isConnected()) {
            canvas.setStrokeStyle(mStyle.connectedSlotStroke);
            canvas.setLineWidth(1.5f);
            canvas.stroke();
        }

        // Label
        if (mStyle.drawSlotLabels) {
            canvas.setFillStyle(mStyle.slotLabelColor);
            canvas.fillText(slot.name.c_str(), slotX - mStyle.slotTextOffset, slotY);
        }
    }

    // Custom content
    float contentY = y + titleH + 4;
    float contentH = h - titleH - 8;
    if (contentH > 0) {
        node.drawContent(canvas, x + 4, contentY, w - 8, contentH, mStyle);
    }
}

void NodeCanvas::drawConnectionPreview(Canvas2D& canvas) {
    if (mState != State::ConnectingLink) return;

    float x1 = mConnectionStart.x;
    float y1 = mConnectionStart.y;
    float x2 = mConnectionEndX;
    float y2 = mConnectionEndY;

    // If starting from input, swap so curve goes the right direction
    if (mConnectionStart.slotType == SlotType::Input) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }

    uint32_t color = mConnectionValid ? mStyle.connectionPreviewColor : mStyle.connectionPreviewInvalidColor;
    drawLink(canvas, x1, y1, x2, y2, color, mStyle.linkWidth);
}

void NodeCanvas::drawSelectionBox(Canvas2D& canvas) {
    float x = std::min(mSelectionBoxStartX, mSelectionBoxEndX);
    float y = std::min(mSelectionBoxStartY, mSelectionBoxEndY);
    float w = std::abs(mSelectionBoxEndX - mSelectionBoxStartX);
    float h = std::abs(mSelectionBoxEndY - mSelectionBoxStartY);

    canvas.setFillStyle(mStyle.selectionBoxFill);
    canvas.fillRect(x, y, w, h);

    canvas.setStrokeStyle(mStyle.selectionBoxStroke);
    canvas.setLineWidth(1.0f);
    std::vector<float> dash = {4.0f, 4.0f};
    canvas.setLineDash(dash);
    canvas.strokeRect(x, y, w, h);
    canvas.setLineDash({});
}

// ─────────────────────────────────────────────────────────────────────────────
// Hit Testing
// ─────────────────────────────────────────────────────────────────────────────

NodeCanvas::SlotHit NodeCanvas::hitTestSlot(float graphX, float graphY) const {
    SlotHit result;
    float hitRadius = mStyle.slotRadius * 2.0f;

    for (const auto& nodePtr : mGraph.nodes()) {
        const Node& node = *nodePtr;

        // Check inputs
        for (size_t i = 0; i < node.inputCount(); ++i) {
            float slotX, slotY;
            node.getInputSlotPosition(static_cast<SlotIndex>(i), slotX, slotY);
            slotX += node.x();
            slotY += node.y();

            float dx = graphX - slotX;
            float dy = graphY - slotY;
            if (dx * dx + dy * dy <= hitRadius * hitRadius) {
                result.nodeId = node.id();
                result.slotType = SlotType::Input;
                result.slotIndex = static_cast<SlotIndex>(i);
                result.x = slotX;
                result.y = slotY;
                return result;
            }
        }

        // Check outputs
        for (size_t i = 0; i < node.outputCount(); ++i) {
            float slotX, slotY;
            node.getOutputSlotPosition(static_cast<SlotIndex>(i), slotX, slotY);
            slotX += node.x();
            slotY += node.y();

            float dx = graphX - slotX;
            float dy = graphY - slotY;
            if (dx * dx + dy * dy <= hitRadius * hitRadius) {
                result.nodeId = node.id();
                result.slotType = SlotType::Output;
                result.slotIndex = static_cast<SlotIndex>(i);
                result.x = slotX;
                result.y = slotY;
                return result;
            }
        }
    }

    return result;
}

bool NodeCanvas::hitTestNodeTitle(const Node& node, float graphX, float graphY) const {
    return graphX >= node.x() && graphX <= node.x() + node.width() &&
           graphY >= node.y() && graphY <= node.y() + mStyle.nodeTitleHeight;
}

LinkId NodeCanvas::hitTestLink(float graphX, float graphY) const {
    float hitDist = mStyle.linkHitDistance / mZoom;
    LinkId closestLink = kInvalidLinkId;
    float closestDist = hitDist;

    for (const auto& link : mGraph.links()) {
        const Node* srcNode = mGraph.getNode(link.srcNode);
        const Node* dstNode = mGraph.getNode(link.dstNode);
        if (!srcNode || !dstNode) continue;

        float x1, y1, x2, y2;
        srcNode->getOutputSlotPosition(link.srcSlot, x1, y1);
        x1 += srcNode->x();
        y1 += srcNode->y();
        dstNode->getInputSlotPosition(link.dstSlot, x2, y2);
        x2 += dstNode->x();
        y2 += dstNode->y();

        // Sample the bezier/line and find min distance to point
        constexpr int kSamples = 20;
        for (int i = 0; i < kSamples; ++i) {
            float t0 = static_cast<float>(i) / kSamples;
            float t1 = static_cast<float>(i + 1) / kSamples;

            // Evaluate bezier at t0 and t1, check distance to segment
            auto evalBezier = [&](float t) -> std::pair<float, float> {
                if (mStyle.linkStyle == NodeEditorStyle::LinkStyle::Spline) {
                    float dx = std::abs(x2 - x1) * mStyle.linkCurvature;
                    float cp1x = x1 + dx, cp1y = y1;
                    float cp2x = x2 - dx, cp2y = y2;
                    float u = 1.0f - t;
                    float px = u*u*u*x1 + 3*u*u*t*cp1x + 3*u*t*t*cp2x + t*t*t*x2;
                    float py = u*u*u*y1 + 3*u*u*t*cp1y + 3*u*t*t*cp2y + t*t*t*y2;
                    return {px, py};
                }
                return {x1 + t * (x2 - x1), y1 + t * (y2 - y1)};
            };

            auto [ax, ay] = evalBezier(t0);
            auto [bx, by] = evalBezier(t1);

            // Point-to-segment distance
            float segDx = bx - ax, segDy = by - ay;
            float segLen2 = segDx * segDx + segDy * segDy;
            float proj = segLen2 > 0 ? std::clamp(((graphX - ax) * segDx + (graphY - ay) * segDy) / segLen2, 0.0f, 1.0f) : 0.0f;
            float nearX = ax + proj * segDx;
            float nearY = ay + proj * segDy;
            float dist = std::sqrt((graphX - nearX) * (graphX - nearX) + (graphY - nearY) * (graphY - nearY));

            if (dist < closestDist) {
                closestDist = dist;
                closestLink = link.id;
            }
        }
    }

    return closestLink;
}

// ─────────────────────────────────────────────────────────────────────────────
// Mouse Events
// ─────────────────────────────────────────────────────────────────────────────

bool NodeCanvas::onMouseDown(float x, float y, MouseButton button, Modifiers mods) {
    requestFocus();

    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    mDragStartX = x;
    mDragStartY = y;
    mDragLastX = x;
    mDragLastY = y;

    // Right click - context menu
    if (button == MouseButton::Right) {
        NodeId nodeUnderCursor = kInvalidNodeId;
        LinkId linkUnderCursor = kInvalidLinkId;
        Node* hitNode = nodeAtGraphPosition(graphX, graphY);
        if (hitNode) {
            nodeUnderCursor = hitNode->id();
            if (!isNodeSelected(hitNode->id())) {
                if (!mods.shift) {
                    clearSelection();
                }
                selectNode(hitNode->id(), mods.shift);
            }
            bringToFront(hitNode->id());
        } else {
            linkUnderCursor = hitTestLink(graphX, graphY);
            if (linkUnderCursor != kInvalidLinkId && !isLinkSelected(linkUnderCursor)) {
                selectLink(linkUnderCursor, mods.shift);
            }
        }
        if (mContextMenuCallback) {
            mContextMenuCallback(graphX, graphY, nodeUnderCursor, linkUnderCursor);
        }
        return true;
    }

    // Middle click or space+left click - pan
    if (button == MouseButton::Middle || (button == MouseButton::Left && mSpaceHeld)) {
        mState = State::Panning;
        return true;
    }

    // Left click
    if (button == MouseButton::Left) {
        // Check for slot hit first
        SlotHit slotHit = hitTestSlot(graphX, graphY);
        if (slotHit.nodeId != kInvalidNodeId) {
            mState = State::ConnectingLink;
            mConnectionStart = slotHit;
            mConnectionEndX = graphX;
            mConnectionEndY = graphY;
            mConnectionValid = true;
            return true;
        }

        // Check for node hit
        Node* hitNode = nodeAtGraphPosition(graphX, graphY);
        if (hitNode) {
            if (mods.shift) {
                // Shift-click toggles selection
                selectNode(hitNode->id(), true);
            } else if (!isNodeSelected(hitNode->id())) {
                // Click unselected node: clear others and select it
                clearSelection();
                selectNode(hitNode->id(), false);
            }
            // If already selected without shift, keep current selection intact
            bringToFront(hitNode->id());

            // Start dragging from anywhere on the node body
            mState = State::DraggingNode;
            return true;
        }

        // Check for link hit
        LinkId hitLink = hitTestLink(graphX, graphY);
        if (hitLink != kInvalidLinkId) {
            if (mods.shift) {
                if (isLinkSelected(hitLink)) {
                    deselectLink(hitLink);
                } else {
                    selectLink(hitLink, true);
                }
            } else {
                selectLink(hitLink, false);
            }
            return true;
        }

        // Clicked on empty space - start box selection
        if (!mods.shift) {
            clearSelection();
        }
        mState = State::BoxSelecting;
        mSelectionBoxStartX = x;
        mSelectionBoxStartY = y;
        mSelectionBoxEndX = x;
        mSelectionBoxEndY = y;
        return true;
    }

    return false;
}

bool NodeCanvas::onMouseUp(float x, float y, MouseButton button, Modifiers mods) {
    (void)x;
    (void)y;
    (void)button;

    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    if (mState == State::ConnectingLink) {
        // Check if we're over a compatible slot
        SlotHit endSlot = hitTestSlot(graphX, graphY);
        if (endSlot.nodeId != kInvalidNodeId && endSlot.slotType != mConnectionStart.slotType) {
            // Connect the slots
            NodeId srcNode, dstNode;
            SlotIndex srcSlot, dstSlot;

            if (mConnectionStart.slotType == SlotType::Output) {
                srcNode = mConnectionStart.nodeId;
                srcSlot = mConnectionStart.slotIndex;
                dstNode = endSlot.nodeId;
                dstSlot = endSlot.slotIndex;
            } else {
                srcNode = endSlot.nodeId;
                srcSlot = endSlot.slotIndex;
                dstNode = mConnectionStart.nodeId;
                dstSlot = mConnectionStart.slotIndex;
            }

            if (mGraph.canConnect(srcNode, srcSlot, dstNode, dstSlot)) {
                mGraph.connect(srcNode, srcSlot, dstNode, dstSlot);
            }
        }
    }

    if (mState == State::BoxSelecting) {
        // Select nodes within box
        float boxMinX = std::min(mSelectionBoxStartX, mSelectionBoxEndX);
        float boxMinY = std::min(mSelectionBoxStartY, mSelectionBoxEndY);
        float boxMaxX = std::max(mSelectionBoxStartX, mSelectionBoxEndX);
        float boxMaxY = std::max(mSelectionBoxStartY, mSelectionBoxEndY);

        for (const auto& nodePtr : mGraph.nodes()) {
            const Node& node = *nodePtr;
            float nodeCanvasX, nodeCanvasY;
            graphToCanvas(node.x(), node.y(), nodeCanvasX, nodeCanvasY);
            float nodeCanvasX2, nodeCanvasY2;
            graphToCanvas(node.x() + node.width(), node.y() + node.height(), nodeCanvasX2, nodeCanvasY2);

            // Check if node overlaps selection box
            if (nodeCanvasX < boxMaxX && nodeCanvasX2 > boxMinX &&
                nodeCanvasY < boxMaxY && nodeCanvasY2 > boxMinY) {
                selectNode(node.id(), mods.shift || !mSelectedNodes.empty());
            }
        }
    }

    mState = State::None;
    setDirty();
    return true;
}

void NodeCanvas::onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) {
    (void)mods;

    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    switch (mState) {
        case State::Panning: {
            mPanX += dx / mZoom;
            mPanY += dy / mZoom;
            setDirty();
            break;
        }

        case State::DraggingNode: {
            float graphDx = dx / mZoom;
            float graphDy = dy / mZoom;
            moveSelectedNodes(graphDx, graphDy);
            break;
        }

        case State::ConnectingLink: {
            mConnectionEndX = graphX;
            mConnectionEndY = graphY;

            // Check if we're over a compatible slot
            SlotHit endSlot = hitTestSlot(graphX, graphY);
            if (endSlot.nodeId != kInvalidNodeId && endSlot.slotType != mConnectionStart.slotType) {
                NodeId srcNode, dstNode;
                SlotIndex srcSlot, dstSlot;

                if (mConnectionStart.slotType == SlotType::Output) {
                    srcNode = mConnectionStart.nodeId;
                    srcSlot = mConnectionStart.slotIndex;
                    dstNode = endSlot.nodeId;
                    dstSlot = endSlot.slotIndex;
                } else {
                    srcNode = endSlot.nodeId;
                    srcSlot = endSlot.slotIndex;
                    dstNode = mConnectionStart.nodeId;
                    dstSlot = mConnectionStart.slotIndex;
                }

                mConnectionValid = mGraph.canConnect(srcNode, srcSlot, dstNode, dstSlot);
                mConnectionEndX = endSlot.x;
                mConnectionEndY = endSlot.y;
            } else {
                mConnectionValid = true;  // No target yet, show as valid
            }
            setDirty();
            break;
        }

        case State::BoxSelecting: {
            mSelectionBoxEndX = x;
            mSelectionBoxEndY = y;
            setDirty();
            break;
        }

        default:
            break;
    }

    mDragLastX = x;
    mDragLastY = y;
}

void NodeCanvas::onMouseMove(float x, float y, Modifiers mods) {
    (void)mods;

    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    // Update hovered node
    NodeId oldHovered = mHoveredNode;
    Node* hoveredNode = nodeAtGraphPosition(graphX, graphY);
    mHoveredNode = hoveredNode ? hoveredNode->id() : kInvalidNodeId;

    // Update hovered slot
    mHoveredSlot = hitTestSlot(graphX, graphY);

    // Update hovered link (only when not over a node or slot)
    LinkId oldHoveredLink = mHoveredLink;
    if (mHoveredNode == kInvalidNodeId && mHoveredSlot.nodeId == kInvalidNodeId) {
        mHoveredLink = hitTestLink(graphX, graphY);
    } else {
        mHoveredLink = kInvalidLinkId;
    }

    updateHoverCursor();

    if (mHoveredNode != oldHovered || mHoveredLink != oldHoveredLink) {
        setDirty();
    }
}

bool NodeCanvas::onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) {
    (void)dx;
    (void)mods;

    // Zoom towards cursor position
    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    float oldZoom = mZoom;
    float zoomFactor = 1.0f + dy * kZoomSpeed;
    mZoom = std::clamp(mZoom * zoomFactor, mMinZoom, mMaxZoom);

    // Adjust pan so the graph point under the cursor stays fixed
    if (mZoom != oldZoom) {
        mPanX = (x - bounds().left) / mZoom - graphX;
        mPanY = (y - bounds().top) / mZoom - graphY;
    }

    setDirty();
    return true;
}

bool NodeCanvas::onDoubleClick(float x, float y, MouseButton button, Modifiers mods) {
    (void)mods;

    if (button != MouseButton::Left) return false;

    float graphX, graphY;
    canvasToGraph(x, y, graphX, graphY);

    // Double-click on node title to collapse
    Node* hitNode = nodeAtGraphPosition(graphX, graphY);
    if (hitNode && hitTestNodeTitle(*hitNode, graphX, graphY)) {
        hitNode->setCollapsed(!hitNode->isCollapsed());
        setDirty();
        return true;
    }

    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// Keyboard Events
// ─────────────────────────────────────────────────────────────────────────────

bool NodeCanvas::onKeyDown(WidgetKey key, Modifiers mods) {
    switch (key) {
        case WidgetKey::Space:
            mSpaceHeld = true;
            setCursor(CursorType::Move);
            return true;

        case WidgetKey::Delete:
        case WidgetKey::Backspace:
            deleteSelected();
            return true;

        case WidgetKey::A:
            if (mods.ctrl || mods.gui) {
                selectAll();
                return true;
            }
            break;

        case WidgetKey::Escape:
            if (mState != State::None) {
                mState = State::None;
                setDirty();
            } else {
                clearSelection();
            }
            return true;

        case WidgetKey::Home:
            fitToContent();
            return true;

        case WidgetKey::Left:
            if (mods.shift && !mSelectedNodes.empty()) {
                navigateToAdjacentNode(-1, 0);
            } else if (!mSelectedNodes.empty()) {
                float delta = mods.ctrl ? kFastPanSpeed : kPanSpeed;
                moveSelectedNodes(-delta / mZoom, 0);
            }
            return true;

        case WidgetKey::Right:
            if (mods.shift && !mSelectedNodes.empty()) {
                navigateToAdjacentNode(1, 0);
            } else if (!mSelectedNodes.empty()) {
                float delta = mods.ctrl ? kFastPanSpeed : kPanSpeed;
                moveSelectedNodes(delta / mZoom, 0);
            }
            return true;

        case WidgetKey::Up:
            if (mods.shift && !mSelectedNodes.empty()) {
                navigateToAdjacentNode(0, -1);
            } else if (!mSelectedNodes.empty()) {
                float delta = mods.ctrl ? kFastPanSpeed : kPanSpeed;
                moveSelectedNodes(0, -delta / mZoom);
            }
            return true;

        case WidgetKey::Down:
            if (mods.shift && !mSelectedNodes.empty()) {
                navigateToAdjacentNode(0, 1);
            } else if (!mSelectedNodes.empty()) {
                float delta = mods.ctrl ? kFastPanSpeed : kPanSpeed;
                moveSelectedNodes(0, delta / mZoom);
            }
            return true;

        default:
            break;
    }

    return false;
}

void NodeCanvas::updateHoverCursor() {
    if (mHoveredSlot.nodeId != kInvalidNodeId) {
        setCursor(CursorType::Crosshair);
    } else if (mSpaceHeld) {
        setCursor(CursorType::Move);
    } else if (mHoveredNode != kInvalidNodeId) {
        setCursor(CursorType::Hand);
    } else if (mHoveredLink != kInvalidLinkId) {
        setCursor(CursorType::Hand);
    } else {
        setCursor(CursorType::Arrow);
    }
}

bool NodeCanvas::onKeyUp(WidgetKey key, Modifiers) {
    if (key != WidgetKey::Space) return false;
    mSpaceHeld = false;
    updateHoverCursor();
    return true;
}

void NodeCanvas::onFocusGained() {
    setDirty();
}

void NodeCanvas::onFocusLost() {
    mSpaceHeld = false;
    setCursor(CursorType::Arrow);
    mState = State::None;
    setDirty();
}

// ─────────────────────────────────────────────────────────────────────────────
// Keyboard Navigation
// ─────────────────────────────────────────────────────────────────────────────

void NodeCanvas::navigateToAdjacentNode(int dx, int dy) {
    if (mSelectedNodes.empty()) return;

    // Use first selected node as reference
    NodeId refId = *mSelectedNodes.begin();
    Node* refNode = mGraph.getNode(refId);
    if (!refNode) return;

    float refX = refNode->x() + refNode->width() * 0.5f;
    float refY = refNode->y() + refNode->height() * 0.5f;

    Node* nearest = findNearestNode(refX, refY, dx, dy);
    if (nearest) {
        clearSelection();
        selectNode(nearest->id());
        centerOnNode(nearest->id());
    }
}

Node* NodeCanvas::findNearestNode(float x, float y, int dx, int dy) {
    Node* nearest = nullptr;
    float nearestDist = std::numeric_limits<float>::max();

    for (const auto& nodePtr : mGraph.nodes()) {
        Node& node = *nodePtr;
        if (mSelectedNodes.count(node.id())) continue;

        float nodeX = node.x() + node.width() * 0.5f;
        float nodeY = node.y() + node.height() * 0.5f;

        float deltaX = nodeX - x;
        float deltaY = nodeY - y;

        // Check direction
        if (dx > 0 && deltaX <= 0) continue;
        if (dx < 0 && deltaX >= 0) continue;
        if (dy > 0 && deltaY <= 0) continue;
        if (dy < 0 && deltaY >= 0) continue;

        float dist = deltaX * deltaX + deltaY * deltaY;
        if (dist < nearestDist) {
            nearestDist = dist;
            nearest = &node;
        }
    }

    return nearest;
}

} // namespace mgfx::nodes
