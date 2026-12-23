# MGFX Node Editor

A native C++ node graph editor built on the MGFX widget system, providing litegraph.js-like functionality without JavaScript dependencies.

## Overview

The node editor allows you to create visual data flow graphs where nodes process inputs and produce outputs. Nodes are connected via links that transfer data between slots. The graph executes in topological order, propagating values from source nodes to destination nodes.

![Node Editor Screenshot](../examples/node_editor_demo/screenshot.png)

## Quick Start

```cpp
#include <mgfx/mgfx_node_editor.h>

using namespace mgfx::nodes;

// Register built-in nodes (call once at startup)
registerBuiltinNodes();

// Create a node canvas widget
auto canvas = container->createChild<NodeCanvas>(bounds);

// Access the graph
NodeGraph& graph = canvas->graph();

// Create nodes
auto num = std::make_unique<NumberNode>();
num->setPosition(100, 100);
num->setValue(42.0);
NodeId numId = graph.addNode(std::move(num));

auto watch = std::make_unique<WatchNode>();
watch->setPosition(300, 100);
NodeId watchId = graph.addNode(std::move(watch));

// Connect nodes: num.Value -> watch.Value
graph.connect(numId, 0, watchId, 0);

// Execute the graph
graph.execute();
```

## Architecture

### Data Model vs Widget

The node editor uses a hybrid architecture:

- **Data classes** (`Node`, `Link`, `Slot`, `NodeGraph`) - Lightweight, non-widget classes that store graph structure and data. Efficient for large graphs.
- **Widget** (`NodeCanvas`) - A Container subclass that renders the graph and handles user interaction.

This separation allows the graph to exist independently of any UI, enabling headless execution, serialization, and testing.

### Class Hierarchy

```
NodeGraph           - Contains nodes and links, handles execution
  Node              - Base class for all node types
    NumberNode      - Outputs a constant number
    MathNode        - Performs arithmetic operations
    WatchNode       - Displays input value
    TimeNode        - Outputs elapsed time
  Link              - Connection between two slots
  Slot              - Input or output connection point

NodeCanvas          - Widget for rendering and interaction
NodeRegistry        - Factory for creating nodes by type name
```

## Core Classes

### Node

Base class for all nodes. Override `onExecute()` to implement custom logic.

```cpp
class MyNode : public Node {
public:
    MyNode() {
        setType("custom/mynode");
        setTitle("My Node");
        addInput("In", "number");
        addOutput("Out", "number");
    }

    void onExecute() override {
        auto input = getInputData(0);
        if (input.has_value()) {
            double value = std::any_cast<double>(input);
            setOutputData(0, value * 2.0);  // Double the input
        }
    }
};
```

**Key methods:**
- `addInput(name, dataType, color)` - Add an input slot
- `addOutput(name, dataType, color)` - Add an output slot
- `getInputData(slotIndex)` - Get data from connected input
- `setOutputData(slotIndex, data)` - Set output data
- `setPosition(x, y)` - Set node position in graph
- `setSize(w, h)` - Set node dimensions
- `setBgColor(color)` - Set body background color

### NodeGraph

Container for nodes and links. Manages execution order.

```cpp
NodeGraph graph;

// Add nodes
NodeId id = graph.addNode(std::make_unique<NumberNode>());

// Connect nodes (srcNode, srcSlot, dstNode, dstSlot)
LinkId link = graph.connect(node1Id, 0, node2Id, 0);

// Execute all nodes in topological order
graph.execute();

// Serialization
std::string json = graph.serialize();
graph.deserialize(json, [](const std::string& type) {
    return NodeRegistry::create(type);
});
```

### NodeCanvas

Widget that renders and manages interaction with a NodeGraph.

