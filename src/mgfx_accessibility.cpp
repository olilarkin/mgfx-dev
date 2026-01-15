#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY

#include "mgfx_window.h"

#include <accesskit.h>

#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

namespace mgfx {

// Forward declarations for platform-specific adapter
// These are implemented in mgfx_accessibility_mac.mm, _win.cpp, _linux.cpp
// actionCallback is called when assistive tech triggers an action
using PlatformActionCallback = void(*)(void* userData, accesskit_node_id target,
                                        accesskit_action action, const accesskit_action_data* data);
void* createPlatformAdapter(Window* window, PlatformActionCallback callback, void* callbackData);
void destroyPlatformAdapter(void* adapter);
void updatePlatformAdapter(void* adapter, accesskit_tree_update* update, bool isInitialTree);

// === AccessibleNodeBuilder Implementation ===

struct AccessibleNodeBuilder::Impl {
    NodeId id;
    Role role;

    // Basic properties
    std::string name;
    std::string description;
    Rect bounds;

    // State flags
    bool focusable = false;
    bool focused = false;
    bool disabled = false;
    bool hidden = false;
    std::optional<bool> expanded;
    bool selected = false;
    std::optional<bool> checked;
    std::optional<bool> pressed;
    bool required = false;
    bool readOnly = false;

    // Values
    std::optional<std::string> value;
    std::optional<float> numericValue;
    std::optional<float> minValue;
    std::optional<float> maxValue;
    std::optional<float> step;

    // Relationships
    std::optional<NodeId> parent;
    std::vector<NodeId> children;
    std::optional<NodeId> labelledBy;
    std::optional<NodeId> describedBy;
    std::optional<NodeId> controls;

    // Text
    std::optional<std::string> textValue;
    std::optional<size_t> textSelectionStart;
    std::optional<size_t> textSelectionEnd;
    std::optional<std::string> placeholder;

    // Live regions
    Live live = Live::Off;
    bool atomic = false;
    bool busy = false;

    // Action callbacks
    std::function<void()> onActivate;
    std::function<void()> onFocus;
    std::function<void(float)> onSetValue;
    std::function<void(const std::string&)> onSetTextValue;
    std::function<void()> onIncrement;
    std::function<void()> onDecrement;
    std::function<void()> onExpand;
    std::function<void()> onCollapse;
    std::function<void()> onScrollIntoView;

