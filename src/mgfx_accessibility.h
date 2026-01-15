#pragma once

// MGFX Accessibility Support
//
// Provides cross-platform accessibility via AccessKit, enabling screen reader
// and assistive technology support for MGFX applications.
//
// Enable with CMake option: -DMGFX_ENABLE_ACCESSIBILITY=ON
//
// Usage (C++):
//   // In render callback, declare accessible controls:
//   window->setSkiaRenderCallback([&](SkCanvas* canvas) {
//       auto* a11y = window->accessibilityContext();
//       if (a11y) {
//           a11y->beginUpdate();
//
//           // Draw button and declare its accessibility
//           ctx.fillRect(100, 100, 120, 40);
//           ctx.fillText("Click Me", 110, 125);
//           a11y->addButton(1, "Click Me", {100, 100, 120, 40}, []() {
//               printf("Button clicked!\n");
//           });
//
//           a11y->endUpdate();
//       }
//   });
//
// Usage (JavaScript):
//   const a11y = window.accessibility;
//   a11y.beginUpdate();
//   a11y.addButton(1, "Click Me", 100, 100, 120, 40, () => {
//       console.log("Button clicked!");
//   });
//   a11y.endUpdate();

#ifdef MGFX_HAS_ACCESSIBILITY

#include "mgfx_types.h"
#include "mgfx_rect.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mgfx {

// Forward declarations
class Window;

// Unique identifier for accessibility nodes
// Use stable IDs for controls that persist across frames
using NodeId = uint64_t;

// Reserved node ID for the root window node
constexpr NodeId kRootNodeId = 0;

// Accessibility roles (subset of AccessKit roles relevant for UI controls)
enum class Role {
    Unknown,

    // Windows and containers
    Window,
    Dialog,
    AlertDialog,
    Group,
    Panel,

    // Interactive controls
    Button,
    CheckBox,
    RadioButton,
    Switch,
    Slider,
    SpinButton,
    ComboBox,
    ListBox,
    TextInput,
    MultilineTextInput,

    // Static content
    Label,
    StaticText,
    Image,
    Link,
    Heading,
    Paragraph,

    // Lists and grids
    List,
    ListItem,
    Tree,
    TreeItem,
    Grid,
    GridCell,
    Row,
    Column,

    // Menus
    Menu,
    MenuBar,
    MenuItem,
    MenuItemCheckBox,
    MenuItemRadio,

    // Progress and status
    ProgressBar,
    Meter,
    StatusBar,
    Tooltip,
    Alert,

    // Scrolling
    ScrollBar,
    ScrollView,

    // Tabs
    TabList,
    Tab,
    TabPanel,

    // Canvas/custom
    Canvas,
    Figure,

    // Landmarks
    Banner,
    Complementary,
    ContentInfo,
    Form,
    Main,
    Navigation,
    Region,
    Search,
};

// Bounding rectangle in logical (window) coordinates
// Use the shared Rect type from mgfx_rect.h
// Note: Accessibility API uses x/y/width/height style bounds via Rect::xywh() constructor

// Live region behavior for dynamic content updates
enum class Live {
    Off,        // Don't announce changes
    Polite,     // Announce when user is idle
    Assertive,  // Interrupt to announce immediately
};

// Text direction
enum class TextDirection {
    LeftToRight,
    RightToLeft,
};

// Accessibility node builder for declaring UI elements
class MGFX_API AccessibleNodeBuilder {
public:
    AccessibleNodeBuilder(NodeId id, Role role);
    ~AccessibleNodeBuilder();

    // Non-copyable, movable
    AccessibleNodeBuilder(const AccessibleNodeBuilder&) = delete;
    AccessibleNodeBuilder& operator=(const AccessibleNodeBuilder&) = delete;
    AccessibleNodeBuilder(AccessibleNodeBuilder&&) noexcept;
    AccessibleNodeBuilder& operator=(AccessibleNodeBuilder&&) noexcept;

    // === Basic properties ===

    AccessibleNodeBuilder& setName(const std::string& name);
    AccessibleNodeBuilder& setDescription(const std::string& description);
    AccessibleNodeBuilder& setBounds(const Rect& bounds);
    AccessibleNodeBuilder& setBounds(float x, float y, float width, float height);

    // === State flags ===