```cpp
NodeCanvas* canvas = parent->createChild<NodeCanvas>(bounds);

// Access graph
auto nodeId = canvas->graph().addNode(std::make_unique<NumberNode>());

// View control
canvas->setZoom(1.5f);
canvas->setPan(100, 50);
canvas->fitToContent();
canvas->centerOnNode(nodeId);

// Selection
canvas->selectNode(nodeId);
canvas->selectAll();
canvas->clearSelection();
canvas->deleteSelected();

// Context menu
canvas->setContextMenuCallback([](float graphX, float graphY,
                                  mgfx::nodes::NodeId nodeUnderCursor,
                                  mgfx::nodes::LinkId linkUnderCursor) {
    // Show popup menu at graph position
    // nodeUnderCursor is kInvalidNodeId if right-clicked on empty space
});
```

### NodeRegistry

Factory for creating nodes by type name. Essential for deserialization.

```cpp
// Register a custom node type
NodeRegistry::registerType("custom/mynode", []() {
    return std::make_unique<MyNode>();
}, "My Node", "Does something useful");

// Create node by type
auto node = NodeRegistry::create("custom/mynode");

// Get all registered types
auto types = NodeRegistry::typeInfos();
for (const auto& info : types) {
    printf("%s: %s\n", info.type.c_str(), info.description.c_str());
}
```

## Built-in Nodes

### basic/number
Outputs a constant numeric value. Set via `setValue(double)`.

### basic/watch
Displays the value of its input. Useful for debugging.

### basic/time
Outputs elapsed time in seconds since program start.

### math/add, subtract, multiply, divide
Two-input arithmetic operations.

### math/power
Raises A to the power of B.

### math/modulo
Remainder of A divided by B.

### math/min, math/max
Returns smaller/larger of two inputs.

## Keyboard Controls

| Key | Action |
|-----|--------|
| Arrow keys | Move selected nodes. Hold Ctrl for larger steps. |
| Shift + Arrows | Navigate to adjacent node |
| Delete / Backspace | Delete selected nodes |
| Ctrl/Cmd+A | Select all nodes |
| Home | Fit view to show all nodes |
| Escape | Cancel the current interaction or clear selection |
| Space | Hold to pan with a left drag |

## Mouse Controls

| Action | Effect |
|--------|--------|
| Left drag on the node body or title bar | Move node |
| Left drag on slot | Create connection |
| Left click on background | Clear selection |
| Left click on node | Select node |
| Shift + click | Add to selection |
| Middle drag or Space + left drag | Pan view |
| Scroll wheel | Zoom in/out |
| Right click | Context menu |
| Box select | Select multiple nodes |

## Data Types

Slots have a `dataType` string that determines compatibility:

- `"number"` - Numeric values (double)
- `"string"` - Text strings
- `"*"` - Wildcard, accepts any type

Links can only be created between compatible types. Wildcard (`"*"`) accepts any type.

## Styling

Customize appearance via `NodeEditorStyle`:

```cpp
NodeEditorStyle& style = canvas->style();

// Background
style.bgColor = 0xFF202020;
style.gridColor = 0xFF303030;
style.gridSize = 20.0f;

// Nodes
style.nodeTitleHeight = 24.0f;
style.nodeRounding = 6.0f;
style.nodeSelectedBorderColor = 0xFFFFAA00;

// Links
style.linkWidth = 2.0f;
style.linkStyle = NodeEditorStyle::LinkStyle::Spline;
style.linkCurvature = 0.5f;
```

## Serialization

Graphs serialize to JSON for save/load:

```cpp
// Save
std::string json = graph.serialize();
std::ofstream("graph.json") << json;

// Load
std::ifstream file("graph.json");
std::stringstream buffer;
buffer << file.rdbuf();

graph.deserialize(buffer.str(), [](const std::string& type) {
    return NodeRegistry::create(type);
});
```

The quick start produces the following JSON. Both nodes, their link and the
number's value survive a save and reload. `NumberNode` stores its value in the
optional `state` string. To save data in your own nodes, override `saveState()`
to return a string and `loadState()` to restore it. If `loadState()` returns
false, `deserialize()` fails. Graphs saved without `state` keep each node's defaults.

