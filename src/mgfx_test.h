#pragma once

// MGFX UI Test Automation
//
// Provides automated UI testing via AccessKit accessibility integration.
// Tests interact with UI elements using semantic actions (click, setValue)
// rather than synthetic mouse events, ensuring accessibility compliance.
//
// Enable with CMake option: -DMGFX_ENABLE_ACCESSIBILITY=ON
//
// Usage (C++):
//   auto* test = window->testContext();
//   test->click("submit-button");  // Click by name
//   test->setValue("volume-slider", 0.5f);
//   test->waitFrames(2);
//   auto result = test->compareScreenshot("baseline.jpg");
//
// Usage (JavaScript):
//   mgfx.test.click("submit-button");
//   mgfx.test.setValue("volume-slider", 0.5);
//   await mgfx.test.waitFrames(2);
//   const diff = mgfx.test.compareScreenshot("baseline.jpg");
//
// Usage (CLI):
//   ./widget_demo --test tests/widget_test.js
//   ./widget_demo --list-a11y  # List accessible nodes
//

#include "mgfx_types.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mgfx {

// Forward declarations
class Context;
class Window;
class AccessibilityContext;

// Unique identifier for accessibility nodes (same as in mgfx_accessibility.h)
using NodeId = uint64_t;

// Result of a test assertion
struct TestResult {
    bool passed = false;
    std::string message;
    std::string expected;
    std::string actual;

    explicit operator bool() const { return passed; }

    static TestResult pass(const std::string& msg = "") {
        return {true, msg, "", ""};
    }

    static TestResult fail(const std::string& msg,
                           const std::string& expected = "",
                           const std::string& actual = "") {
        return {false, msg, expected, actual};
    }
};

// Information about an accessible node (for listing/debugging)
struct NodeInfo {
    NodeId id = 0;
    std::string name;
    std::string role;  // "Button", "Slider", etc.
    float x = 0, y = 0, width = 0, height = 0;
    bool focusable = false;
    bool focused = false;
    bool disabled = false;

    // Value info (for sliders, inputs, etc.)
    std::optional<float> numericValue;
    std::optional<float> minValue;
    std::optional<float> maxValue;
    std::optional<std::string> textValue;
    std::optional<bool> checked;
};

// Screenshot comparison result
struct CompareResult {
    bool matched = false;
    float difference = 0.0f;  // 0.0 = identical, 1.0 = completely different
    int pixelsDifferent = 0;
    int totalPixels = 0;
    std::string error;  // Empty if comparison succeeded

    explicit operator bool() const { return matched; }
};

// Test context for automating UI interactions
// One TestContext per window, accessed via window->testContext()
class MGFX_API TestContext {
public:
    ~TestContext();

    // Non-copyable
    TestContext(const TestContext&) = delete;
    TestContext& operator=(const TestContext&) = delete;

    // === Node Discovery ===

    // List all accessible nodes in the window
    std::vector<NodeInfo> listNodes() const;

    // Find node by name (returns nullopt if not found)
    std::optional<NodeInfo> findNode(const std::string& name) const;

    // Find node by ID
    std::optional<NodeInfo> findNode(NodeId id) const;

    // Find node at point (hit test)
    std::optional<NodeInfo> nodeAtPoint(float x, float y) const;

    // === Actions ===

    // Activate a node (click button, follow link, etc.)
    // Returns true if action was performed
    bool click(const std::string& name);
    bool click(NodeId id);

    // Double-click (two rapid activations)
    bool doubleClick(const std::string& name);
    bool doubleClick(NodeId id);

    // Set focus to a node
    bool focus(const std::string& name);
    bool focus(NodeId id);

    // Set numeric value (for sliders, spinners)
    bool setValue(const std::string& name, float value);
    bool setValue(NodeId id, float value);

    // Set text value (for text inputs)
    bool setText(const std::string& name, const std::string& text);
    bool setText(NodeId id, const std::string& text);

    // Increment/decrement value
    bool increment(const std::string& name);
    bool increment(NodeId id);
    bool decrement(const std::string& name);
    bool decrement(NodeId id);

    // Toggle (for checkboxes, switches)
    bool toggle(const std::string& name);
    bool toggle(NodeId id);

    // Expand/collapse (for trees, accordions)
    bool expand(const std::string& name);
    bool expand(NodeId id);
    bool collapse(const std::string& name);
    bool collapse(NodeId id);

    // === Timing ===

    // Wait for N render frames to complete
    // Call from async context or use callback version
    void waitFrames(int count, std::function<void()> callback);

    // Get current frame count since test started
    int frameCount() const;

    // === Screenshots & Comparison ===

    // Capture screenshot to file
    void screenshot(const std::string& path, int quality = 90);

    // Compare screenshot against baseline
    // threshold: maximum allowed difference (0.0-1.0), default 0.01 (1%)
    CompareResult compareScreenshot(const std::string& baseline, float threshold = 0.01f);

    // Capture region screenshot
    void screenshotRegion(const std::string& path, float x, float y, float w, float h,
                          int quality = 90);

    // === Assertions ===

    // Assert node exists
    TestResult assertNodeExists(const std::string& name);

    // Assert node has specific value
    TestResult assertValue(const std::string& name, float expected, float tolerance = 0.001f);
    TestResult assertText(const std::string& name, const std::string& expected);
    TestResult assertChecked(const std::string& name, bool expected);

    // Assert node state
    TestResult assertFocused(const std::string& name);
    TestResult assertDisabled(const std::string& name, bool expected = true);

    // === Test Script Execution ===

    // Run a test script file (JavaScript)
    // Returns true if all tests passed
    bool runScript(const std::string& path);

    // Run inline test code
    bool runCode(const std::string& code);

    // Set callback for test completion
    using TestCompleteCallback = std::function<void(bool passed, int total, int failed)>;
    void setCompleteCallback(TestCompleteCallback callback);

private:
    friend class Window;
    explicit TestContext(Window* window);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// === CLI Integration ===

// Add test-related arguments to ArgParser
// Call this if your app supports automated testing
//
// Arguments added:
//   --test PATH         Run test script and exit
//   --list-a11y         List accessible nodes and exit
//   --a11y-tree         Show accessibility tree (hierarchical)
//   --test-output PATH  Write test results to file (JSON)
//
void addTestArgs(class ArgParser& args,
                 std::string* testScript,
                 bool* listA11y,
                 bool* showTree,
                 std::string* testOutput);

// Print accessible nodes to stdout (for --list-a11y)
// Format: A11Y:<id>|<role>|<name>|<x>,<y>,<w>,<h>|<value>
void printAccessibleNodes(Window* window);

// Print accessibility tree (hierarchical) to stdout
void printAccessibilityTree(Window* window);

// === Test Runner ===

// High-level test runner for running test suites
class MGFX_API TestRunner {
public:
    TestRunner(Context& ctx, Window* window);
    ~TestRunner();

    // Run all test files matching pattern (e.g., "tests/*.test.js")
    // Returns true if all tests passed
    bool runTests(const std::string& pattern);

    // Run a single test file
    bool runTestFile(const std::string& path);

    // Get test results summary
    struct Summary {
        int total = 0;
        int passed = 0;
        int failed = 0;
        int skipped = 0;
        std::vector<std::string> failures;
    };
    const Summary& summary() const;

    // Write results to JSON file
    void writeResults(const std::string& path) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
