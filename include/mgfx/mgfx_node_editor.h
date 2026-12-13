#pragma once

/**
 * @defgroup NodeEditor Node Editor
 * @brief Native node graph editor with litegraph.js-like functionality
 *
 * A native C++ node editor built on the MGFX widget system with full keyboard
 * control, mouse zoom/pan, and customization.
 *
 * ## Quick Start
 *
 * @code
 * #include "mgfx_node_editor.h"
 *
 * // Create canvas
 * auto* canvas = ctx->root()->createChild<mgfx::nodes::NodeCanvas>(bounds);
 *
 * // Register node types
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
 * // Create nodes
 * auto node = mgfx::nodes::NodeRegistry::create("math/add");
 * node->setPosition(100, 100);
 * canvas->graph().addNode(std::move(node));
 *
 * // Set up context menu
 * canvas->setContextMenuCallback([&canvas](float x, float y, nodes::NodeId nodeUnderCursor, nodes::LinkId linkUnderCursor) {
 *     // Show popup menu, create node at position...
 * });
 * @endcode
 *
 * @see mgfx::nodes::NodeCanvas
 * @see mgfx::nodes::NodeGraph
 * @see mgfx::nodes::NodeRegistry
 */

#include "mgfx_node_graph.h"
#include "mgfx_node_canvas.h"
#include "mgfx_node_registry.h"