```json
{
  "nodes": [
    {
      "id": 0,
      "type": "basic/number",
      "title": "Number",
      "x": 100,
      "y": 100,
      "width": 140,
      "height": 70,
      "bgColor": 4281685301,
      "titleBgColor": 4282729797,
      "collapsed": false,
      "state": "42",
      "inputs": [
      ],
      "outputs": [
        {"name": "Value", "dataType": "number", "color": 4287168392}
      ]
    },
    {
      "id": 1,
      "type": "basic/watch",
      "title": "Watch",
      "x": 300,
      "y": 100,
      "width": 140,
      "height": 70,
      "bgColor": 4281677141,
      "titleBgColor": 4282729797,
      "collapsed": false,
      "inputs": [
        {"name": "Value", "dataType": "*", "color": 4289374975}
      ],
      "outputs": [
      ]
    }
  ],
  "links": [
    {"id": 0, "srcNode": 0, "srcSlot": 0, "dstNode": 1, "dstSlot": 0, "color": 4287168392}
  ]
}
```

## Creating Custom Nodes

1. **Subclass Node**:
```cpp
class GainNode : public Node {
    double mGain = 1.0;
public:
    GainNode() {
        setType("audio/gain");
        setTitle("Gain");
        setBgColor(0xFF445544);
        addInput("In", "number");
        addOutput("Out", "number");
        setSize(120, 70);
    }

    void setGain(double g) { mGain = g; }

    void onExecute() override {
        if (auto in = getInputData(0); in.has_value()) {
            double value = std::any_cast<double>(in);
            setOutputData(0, value * mGain);
        }
    }

    void drawContent(Canvas2D& canvas, float x, float y, float w, float h,
                     const NodeEditorStyle& style) override {
        char buf[32];
        snprintf(buf, sizeof(buf), "x%.2f", mGain);
        canvas.setFillStyle(0xFFFFFFFF);
        canvas.setTextAlign(TextAlign::Center);
        canvas.fillText(buf, x + w/2, y + h/2);
    }
};
```

2. **Register the type**:
```cpp
NodeRegistry::registerType("audio/gain", []() {
    return std::make_unique<GainNode>();
}, "Gain", "Multiplies input by gain factor");
```

3. **Use in graph**:
```cpp
auto gain = std::make_unique<GainNode>();
gain->setGain(0.5);
graph.addNode(std::move(gain));
```

## Example: Building a Math Graph

```cpp
#include <mgfx/mgfx_node_editor.h>

void createMathGraph(NodeCanvas* canvas) {
    auto& graph = canvas->graph();

    // Create number inputs
    auto num1 = std::make_unique<NumberNode>();
    num1->setPosition(50, 50);
    num1->setValue(10.0);
    NodeId n1 = graph.addNode(std::move(num1));

    auto num2 = std::make_unique<NumberNode>();
    num2->setPosition(50, 150);
    num2->setValue(20.0);
    NodeId n2 = graph.addNode(std::move(num2));

    // Create Add node
    auto add = std::make_unique<MathNode>(MathNode::Operation::Add);
    add->setPosition(250, 100);
    NodeId addId = graph.addNode(std::move(add));

    // Create Watch to see result
    auto watch = std::make_unique<WatchNode>();
    watch->setPosition(450, 100);
    NodeId watchId = graph.addNode(std::move(watch));

    // Connect: num1 -> add.A, num2 -> add.B, add -> watch
    graph.connect(n1, 0, addId, 0);
    graph.connect(n2, 0, addId, 1);
    graph.connect(addId, 0, watchId, 0);

    // Execute and fit view
    graph.execute();
    canvas->fitToContent();
}
```

## Files

| File | Description |
|------|-------------|
| `mgfx_node_editor.h` | Main include header |
| `mgfx_node_graph.h/cpp` | Node, Link, Slot, NodeGraph classes |
| `mgfx_node_canvas.h/cpp` | NodeCanvas widget |
| `mgfx_node_registry.h/cpp` | NodeRegistry and built-in nodes |

## See Also

- `examples/node_editor_demo/` - Complete demo application
- `mgfx_widget.h` - Widget system documentation
- `mgfx_canvas.h` - Canvas2D drawing API