    Impl(NodeId id, Role role) : id(id), role(role) {}
};

AccessibleNodeBuilder::AccessibleNodeBuilder(NodeId id, Role role)
    : impl_(std::make_unique<Impl>(id, role)) {}

AccessibleNodeBuilder::~AccessibleNodeBuilder() = default;

AccessibleNodeBuilder::AccessibleNodeBuilder(AccessibleNodeBuilder&&) noexcept = default;
AccessibleNodeBuilder& AccessibleNodeBuilder::operator=(AccessibleNodeBuilder&&) noexcept = default;

AccessibleNodeBuilder& AccessibleNodeBuilder::setName(const std::string& name) {
    impl_->name = name;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setDescription(const std::string& description) {
    impl_->description = description;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setBounds(const Rect& bounds) {
    impl_->bounds = bounds;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setBounds(float x, float y, float width, float height) {
    impl_->bounds = Rect::xywh(x, y, width, height);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setFocusable(bool focusable) {
    impl_->focusable = focusable;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setFocused(bool focused) {
    impl_->focused = focused;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setDisabled(bool disabled) {
    impl_->disabled = disabled;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setHidden(bool hidden) {
    impl_->hidden = hidden;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setExpanded(bool expanded) {
    impl_->expanded = expanded;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setSelected(bool selected) {
    impl_->selected = selected;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setChecked(bool checked) {
    impl_->checked = checked;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setPressed(bool pressed) {
    impl_->pressed = pressed;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setRequired(bool required) {
    impl_->required = required;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setReadOnly(bool readOnly) {
    impl_->readOnly = readOnly;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setValue(const std::string& value) {
    impl_->value = value;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setNumericValue(float value) {
    impl_->numericValue = value;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setValueRange(float min, float max, float step) {
    impl_->minValue = min;
    impl_->maxValue = max;
    if (step > 0) {
        impl_->step = step;
    }
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setParent(NodeId parentId) {
    impl_->parent = parentId;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::addChild(NodeId childId) {
    impl_->children.push_back(childId);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setChildren(const std::vector<NodeId>& children) {
    impl_->children = children;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setLabelledBy(NodeId labelId) {
    impl_->labelledBy = labelId;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setDescribedBy(NodeId descriptionId) {
    impl_->describedBy = descriptionId;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setControls(NodeId controlledId) {
    impl_->controls = controlledId;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setTextValue(const std::string& text) {
    impl_->textValue = text;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setTextSelection(size_t start, size_t end) {
    impl_->textSelectionStart = start;
    impl_->textSelectionEnd = end;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setPlaceholder(const std::string& placeholder) {
    impl_->placeholder = placeholder;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setLive(Live live) {
    impl_->live = live;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setAtomic(bool atomic) {
    impl_->atomic = atomic;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::setBusy(bool busy) {
    impl_->busy = busy;
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onActivate(std::function<void()> callback) {
    impl_->onActivate = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onFocus(std::function<void()> callback) {
    impl_->onFocus = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onSetValue(std::function<void(float)> callback) {
    impl_->onSetValue = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onSetTextValue(std::function<void(const std::string&)> callback) {
    impl_->onSetTextValue = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onIncrement(std::function<void()> callback) {
    impl_->onIncrement = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onDecrement(std::function<void()> callback) {
    impl_->onDecrement = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onExpand(std::function<void()> callback) {
    impl_->onExpand = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onCollapse(std::function<void()> callback) {
    impl_->onCollapse = std::move(callback);
    return *this;
}

AccessibleNodeBuilder& AccessibleNodeBuilder::onScrollIntoView(std::function<void()> callback) {
    impl_->onScrollIntoView = std::move(callback);
    return *this;
}

// === Helper: Convert MGFX Role to AccessKit Role ===

static accesskit_role toAccessKitRole(Role role) {
    switch (role) {
        case Role::Unknown: return ACCESSKIT_ROLE_UNKNOWN;
        case Role::Window: return ACCESSKIT_ROLE_WINDOW;
        case Role::Dialog: return ACCESSKIT_ROLE_DIALOG;
        case Role::AlertDialog: return ACCESSKIT_ROLE_ALERT_DIALOG;
        case Role::Group: return ACCESSKIT_ROLE_GROUP;
        case Role::Panel: return ACCESSKIT_ROLE_PANE;
        case Role::Button: return ACCESSKIT_ROLE_BUTTON;
        case Role::CheckBox: return ACCESSKIT_ROLE_CHECK_BOX;
        case Role::RadioButton: return ACCESSKIT_ROLE_RADIO_BUTTON;
        case Role::Switch: return ACCESSKIT_ROLE_SWITCH;
        case Role::Slider: return ACCESSKIT_ROLE_SLIDER;
        case Role::SpinButton: return ACCESSKIT_ROLE_SPIN_BUTTON;
        case Role::ComboBox: return ACCESSKIT_ROLE_COMBO_BOX;
        case Role::ListBox: return ACCESSKIT_ROLE_LIST_BOX;
        case Role::TextInput: return ACCESSKIT_ROLE_TEXT_INPUT;
        case Role::MultilineTextInput: return ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
        case Role::Label: return ACCESSKIT_ROLE_LABEL;
        case Role::StaticText: return ACCESSKIT_ROLE_LABEL;  // No STATIC_TEXT in AccessKit C API
        case Role::Image: return ACCESSKIT_ROLE_IMAGE;
        case Role::Link: return ACCESSKIT_ROLE_LINK;
        case Role::Heading: return ACCESSKIT_ROLE_HEADING;
        case Role::Paragraph: return ACCESSKIT_ROLE_PARAGRAPH;
        case Role::List: return ACCESSKIT_ROLE_LIST;
        case Role::ListItem: return ACCESSKIT_ROLE_LIST_ITEM;
        case Role::Tree: return ACCESSKIT_ROLE_TREE;
        case Role::TreeItem: return ACCESSKIT_ROLE_TREE_ITEM;
        case Role::Grid: return ACCESSKIT_ROLE_GRID;
        case Role::GridCell: return ACCESSKIT_ROLE_CELL;
        case Role::Row: return ACCESSKIT_ROLE_ROW;
        case Role::Column: return ACCESSKIT_ROLE_COLUMN_HEADER;  // No standalone COLUMN role
        case Role::Menu: return ACCESSKIT_ROLE_MENU;
        case Role::MenuBar: return ACCESSKIT_ROLE_MENU_BAR;
        case Role::MenuItem: return ACCESSKIT_ROLE_MENU_ITEM;
        case Role::MenuItemCheckBox: return ACCESSKIT_ROLE_MENU_ITEM_CHECK_BOX;
        case Role::MenuItemRadio: return ACCESSKIT_ROLE_MENU_ITEM_RADIO;
        case Role::ProgressBar: return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
        case Role::Meter: return ACCESSKIT_ROLE_METER;
        case Role::StatusBar: return ACCESSKIT_ROLE_STATUS;
        case Role::Tooltip: return ACCESSKIT_ROLE_TOOLTIP;
        case Role::Alert: return ACCESSKIT_ROLE_ALERT;
        case Role::ScrollBar: return ACCESSKIT_ROLE_SCROLL_BAR;
        case Role::ScrollView: return ACCESSKIT_ROLE_SCROLL_VIEW;
        case Role::TabList: return ACCESSKIT_ROLE_TAB_LIST;
        case Role::Tab: return ACCESSKIT_ROLE_TAB;
        case Role::TabPanel: return ACCESSKIT_ROLE_TAB_PANEL;
        case Role::Canvas: return ACCESSKIT_ROLE_CANVAS;
        case Role::Figure: return ACCESSKIT_ROLE_FIGURE;
        case Role::Banner: return ACCESSKIT_ROLE_BANNER;
        case Role::Complementary: return ACCESSKIT_ROLE_COMPLEMENTARY;
        case Role::ContentInfo: return ACCESSKIT_ROLE_CONTENT_INFO;
        case Role::Form: return ACCESSKIT_ROLE_FORM;
        case Role::Main: return ACCESSKIT_ROLE_MAIN;
        case Role::Navigation: return ACCESSKIT_ROLE_NAVIGATION;
        case Role::Region: return ACCESSKIT_ROLE_REGION;
        case Role::Search: return ACCESSKIT_ROLE_SEARCH;
        default: return ACCESSKIT_ROLE_UNKNOWN;
    }
}

// === AccessibilityContext Implementation ===

// Stored node data (copies from AccessibleNodeBuilder::Impl)
struct NodeData {
    NodeId id;
    Role role;

    // Basic properties
    std::string name;
    std::string description;
    Rect bounds;

    // State flags
    bool focusable = false;
    bool focused = false;
    bool disabled = false;
    bool hidden = false;
    std::optional<bool> expanded;
    bool selected = false;
    std::optional<bool> checked;
    std::optional<bool> pressed;
    bool required = false;
    bool readOnly = false;

    // Values
    std::optional<std::string> value;
    std::optional<float> numericValue;
    std::optional<float> minValue;
    std::optional<float> maxValue;
    std::optional<float> step;

    // Relationships
    std::optional<NodeId> parent;
    std::vector<NodeId> children;

    // Text
    std::optional<std::string> textValue;
    std::optional<std::string> placeholder;

    // Live regions
    Live live = Live::Off;
    bool atomic = false;
    bool busy = false;

    // Action callbacks
    std::function<void()> onActivate;
    std::function<void()> onFocus;
    std::function<void(float)> onSetValue;
    std::function<void(const std::string&)> onSetTextValue;
    std::function<void()> onIncrement;
    std::function<void()> onDecrement;
    std::function<void()> onExpand;
    std::function<void()> onCollapse;
    std::function<void()> onScrollIntoView;

};

struct AccessibilityContext::Impl {
    Window* window = nullptr;

    // Current frame's nodes
    std::vector<std::unique_ptr<NodeData>> pendingNodes;

    // Committed tree (for hit testing and focus management)
    std::unordered_map<NodeId, std::unique_ptr<NodeData>> nodes;
    std::vector<NodeId> focusOrder;  // Nodes in tab order
    NodeId focusedNodeId = kRootNodeId;
    bool windowFocused = false;

    // Action callback
    AccessibilityActionCallback actionCallback;

    // Platform adapter (implemented in platform-specific files)
    void* platformAdapter = nullptr;

    Impl(Window* w) : window(w) {}

    // Build an AccessKit node from our node data
    accesskit_node* buildAccessKitNode(const NodeData& node) {
        accesskit_node* akNode = accesskit_node_new(toAccessKitRole(node.role));

        // Name (label in AccessKit C API)
        if (!node.name.empty()) {
            accesskit_node_set_label(akNode, node.name.c_str());
        }

        // Description
        if (!node.description.empty()) {
            accesskit_node_set_description(akNode, node.description.c_str());
        }

        // Bounds
        accesskit_rect rect;
        rect.x0 = node.bounds.left;
        rect.y0 = node.bounds.top;
        rect.x1 = node.bounds.right;
        rect.y1 = node.bounds.bottom;
        accesskit_node_set_bounds(akNode, rect);

        // State flags - focusable nodes support FOCUS action
        if (node.focusable) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_FOCUS);
        }
        if (node.disabled) {
            accesskit_node_set_disabled(akNode);
        }
        if (node.hidden) {
            accesskit_node_set_hidden(akNode);
        }
        if (node.selected) {
            accesskit_node_set_selected(akNode, true);
        }
        if (node.expanded.has_value()) {
            accesskit_node_set_expanded(akNode, *node.expanded);
        }
        if (node.checked.has_value()) {
            accesskit_node_set_toggled(akNode,
                *node.checked ? ACCESSKIT_TOGGLED_TRUE : ACCESSKIT_TOGGLED_FALSE);
        }

        // Value
        if (node.value.has_value()) {
            accesskit_node_set_value(akNode, node.value->c_str());
        }
        if (node.numericValue.has_value()) {
            accesskit_node_set_numeric_value(akNode, *node.numericValue);
        }
        if (node.minValue.has_value()) {
            accesskit_node_set_min_numeric_value(akNode, *node.minValue);
        }
        if (node.maxValue.has_value()) {
            accesskit_node_set_max_numeric_value(akNode, *node.maxValue);
        }
        if (node.step.has_value()) {
            accesskit_node_set_numeric_value_step(akNode, *node.step);
        }

        // Children
        if (!node.children.empty()) {
            accesskit_node_set_children(akNode, node.children.size(), node.children.data());
        }

        // Text
        if (node.textValue.has_value()) {
            accesskit_node_set_value(akNode, node.textValue->c_str());
        }
        if (node.placeholder.has_value()) {
            accesskit_node_set_placeholder(akNode, node.placeholder->c_str());
        }

        // Live regions
        if (node.live != Live::Off) {
            accesskit_live live = (node.live == Live::Assertive)
                ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_POLITE;
            accesskit_node_set_live(akNode, live);
        }
        if (node.atomic) {
            accesskit_node_set_live_atomic(akNode);
        }
        if (node.busy) {
            accesskit_node_set_busy(akNode);
        }

        // Actions
        if (node.onActivate) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_CLICK);
        }
        if (node.onFocus) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_FOCUS);
        }
        if (node.onSetValue || node.onSetTextValue) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_SET_VALUE);
        }
        if (node.onIncrement) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_INCREMENT);
        }
        if (node.onDecrement) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_DECREMENT);
        }
        if (node.onExpand) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_EXPAND);
        }
        if (node.onCollapse) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_COLLAPSE);
        }
        if (node.onScrollIntoView) {
            accesskit_node_add_action(akNode, ACCESSKIT_ACTION_SCROLL_INTO_VIEW);
        }

        return akNode;
    }

    void handleAction(NodeId targetId, accesskit_action action, const accesskit_action_data* data) {
        auto it = nodes.find(targetId);
        if (it == nodes.end()) return;

        auto& node = *it->second;

        switch (action) {
            case ACCESSKIT_ACTION_CLICK:
                if (node.onActivate) node.onActivate();
                break;
            case ACCESSKIT_ACTION_FOCUS:
                if (node.onFocus) node.onFocus();
                focusedNodeId = targetId;
                break;
            case ACCESSKIT_ACTION_INCREMENT:
                if (node.onIncrement) node.onIncrement();
                break;
            case ACCESSKIT_ACTION_DECREMENT:
                if (node.onDecrement) node.onDecrement();
                break;
            case ACCESSKIT_ACTION_EXPAND:
                if (node.onExpand) node.onExpand();
                break;
            case ACCESSKIT_ACTION_COLLAPSE:
                if (node.onCollapse) node.onCollapse();
                break;
            case ACCESSKIT_ACTION_SCROLL_INTO_VIEW:
                if (node.onScrollIntoView) node.onScrollIntoView();
                break;
            case ACCESSKIT_ACTION_SET_VALUE:
                if (data && node.onSetValue) {
                    // Handle numeric value
                    node.onSetValue(static_cast<float>(data->numeric_value));
                } else if (data && node.onSetTextValue && data->value) {
                    node.onSetTextValue(data->value);
                }
                break;
            default:
                break;
        }

        // Also notify custom callback
        if (actionCallback) {
            AccessibilityAction a11yAction;
            switch (action) {
                case ACCESSKIT_ACTION_CLICK: a11yAction = AccessibilityAction::Activate; break;
                case ACCESSKIT_ACTION_FOCUS: a11yAction = AccessibilityAction::Focus; break;
                case ACCESSKIT_ACTION_INCREMENT: a11yAction = AccessibilityAction::Increment; break;
                case ACCESSKIT_ACTION_DECREMENT: a11yAction = AccessibilityAction::Decrement; break;
                case ACCESSKIT_ACTION_EXPAND: a11yAction = AccessibilityAction::Expand; break;
                case ACCESSKIT_ACTION_COLLAPSE: a11yAction = AccessibilityAction::Collapse; break;
                case ACCESSKIT_ACTION_SCROLL_INTO_VIEW: a11yAction = AccessibilityAction::ScrollIntoView; break;
                case ACCESSKIT_ACTION_SET_VALUE: a11yAction = AccessibilityAction::SetValue; break;
                default: return;
            }
            actionCallback(targetId, a11yAction);
        }
    }
};

AccessibilityContext::AccessibilityContext(Window* window)
    : impl_(std::make_unique<Impl>(window)) {
    // Create platform-specific adapter with action callback
    // Use a lambda-style static callback that can access Impl through void*
    auto callback = [](void* userData, accesskit_node_id target,
                       accesskit_action action, const accesskit_action_data* data) {
        static_cast<Impl*>(userData)->handleAction(target, action, data);
    };
    impl_->platformAdapter = createPlatformAdapter(window, callback, impl_.get());
}

AccessibilityContext::~AccessibilityContext() {
    if (impl_->platformAdapter) {
        destroyPlatformAdapter(impl_->platformAdapter);
    }
}

void AccessibilityContext::beginUpdate() {
    impl_->pendingNodes.clear();
}

void AccessibilityContext::addNode(AccessibleNodeBuilder&& builder) {
    auto node = std::make_unique<NodeData>();
    auto& impl = *builder.impl_;

    node->id = impl.id;
    node->role = impl.role;
    node->name = std::move(impl.name);
    node->description = std::move(impl.description);
    node->bounds = impl.bounds;
    node->focusable = impl.focusable;
    node->focused = impl.focused;
    node->disabled = impl.disabled;
    node->hidden = impl.hidden;
    node->expanded = impl.expanded;
    node->selected = impl.selected;
    node->checked = impl.checked;
    node->pressed = impl.pressed;
    node->required = impl.required;
    node->readOnly = impl.readOnly;
    node->value = std::move(impl.value);
    node->numericValue = impl.numericValue;
    node->minValue = impl.minValue;
    node->maxValue = impl.maxValue;
    node->step = impl.step;
    node->parent = impl.parent;
    node->children = std::move(impl.children);
    node->textValue = std::move(impl.textValue);
    node->placeholder = std::move(impl.placeholder);
    node->live = impl.live;
    node->atomic = impl.atomic;
    node->busy = impl.busy;
    node->onActivate = std::move(impl.onActivate);
    node->onFocus = std::move(impl.onFocus);
    node->onSetValue = std::move(impl.onSetValue);
    node->onSetTextValue = std::move(impl.onSetTextValue);
    node->onIncrement = std::move(impl.onIncrement);
    node->onDecrement = std::move(impl.onDecrement);
    node->onExpand = std::move(impl.onExpand);
    node->onCollapse = std::move(impl.onCollapse);
    node->onScrollIntoView = std::move(impl.onScrollIntoView);

    impl_->pendingNodes.push_back(std::move(node));
}

void AccessibilityContext::endUpdate() {
    // Rebuild committed tree
    impl_->nodes.clear();
    impl_->focusOrder.clear();

    // Collect all children IDs to determine root children
    std::vector<NodeId> rootChildren;

    for (auto& pending : impl_->pendingNodes) {
        NodeId id = pending->id;

        if (pending->focusable) {
            impl_->focusOrder.push_back(id);
        }

        // If no explicit parent, it's a root child
        if (!pending->parent.has_value()) {
            rootChildren.push_back(id);
        }

        impl_->nodes[id] = std::move(pending);
    }
    impl_->pendingNodes.clear();

    // Build AccessKit tree update
    // Note: Actual platform notification is done in platform-specific code
    // This is the common tree-building logic

    // Create root node
    accesskit_node* rootNode = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
    accesskit_node_set_children(rootNode, rootChildren.size(), rootChildren.data());

    // Build all nodes
    std::vector<accesskit_node_id> nodeIds;
    std::vector<accesskit_node*> nodePointers;

    nodeIds.push_back(kRootNodeId);
    nodePointers.push_back(rootNode);

    for (const auto& [id, nodeData] : impl_->nodes) {
        nodeIds.push_back(id);
        nodePointers.push_back(impl_->buildAccessKitNode(*nodeData));
    }

    // Create tree update
    accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(
        nodeIds.size(),
        impl_->focusedNodeId);

    for (size_t i = 0; i < nodeIds.size(); ++i) {
        accesskit_tree_update_push_node(update, nodeIds[i], nodePointers[i]);
    }

    // Set tree structure with root node ID
    // AccessKit requires tree to be set on every update (it handles deduplication internally)
    accesskit_tree_update_set_tree(update, accesskit_tree_new(kRootNodeId));

    // Debug output (first update only to avoid spam)
    static bool firstUpdate = true;
    if (firstUpdate) {
        fprintf(stderr, "[AccessKit] endUpdate: sending %zu nodes, focus=%llu, root has %zu children\n",
                nodeIds.size(), impl_->focusedNodeId, rootChildren.size());
        for (const auto& [id, nodeData] : impl_->nodes) {
            fprintf(stderr, "  Node %llu: role=%d name='%s' bounds=(%.0f,%.0f,%.0f,%.0f)\n",
                    id, static_cast<int>(nodeData->role), nodeData->name.c_str(),
                    nodeData->bounds.left, nodeData->bounds.top,
                    nodeData->bounds.width(), nodeData->bounds.height());
        }
        firstUpdate = false;
    }

    // Send update to platform adapter
    // Note: updatePlatformAdapter takes ownership of the update and handles freeing it
    if (impl_->platformAdapter) {
        updatePlatformAdapter(impl_->platformAdapter, update, true);  // Initial tree update
    } else {
        // No platform adapter, we need to free it ourselves
        accesskit_tree_update_free(update);
    }
}

// === Convenience methods ===

void AccessibilityContext::addButton(NodeId id, const std::string& label, const Rect& bounds,
                                      std::function<void()> onActivate) {
    AccessibleNodeBuilder builder(id, Role::Button);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true);

    if (onActivate) {
        builder.onActivate(std::move(onActivate));
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addCheckBox(NodeId id, const std::string& label, const Rect& bounds,
                                        bool checked, std::function<void(bool)> onToggle) {
    AccessibleNodeBuilder builder(id, Role::CheckBox);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true)
           .setChecked(checked);

    if (onToggle) {
        builder.onActivate([onToggle, checked]() {
            onToggle(!checked);
        });
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addRadioButton(NodeId id, const std::string& label, const Rect& bounds,
                                           bool selected, std::function<void()> onSelect) {
    AccessibleNodeBuilder builder(id, Role::RadioButton);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true)
           .setChecked(selected);

    if (onSelect) {
        builder.onActivate(std::move(onSelect));
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addSwitch(NodeId id, const std::string& label, const Rect& bounds,
                                      bool on, std::function<void(bool)> onToggle) {
    AccessibleNodeBuilder builder(id, Role::Switch);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true)
           .setChecked(on);

    if (onToggle) {
        builder.onActivate([onToggle, on]() {
            onToggle(!on);
        });
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addSlider(NodeId id, const std::string& label, const Rect& bounds,
                                      float value, float min, float max, float step,
                                      std::function<void(float)> onSetValue) {
    AccessibleNodeBuilder builder(id, Role::Slider);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true)
           .setNumericValue(value)
           .setValueRange(min, max, step);

    if (onSetValue) {
        builder.onSetValue(onSetValue);
        builder.onIncrement([onSetValue, value, max, step]() {
            float s = step > 0 ? step : (max - value) * 0.1f;
            onSetValue(std::min(value + s, max));
        });
        builder.onDecrement([onSetValue, value, min, step]() {
            float s = step > 0 ? step : (value - min) * 0.1f;
            onSetValue(std::max(value - s, min));
        });
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addTextInput(NodeId id, const std::string& label, const Rect& bounds,
                                         const std::string& value, const std::string& placeholder,
                                         std::function<void(const std::string&)> onSetText) {
    AccessibleNodeBuilder builder(id, Role::TextInput);
    builder.setName(label)
           .setBounds(bounds)
           .setFocusable(true)
           .setTextValue(value);

    if (!placeholder.empty()) {
        builder.setPlaceholder(placeholder);
    }

    if (onSetText) {
        builder.onSetTextValue(std::move(onSetText));
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addLabel(NodeId id, const std::string& text, const Rect& bounds) {
    AccessibleNodeBuilder builder(id, Role::Label);
    builder.setName(text)
           .setBounds(bounds);

    addNode(std::move(builder));
}

void AccessibilityContext::addImage(NodeId id, const std::string& altText, const Rect& bounds) {
    AccessibleNodeBuilder builder(id, Role::Image);
    builder.setName(altText)
           .setBounds(bounds);

    addNode(std::move(builder));
}

void AccessibilityContext::addGroup(NodeId id, const std::string& name, const Rect& bounds,
                                     const std::vector<NodeId>& children) {
    AccessibleNodeBuilder builder(id, Role::Group);
    builder.setName(name)
           .setBounds(bounds)
           .setChildren(children);

    addNode(std::move(builder));
}

void AccessibilityContext::addProgressBar(NodeId id, const std::string& label, const Rect& bounds,
                                           float value, float min, float max) {
    AccessibleNodeBuilder builder(id, Role::ProgressBar);
    builder.setName(label)
           .setBounds(bounds)
           .setNumericValue(value)
           .setValueRange(min, max);

    addNode(std::move(builder));
}

void AccessibilityContext::addLink(NodeId id, const std::string& text, const Rect& bounds,
                                    std::function<void()> onActivate) {
    AccessibleNodeBuilder builder(id, Role::Link);
    builder.setName(text)
           .setBounds(bounds)
           .setFocusable(true);

    if (onActivate) {
        builder.onActivate(std::move(onActivate));
    }

    addNode(std::move(builder));
}

void AccessibilityContext::addHeading(NodeId id, const std::string& text, const Rect& bounds, int level) {
    AccessibleNodeBuilder builder(id, Role::Heading);
    builder.setName(text)
           .setBounds(bounds);

    // Note: AccessKit supports heading levels via aria-level, would need to add support

    addNode(std::move(builder));
}

void AccessibilityContext::addList(NodeId id, const std::string& name, const Rect& bounds,
                                    const std::vector<NodeId>& items) {
    AccessibleNodeBuilder builder(id, Role::List);
    builder.setName(name)
           .setBounds(bounds)
           .setChildren(items);

    addNode(std::move(builder));
}

void AccessibilityContext::addListItem(NodeId id, const std::string& text, const Rect& bounds,
                                        int index, int count, bool selected) {
    AccessibleNodeBuilder builder(id, Role::ListItem);
    builder.setName(text)
           .setBounds(bounds)
           .setSelected(selected);

    // Note: Would need to add position-in-set and set-size support

    addNode(std::move(builder));
}

void AccessibilityContext::addMenu(NodeId id, const std::string& name, const Rect& bounds,
                                    const std::vector<NodeId>& items) {
    AccessibleNodeBuilder builder(id, Role::Menu);
    builder.setName(name)
           .setBounds(bounds)
           .setChildren(items);

    addNode(std::move(builder));
}

void AccessibilityContext::addMenuItem(NodeId id, const std::string& text, const Rect& bounds,
                                        std::function<void()> onActivate) {
    AccessibleNodeBuilder builder(id, Role::MenuItem);
    builder.setName(text)
           .setBounds(bounds)
           .setFocusable(true);

    if (onActivate) {
        builder.onActivate(std::move(onActivate));
    }

    addNode(std::move(builder));
}

// === Focus management ===

void AccessibilityContext::setFocus(NodeId id) {
    impl_->focusedNodeId = id;
}

void AccessibilityContext::notifyFocusChange() {
    // Send a minimal focus-only update (no nodes, just focus change)
    // This is much lighter than rebuilding the entire tree
    if (!impl_->platformAdapter) return;

    accesskit_tree_update* update = accesskit_tree_update_with_focus(impl_->focusedNodeId);
    fprintf(stderr, "[AccessKit] notifyFocusChange: focus=%llu\n", impl_->focusedNodeId);
    updatePlatformAdapter(impl_->platformAdapter, update, false);  // Focus-only update
}

NodeId AccessibilityContext::focusedNode() const {
    return impl_->focusedNodeId;
}

void AccessibilityContext::moveFocusNext() {
    if (impl_->focusOrder.empty()) return;

    auto it = std::find(impl_->focusOrder.begin(), impl_->focusOrder.end(),
                        impl_->focusedNodeId);

    if (it == impl_->focusOrder.end() || ++it == impl_->focusOrder.end()) {
        impl_->focusedNodeId = impl_->focusOrder.front();
    } else {
        impl_->focusedNodeId = *it;
    }
}

void AccessibilityContext::moveFocusPrevious() {
    if (impl_->focusOrder.empty()) return;

    auto it = std::find(impl_->focusOrder.begin(), impl_->focusOrder.end(),
                        impl_->focusedNodeId);

    if (it == impl_->focusOrder.end() || it == impl_->focusOrder.begin()) {
        impl_->focusedNodeId = impl_->focusOrder.back();
    } else {
        impl_->focusedNodeId = *--it;
    }
}

void AccessibilityContext::clearFocus() {
    impl_->focusedNodeId = kRootNodeId;
}

// === Hit testing ===

std::optional<NodeId> AccessibilityContext::nodeAtPoint(float x, float y) const {
    // Search in reverse order (front-to-back, assuming later nodes are on top)
    for (auto it = impl_->focusOrder.rbegin(); it != impl_->focusOrder.rend(); ++it) {
        auto nodeIt = impl_->nodes.find(*it);
        if (nodeIt != impl_->nodes.end() && nodeIt->second->bounds.contains(x, y)) {
            return *it;
        }
    }
    return std::nullopt;
}

// === Window state ===

void AccessibilityContext::setWindowFocused(bool focused) {
    impl_->windowFocused = focused;
}

// === Action handling ===

void AccessibilityContext::setActionCallback(AccessibilityActionCallback callback) {
    impl_->actionCallback = std::move(callback);
}

// === Announcements ===

void AccessibilityContext::announce(const std::string& message) {
    // Platform-specific implementation
    // Would create a live region node with the message
    (void)message;
}

void AccessibilityContext::announceUrgent(const std::string& message) {
    // Platform-specific implementation
    (void)message;
}

// === Programmatic Actions (for UI testing) ===

bool AccessibilityContext::performAction(const std::string& name, AccessibilityAction action) {
    // Find node by name
    for (const auto& [id, nodeData] : impl_->nodes) {
        if (nodeData->name == name) {
            return performAction(id, action);
        }
    }
    return false;
}

bool AccessibilityContext::performAction(const std::string& name, AccessibilityAction action, float value) {
    for (const auto& [id, nodeData] : impl_->nodes) {
        if (nodeData->name == name) {
            return performAction(id, action, value);
        }
    }
    return false;
}

bool AccessibilityContext::performAction(const std::string& name, AccessibilityAction action, const std::string& text) {
    for (const auto& [id, nodeData] : impl_->nodes) {
        if (nodeData->name == name) {
            return performAction(id, action, text);
        }
    }
    return false;
}

bool AccessibilityContext::performAction(NodeId id, AccessibilityAction action) {
    auto it = impl_->nodes.find(id);
    if (it == impl_->nodes.end()) return false;

    auto& node = *it->second;

    switch (action) {
        case AccessibilityAction::Activate:
            if (node.onActivate) {
                node.onActivate();
                return true;
            }
            break;
        case AccessibilityAction::Focus:
            if (node.onFocus) {
                node.onFocus();
            }
            impl_->focusedNodeId = id;
            return true;
        case AccessibilityAction::Increment:
            if (node.onIncrement) {
                node.onIncrement();
                return true;
            }
            break;
        case AccessibilityAction::Decrement:
            if (node.onDecrement) {
                node.onDecrement();
                return true;
            }
            break;
        case AccessibilityAction::Expand:
            if (node.onExpand) {
                node.onExpand();
                return true;
            }
            break;
        case AccessibilityAction::Collapse:
            if (node.onCollapse) {
                node.onCollapse();
                return true;
            }
            break;
        case AccessibilityAction::ScrollIntoView:
            if (node.onScrollIntoView) {
                node.onScrollIntoView();
                return true;
            }
            break;
        default:
            break;
    }

    // Notify custom callback even if no specific handler
    if (impl_->actionCallback) {
        impl_->actionCallback(id, action);
    }

    return false;
}

bool AccessibilityContext::performAction(NodeId id, AccessibilityAction action, float value) {
    auto it = impl_->nodes.find(id);
    if (it == impl_->nodes.end()) return false;

    auto& node = *it->second;

    if (action == AccessibilityAction::SetValue && node.onSetValue) {
        node.onSetValue(value);
        return true;
    }

    if (impl_->actionCallback) {
        impl_->actionCallback(id, action);
    }

    return false;
}

bool AccessibilityContext::performAction(NodeId id, AccessibilityAction action, const std::string& text) {
    auto it = impl_->nodes.find(id);
    if (it == impl_->nodes.end()) return false;

    auto& node = *it->second;

    if (action == AccessibilityAction::SetTextValue && node.onSetTextValue) {
        node.onSetTextValue(text);
        return true;
    }

    if (impl_->actionCallback) {
        impl_->actionCallback(id, action);
    }

    return false;
}

// === Node Enumeration (for UI testing) ===

std::vector<AccessibilityContext::NodeInfo> AccessibilityContext::listNodes() const {
    std::vector<NodeInfo> result;
    result.reserve(impl_->nodes.size());

    for (const auto& [id, nodeData] : impl_->nodes) {
        NodeInfo info;
        info.id = id;
        info.name = nodeData->name;
        info.role = roleToString(nodeData->role);
        info.bounds = nodeData->bounds;
        info.focusable = nodeData->focusable;
        info.focused = (id == impl_->focusedNodeId);
        info.disabled = nodeData->disabled;

        if (nodeData->numericValue) {
            info.numericValue = *nodeData->numericValue;
        }
        if (nodeData->minValue) {
            info.minValue = *nodeData->minValue;
        }
        if (nodeData->maxValue) {
            info.maxValue = *nodeData->maxValue;
        }
        if (nodeData->textValue) {
            info.textValue = *nodeData->textValue;
        }
        if (nodeData->checked) {
            info.checked = *nodeData->checked;
        }

        result.push_back(std::move(info));
    }

    return result;
}

std::optional<AccessibilityContext::NodeInfo> AccessibilityContext::findNodeByName(const std::string& name) const {
    for (const auto& [id, nodeData] : impl_->nodes) {
        if (nodeData->name == name) {
            NodeInfo info;
            info.id = id;
            info.name = nodeData->name;
            info.role = roleToString(nodeData->role);
            info.bounds = nodeData->bounds;
            info.focusable = nodeData->focusable;
            info.focused = (id == impl_->focusedNodeId);
            info.disabled = nodeData->disabled;

            if (nodeData->numericValue) info.numericValue = *nodeData->numericValue;
            if (nodeData->minValue) info.minValue = *nodeData->minValue;
            if (nodeData->maxValue) info.maxValue = *nodeData->maxValue;
            if (nodeData->textValue) info.textValue = *nodeData->textValue;
            if (nodeData->checked) info.checked = *nodeData->checked;

            return info;
        }
    }
    return std::nullopt;
}

std::optional<AccessibilityContext::NodeInfo> AccessibilityContext::findNodeById(NodeId id) const {
    auto it = impl_->nodes.find(id);
    if (it == impl_->nodes.end()) return std::nullopt;

    const auto& nodeData = it->second;
    NodeInfo info;
    info.id = id;
    info.name = nodeData->name;
    info.role = roleToString(nodeData->role);
    info.bounds = nodeData->bounds;
    info.focusable = nodeData->focusable;
    info.focused = (id == impl_->focusedNodeId);
    info.disabled = nodeData->disabled;

    if (nodeData->numericValue) info.numericValue = *nodeData->numericValue;
    if (nodeData->minValue) info.minValue = *nodeData->minValue;
    if (nodeData->maxValue) info.maxValue = *nodeData->maxValue;
    if (nodeData->textValue) info.textValue = *nodeData->textValue;
    if (nodeData->checked) info.checked = *nodeData->checked;

    return info;
}

// === Utility functions ===

const char* roleToString(Role role) {
    switch (role) {
        case Role::Unknown: return "Unknown";
        case Role::Window: return "Window";
        case Role::Dialog: return "Dialog";
        case Role::AlertDialog: return "AlertDialog";
        case Role::Group: return "Group";
        case Role::Panel: return "Panel";
        case Role::Button: return "Button";
        case Role::CheckBox: return "CheckBox";
        case Role::RadioButton: return "RadioButton";
        case Role::Switch: return "Switch";
        case Role::Slider: return "Slider";
        case Role::SpinButton: return "SpinButton";
        case Role::ComboBox: return "ComboBox";
        case Role::ListBox: return "ListBox";
        case Role::TextInput: return "TextInput";
        case Role::MultilineTextInput: return "MultilineTextInput";
        case Role::Label: return "Label";
        case Role::StaticText: return "StaticText";
        case Role::Image: return "Image";
        case Role::Link: return "Link";
        case Role::Heading: return "Heading";
        case Role::Paragraph: return "Paragraph";
        case Role::List: return "List";
        case Role::ListItem: return "ListItem";
        case Role::Tree: return "Tree";
        case Role::TreeItem: return "TreeItem";
        case Role::Grid: return "Grid";
        case Role::GridCell: return "GridCell";
        case Role::Row: return "Row";
        case Role::Column: return "Column";
        case Role::Menu: return "Menu";
        case Role::MenuBar: return "MenuBar";
        case Role::MenuItem: return "MenuItem";
        case Role::MenuItemCheckBox: return "MenuItemCheckBox";
        case Role::MenuItemRadio: return "MenuItemRadio";
        case Role::ProgressBar: return "ProgressBar";
        case Role::Meter: return "Meter";
        case Role::StatusBar: return "StatusBar";
        case Role::Tooltip: return "Tooltip";
        case Role::Alert: return "Alert";
        case Role::ScrollBar: return "ScrollBar";
        case Role::ScrollView: return "ScrollView";
        case Role::TabList: return "TabList";
        case Role::Tab: return "Tab";
        case Role::TabPanel: return "TabPanel";
        case Role::Canvas: return "Canvas";
        case Role::Figure: return "Figure";
        case Role::Banner: return "Banner";
        case Role::Complementary: return "Complementary";
        case Role::ContentInfo: return "ContentInfo";
        case Role::Form: return "Form";
        case Role::Main: return "Main";
        case Role::Navigation: return "Navigation";
        case Role::Region: return "Region";
        case Role::Search: return "Search";
        default: return "Unknown";
    }
}

const char* actionToString(AccessibilityAction action) {
    switch (action) {
        case AccessibilityAction::Activate: return "Activate";
        case AccessibilityAction::Focus: return "Focus";
        case AccessibilityAction::Blur: return "Blur";
        case AccessibilityAction::Increment: return "Increment";
        case AccessibilityAction::Decrement: return "Decrement";
        case AccessibilityAction::SetValue: return "SetValue";
        case AccessibilityAction::SetTextValue: return "SetTextValue";
        case AccessibilityAction::Expand: return "Expand";
        case AccessibilityAction::Collapse: return "Collapse";
        case AccessibilityAction::Select: return "Select";
        case AccessibilityAction::ScrollIntoView: return "ScrollIntoView";
        case AccessibilityAction::ShowContextMenu: return "ShowContextMenu";
        default: return "Unknown";
    }
}

// === Fallback stubs for unsupported platforms ===
// These are overridden by platform-specific implementations

#if !defined(__APPLE__) && !defined(_WIN32) && !defined(__linux__)

void* createPlatformAdapter(Window* window, PlatformActionCallback callback, void* callbackData) {
    (void)window;
    (void)callback;
    (void)callbackData;
    return nullptr;
}

void destroyPlatformAdapter(void* adapter) {
    (void)adapter;
}

void updatePlatformAdapter(void* adapter, accesskit_tree_update* update, bool isInitialTree) {
    (void)adapter;
    (void)update;
    (void)isInitialTree;
}

#endif // Fallback stubs

} // namespace mgfx

#endif // MGFX_HAS_ACCESSIBILITY