    AccessibleNodeBuilder& setFocusable(bool focusable = true);
    AccessibleNodeBuilder& setFocused(bool focused = true);
    AccessibleNodeBuilder& setDisabled(bool disabled = true);
    AccessibleNodeBuilder& setHidden(bool hidden = true);
    AccessibleNodeBuilder& setExpanded(bool expanded);
    AccessibleNodeBuilder& setSelected(bool selected = true);
    AccessibleNodeBuilder& setChecked(bool checked);
    AccessibleNodeBuilder& setPressed(bool pressed);
    AccessibleNodeBuilder& setRequired(bool required = true);
    AccessibleNodeBuilder& setReadOnly(bool readOnly = true);

    // === Values ===

    AccessibleNodeBuilder& setValue(const std::string& value);
    AccessibleNodeBuilder& setNumericValue(float value);
    AccessibleNodeBuilder& setValueRange(float min, float max, float step = 0);

    // === Relationships ===

    AccessibleNodeBuilder& setParent(NodeId parentId);
    AccessibleNodeBuilder& addChild(NodeId childId);
    AccessibleNodeBuilder& setChildren(const std::vector<NodeId>& children);
    AccessibleNodeBuilder& setLabelledBy(NodeId labelId);
    AccessibleNodeBuilder& setDescribedBy(NodeId descriptionId);
    AccessibleNodeBuilder& setControls(NodeId controlledId);

    // === Text content ===

    AccessibleNodeBuilder& setTextValue(const std::string& text);
    AccessibleNodeBuilder& setTextSelection(size_t start, size_t end);
    AccessibleNodeBuilder& setPlaceholder(const std::string& placeholder);

    // === Live regions ===

    AccessibleNodeBuilder& setLive(Live live);
    AccessibleNodeBuilder& setAtomic(bool atomic = true);
    AccessibleNodeBuilder& setBusy(bool busy = true);

    // === Actions (callbacks for assistive technology requests) ===

    AccessibleNodeBuilder& onActivate(std::function<void()> callback);
    AccessibleNodeBuilder& onFocus(std::function<void()> callback);
    AccessibleNodeBuilder& onSetValue(std::function<void(float)> callback);
    AccessibleNodeBuilder& onSetTextValue(std::function<void(const std::string&)> callback);
    AccessibleNodeBuilder& onIncrement(std::function<void()> callback);
    AccessibleNodeBuilder& onDecrement(std::function<void()> callback);
    AccessibleNodeBuilder& onExpand(std::function<void()> callback);
    AccessibleNodeBuilder& onCollapse(std::function<void()> callback);
    AccessibleNodeBuilder& onScrollIntoView(std::function<void()> callback);

private:
    friend class AccessibilityContext;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Accessibility action types (for custom action handling)
enum class AccessibilityAction {
    Activate,       // Default action (click, press Enter)
    Focus,          // Request focus
    Blur,           // Release focus
    Increment,      // Increase value (slider, spinner)
    Decrement,      // Decrease value
    SetValue,       // Set numeric value
    SetTextValue,   // Set text content
    Expand,         // Expand collapsed item
    Collapse,       // Collapse expanded item
    Select,         // Select item
    ScrollIntoView, // Make visible
    ShowContextMenu,// Right-click menu
};

// Callback for accessibility action events
using AccessibilityActionCallback = std::function<void(NodeId id, AccessibilityAction action)>;

// Per-window accessibility context
// Manages the accessibility tree and communicates with platform APIs
class MGFX_API AccessibilityContext {
public:
    ~AccessibilityContext();

    // Non-copyable
    AccessibilityContext(const AccessibilityContext&) = delete;
    AccessibilityContext& operator=(const AccessibilityContext&) = delete;

    // === Tree update lifecycle ===

    // Begin a new frame's accessibility declarations
    // Call at the start of your render callback
    void beginUpdate();

    // Add a node to the tree using the builder pattern
    void addNode(AccessibleNodeBuilder&& builder);

    // Commit the accessibility tree to the platform
    // Call at the end of your render callback
    void endUpdate();

    // === Convenience methods for common controls ===

    // Add a button
    void addButton(NodeId id, const std::string& label, const Rect& bounds,
                   std::function<void()> onActivate = nullptr);

    // Add a checkbox
    void addCheckBox(NodeId id, const std::string& label, const Rect& bounds,
                     bool checked, std::function<void(bool)> onToggle = nullptr);

    // Add a radio button
    void addRadioButton(NodeId id, const std::string& label, const Rect& bounds,
                        bool selected, std::function<void()> onSelect = nullptr);

    // Add a toggle switch
    void addSwitch(NodeId id, const std::string& label, const Rect& bounds,
                   bool on, std::function<void(bool)> onToggle = nullptr);

    // Add a slider
    void addSlider(NodeId id, const std::string& label, const Rect& bounds,
                   float value, float min, float max, float step = 0,
                   std::function<void(float)> onSetValue = nullptr);

    // Add a text input field
    void addTextInput(NodeId id, const std::string& label, const Rect& bounds,
                      const std::string& value, const std::string& placeholder = "",
                      std::function<void(const std::string&)> onSetText = nullptr);

    // Add a static text label
    void addLabel(NodeId id, const std::string& text, const Rect& bounds);

    // Add an image
    void addImage(NodeId id, const std::string& altText, const Rect& bounds);

    // Add a group/container
    void addGroup(NodeId id, const std::string& name, const Rect& bounds,
                  const std::vector<NodeId>& children);

    // Add a progress bar
    void addProgressBar(NodeId id, const std::string& label, const Rect& bounds,
                        float value, float min = 0, float max = 100);

    // Add a link
    void addLink(NodeId id, const std::string& text, const Rect& bounds,
                 std::function<void()> onActivate = nullptr);

    // Add a heading
    void addHeading(NodeId id, const std::string& text, const Rect& bounds, int level = 1);

    // Add a list
    void addList(NodeId id, const std::string& name, const Rect& bounds,
                 const std::vector<NodeId>& items);

    // Add a list item
    void addListItem(NodeId id, const std::string& text, const Rect& bounds,
                     int index, int count, bool selected = false);

    // Add a menu
    void addMenu(NodeId id, const std::string& name, const Rect& bounds,
                 const std::vector<NodeId>& items);

    // Add a menu item
    void addMenuItem(NodeId id, const std::string& text, const Rect& bounds,
                     std::function<void()> onActivate = nullptr);

    // === Focus management ===

    // Set the currently focused node
    void setFocus(NodeId id);

    // Notify that focus has changed (sends minimal focus-only update to assistive tech)
    // Call this after setFocus() to notify VoiceOver/screen readers
    void notifyFocusChange();

    // Get the currently focused node
    NodeId focusedNode() const;

    // Move focus to the next focusable node
    void moveFocusNext();

    // Move focus to the previous focusable node
    void moveFocusPrevious();

    // Clear focus (no node focused)
    void clearFocus();

    // === Hit testing ===

    // Find the node at a given point (for mouse interaction)
    std::optional<NodeId> nodeAtPoint(float x, float y) const;

    // === Window state ===

    // Notify that the window gained or lost focus
    void setWindowFocused(bool focused);

    // === Action handling ===

    // Set callback for custom action handling
    void setActionCallback(AccessibilityActionCallback callback);

    // === Announcements ===

    // Announce a message to screen readers (polite)
    void announce(const std::string& message);

    // Announce a message immediately (assertive/interrupting)
    void announceUrgent(const std::string& message);

    // === Programmatic Actions (for UI testing) ===

    // Perform an action on a node by name
    // Returns true if the node was found and the action was performed
    bool performAction(const std::string& name, AccessibilityAction action);
    bool performAction(const std::string& name, AccessibilityAction action, float value);
    bool performAction(const std::string& name, AccessibilityAction action, const std::string& text);

    // Perform an action on a node by ID
    bool performAction(NodeId id, AccessibilityAction action);
    bool performAction(NodeId id, AccessibilityAction action, float value);
    bool performAction(NodeId id, AccessibilityAction action, const std::string& text);

    // === Node Enumeration (for UI testing) ===

    // Information about a node (for listing/debugging)
    struct NodeInfo {
        NodeId id = 0;
        std::string name;
        std::string role;
        Rect bounds;
        bool focusable = false;
        bool focused = false;
        bool disabled = false;
        std::optional<float> numericValue;
        std::optional<float> minValue;
        std::optional<float> maxValue;
        std::optional<std::string> textValue;
        std::optional<bool> checked;
    };

    // List all nodes in the accessibility tree
    std::vector<NodeInfo> listNodes() const;

    // Find node by name
    std::optional<NodeInfo> findNodeByName(const std::string& name) const;

    // Find node by ID
    std::optional<NodeInfo> findNodeById(NodeId id) const;

private:
    friend class Window;
    explicit AccessibilityContext(Window* window);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// === Utility functions ===

// Convert Role enum to string (for debugging)
MGFX_API const char* roleToString(Role role);

// Convert AccessibilityAction enum to string (for debugging)
MGFX_API const char* actionToString(AccessibilityAction action);

} // namespace mgfx

#endif // MGFX_HAS_ACCESSIBILITY
