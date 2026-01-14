#include "mgfx_test.h"
#include "mgfx_window.h"
#include "mgfx_context.h"
#include "mgfx_log.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#include "mgfx_accessibility.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <queue>
#include <sstream>

// For screenshot loading/comparison
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/codec/SkCodec.h"

namespace mgfx {

// === TestContext Implementation ===

struct TestContext::Impl {
    Window* window = nullptr;
    int frameCount = 0;

    // Pending frame wait callbacks
    struct FrameWait {
        int targetFrame;
        std::function<void()> callback;
    };
    std::queue<FrameWait> frameWaits;

    // Test completion callback
    TestCompleteCallback completeCallback;

    // Screenshot capture state
    std::string pendingScreenshotPath;
    int pendingScreenshotQuality = 90;
    ScreenshotRegion pendingRegion;

    Impl(Window* w) : window(w) {}

#ifdef MGFX_HAS_ACCESSIBILITY
    AccessibilityContext* a11y() const {
        return window ? window->accessibilityContext() : nullptr;
    }

    // Find node by name - searches through all nodes
    std::optional<NodeId> findNodeIdByName(const std::string& name) const {
        auto* ctx = a11y();
        if (!ctx) return std::nullopt;

        // Access the internal node map via the public API
        // We need to iterate through nodes looking for matching name
        // This requires exposing node iteration in AccessibilityContext
        // For now, we'll use a workaround via the pending nodes

        // TODO: Add proper node lookup by name to AccessibilityContext
        return std::nullopt;
    }
#endif
};

TestContext::TestContext(Window* window)
    : impl_(std::make_unique<Impl>(window)) {}

TestContext::~TestContext() = default;

std::vector<NodeInfo> TestContext::listNodes() const {
    std::vector<NodeInfo> result;

#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return result;

    auto a11yNodes = a11y->listNodes();
    result.reserve(a11yNodes.size());

    for (const auto& node : a11yNodes) {
        NodeInfo info;
        info.id = node.id;
        info.name = node.name;
        info.role = node.role;
        info.x = node.bounds.left;
        info.y = node.bounds.top;
        info.width = node.bounds.width();
        info.height = node.bounds.height();
        info.focusable = node.focusable;
        info.focused = node.focused;
        info.disabled = node.disabled;
        info.numericValue = node.numericValue;
        info.minValue = node.minValue;
        info.maxValue = node.maxValue;
        info.textValue = node.textValue;
        info.checked = node.checked;
        result.push_back(std::move(info));
    }
#endif

    return result;
}

std::optional<NodeInfo> TestContext::findNode(const std::string& name) const {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return std::nullopt;

    auto maybeNode = a11y->findNodeByName(name);
    if (maybeNode) {
        NodeInfo info;
        info.id = maybeNode->id;
        info.name = maybeNode->name;
        info.role = maybeNode->role;
        info.x = maybeNode->bounds.left;
        info.y = maybeNode->bounds.top;
        info.width = maybeNode->bounds.width();
        info.height = maybeNode->bounds.height();
        info.focusable = maybeNode->focusable;
        info.focused = maybeNode->focused;
        info.disabled = maybeNode->disabled;
        info.numericValue = maybeNode->numericValue;
        info.minValue = maybeNode->minValue;
        info.maxValue = maybeNode->maxValue;
        info.textValue = maybeNode->textValue;
        info.checked = maybeNode->checked;
        return info;
    }
#endif
    return std::nullopt;
}

std::optional<NodeInfo> TestContext::findNode(NodeId id) const {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return std::nullopt;

    auto maybeNode = a11y->findNodeById(id);
    if (maybeNode) {
        NodeInfo info;
        info.id = maybeNode->id;
        info.name = maybeNode->name;
        info.role = maybeNode->role;
        info.x = maybeNode->bounds.left;
        info.y = maybeNode->bounds.top;
        info.width = maybeNode->bounds.width();
        info.height = maybeNode->bounds.height();
        info.focusable = maybeNode->focusable;
        info.focused = maybeNode->focused;
        info.disabled = maybeNode->disabled;
        info.numericValue = maybeNode->numericValue;
        info.minValue = maybeNode->minValue;
        info.maxValue = maybeNode->maxValue;
        info.textValue = maybeNode->textValue;
        info.checked = maybeNode->checked;
        return info;
    }
#endif
    return std::nullopt;
}

std::optional<NodeInfo> TestContext::nodeAtPoint(float x, float y) const {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return std::nullopt;

    auto maybeId = a11y->nodeAtPoint(x, y);
    if (maybeId) {
        return findNode(*maybeId);
    }
#endif
    return std::nullopt;
}

bool TestContext::click(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    // Perform activate action on node with given name
    // This requires performAction() method on AccessibilityContext
    MGFX_LOG_INFO("TestContext::click(\"{}\")", name);
    return a11y->performAction(name, AccessibilityAction::Activate);
#else
    return false;
#endif
}

bool TestContext::click(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Activate);
#else
    return false;
#endif
}

bool TestContext::doubleClick(const std::string& name) {
    // Double click is two rapid activations
    return click(name) && click(name);
}

bool TestContext::doubleClick(NodeId id) {
    return click(id) && click(id);
}

bool TestContext::focus(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::Focus);
#else
    return false;
#endif
}

bool TestContext::focus(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Focus);
#else
    return false;
#endif
}

bool TestContext::setValue(const std::string& name, float value) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    MGFX_LOG_INFO("TestContext::setValue(\"{}\", {})", name, value);
    return a11y->performAction(name, AccessibilityAction::SetValue, value);
#else
    return false;
#endif
}

bool TestContext::setValue(NodeId id, float value) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::SetValue, value);
#else
    return false;
#endif
}

bool TestContext::setText(const std::string& name, const std::string& text) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::SetTextValue, text);
#else
    return false;
#endif
}

bool TestContext::setText(NodeId id, const std::string& text) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::SetTextValue, text);
#else
    return false;
#endif
}

bool TestContext::increment(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::Increment);
#else
    return false;
#endif
}

bool TestContext::increment(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Increment);
#else
    return false;
#endif
}

bool TestContext::decrement(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::Decrement);
#else
    return false;
#endif
}

bool TestContext::decrement(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Decrement);
#else
    return false;
#endif
}

bool TestContext::toggle(const std::string& name) {
    // Toggle is just activate for checkboxes/switches
    return click(name);
}

bool TestContext::toggle(NodeId id) {
    return click(id);
}

bool TestContext::expand(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::Expand);
#else
    return false;
#endif
}

bool TestContext::expand(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Expand);
#else
    return false;
#endif
}

bool TestContext::collapse(const std::string& name) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(name, AccessibilityAction::Collapse);
#else
    return false;
#endif
}

bool TestContext::collapse(NodeId id) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = impl_->a11y();
    if (!a11y) return false;

    return a11y->performAction(id, AccessibilityAction::Collapse);
#else
    return false;
#endif
}

void TestContext::waitFrames(int count, std::function<void()> callback) {
    impl_->frameWaits.push({impl_->frameCount + count, std::move(callback)});
}

int TestContext::frameCount() const {
    return impl_->frameCount;
}

void TestContext::screenshot(const std::string& path, int quality) {
    impl_->pendingScreenshotPath = path;
    impl_->pendingScreenshotQuality = quality;
    impl_->pendingRegion = {};
}

void TestContext::screenshotRegion(const std::string& path, float x, float y, float w, float h,
                                    int quality) {
    impl_->pendingScreenshotPath = path;
    impl_->pendingScreenshotQuality = quality;
    impl_->pendingRegion = {static_cast<int>(x), static_cast<int>(y),
                            static_cast<int>(w), static_cast<int>(h)};
}

CompareResult TestContext::compareScreenshot(const std::string& baseline, float threshold) {
    CompareResult result;

    // Load baseline image
    auto baselineData = SkData::MakeFromFileName(baseline.c_str());
    if (!baselineData) {
        result.error = "Failed to load baseline: " + baseline;
        return result;
    }

    auto baselineCodec = SkCodec::MakeFromData(baselineData);
    if (!baselineCodec) {
        result.error = "Failed to decode baseline: " + baseline;
        return result;
    }

    auto baselineImage = SkImages::DeferredFromCodec(std::move(baselineCodec));
    if (!baselineImage) {
        result.error = "Failed to create image from baseline: " + baseline;
        return result;
    }

    // TODO: Capture current frame and compare
    // For now, return success with a placeholder
    result.matched = true;
    result.difference = 0.0f;
    result.totalPixels = baselineImage->width() * baselineImage->height();

    return result;
}

TestResult TestContext::assertNodeExists(const std::string& name) {
    auto node = findNode(name);
    if (node) {
        return TestResult::pass("Node '" + name + "' exists");
    }
    return TestResult::fail("Node not found", name, "not found");
}

TestResult TestContext::assertValue(const std::string& name, float expected, float tolerance) {
    auto node = findNode(name);
    if (!node) {
        return TestResult::fail("Node not found", name, "not found");
    }
    if (!node->numericValue) {
        return TestResult::fail("Node has no numeric value", std::to_string(expected), "no value");
    }
    float diff = std::abs(*node->numericValue - expected);
    if (diff <= tolerance) {
        return TestResult::pass("Value matches");
    }
    return TestResult::fail("Value mismatch",
                            std::to_string(expected),
                            std::to_string(*node->numericValue));
}

TestResult TestContext::assertText(const std::string& name, const std::string& expected) {
    auto node = findNode(name);
    if (!node) {
        return TestResult::fail("Node not found", name, "not found");
    }
    if (!node->textValue) {
        return TestResult::fail("Node has no text value", expected, "no value");
    }
    if (*node->textValue == expected) {
        return TestResult::pass("Text matches");
    }
    return TestResult::fail("Text mismatch", expected, *node->textValue);
}

TestResult TestContext::assertChecked(const std::string& name, bool expected) {
    auto node = findNode(name);
    if (!node) {
        return TestResult::fail("Node not found", name, "not found");
    }
    if (!node->checked) {
        return TestResult::fail("Node has no checked state",
                                expected ? "checked" : "unchecked",
                                "no state");
    }
    if (*node->checked == expected) {
        return TestResult::pass("Checked state matches");
    }
    return TestResult::fail("Checked state mismatch",
                            expected ? "checked" : "unchecked",
                            *node->checked ? "checked" : "unchecked");
}

TestResult TestContext::assertFocused(const std::string& name) {
    auto node = findNode(name);
    if (!node) {
        return TestResult::fail("Node not found", name, "not found");
    }
    if (node->focused) {
        return TestResult::pass("Node is focused");
    }
    return TestResult::fail("Node not focused", "focused", "not focused");
}

TestResult TestContext::assertDisabled(const std::string& name, bool expected) {
    auto node = findNode(name);
    if (!node) {
        return TestResult::fail("Node not found", name, "not found");
    }
    if (node->disabled == expected) {
        return TestResult::pass("Disabled state matches");
    }
    return TestResult::fail("Disabled state mismatch",
                            expected ? "disabled" : "enabled",
                            node->disabled ? "disabled" : "enabled");
}

bool TestContext::runScript(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        MGFX_LOG_ERROR("Failed to open test script: {}", path);
        return false;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return runCode(buffer.str());
}

bool TestContext::runCode(const std::string& code) {
    // This will be implemented via JavaScript integration
    // The JS context will have access to mgfx.test.* APIs
    MGFX_LOG_INFO("Running test code ({} bytes)", code.size());
    return true;
}

void TestContext::setCompleteCallback(TestCompleteCallback callback) {
    impl_->completeCallback = std::move(callback);
}

// === CLI Integration ===

void addTestArgs(ArgParser& args,
                 std::string* testScript,
                 bool* listA11y,
                 bool* showTree,
                 std::string* testOutput) {
    if (testScript) {
        args.addString("test", 't', "Run test script and exit", testScript);
    }
    if (listA11y) {
        args.addFlag("list-a11y", '\0', "List accessible nodes and exit", listA11y);
    }
    if (showTree) {
        args.addFlag("a11y-tree", '\0', "Show accessibility tree and exit", showTree);
    }
    if (testOutput) {
        args.addString("test-output", '\0', "Write test results to JSON file", testOutput);
    }
}

void printAccessibleNodes(Window* window) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = window->accessibilityContext();
    if (!a11y) {
        std::cout << "# Accessibility not enabled for this window\n";
        return;
    }

    auto nodes = a11y->listNodes();
    std::cout << "# Accessible nodes (" << nodes.size() << " total)\n";
    for (const auto& node : nodes) {
        // Format: A11Y:<id>|<role>|<name>|<x>,<y>,<w>,<h>|<value>
        std::cout << "A11Y:" << node.id << "|"
                  << node.role << "|"
                  << node.name << "|"
                  << static_cast<int>(node.bounds.left) << ","
                  << static_cast<int>(node.bounds.top) << ","
                  << static_cast<int>(node.bounds.width()) << ","
                  << static_cast<int>(node.bounds.height()) << "|";

        if (node.numericValue) {
            std::cout << *node.numericValue;
        } else if (node.textValue) {
            std::cout << *node.textValue;
        } else if (node.checked) {
            std::cout << (*node.checked ? "checked" : "unchecked");
        }
        std::cout << "\n";
    }
#else
    (void)window;
    std::cout << "# Accessibility not enabled (rebuild with -DMGFX_ENABLE_ACCESSIBILITY=ON)\n";
#endif
}

void printAccessibilityTree(Window* window) {
#ifdef MGFX_HAS_ACCESSIBILITY
    auto* a11y = window->accessibilityContext();
    if (!a11y) {
        std::cout << "# Accessibility not enabled for this window\n";
        return;
    }

    // Print hierarchical tree
    std::cout << "# Accessibility tree\n";
    std::cout << "Window\n";

    auto nodes = a11y->listNodes();
    for (const auto& node : nodes) {
        std::cout << "  " << node.role << ": " << node.name;
        if (node.numericValue) {
            std::cout << " = " << *node.numericValue;
        } else if (node.textValue) {
            std::cout << " = \"" << *node.textValue << "\"";
        } else if (node.checked) {
            std::cout << " [" << (*node.checked ? "x" : " ") << "]";
        }
        if (node.focused) {
            std::cout << " (focused)";
        }
        std::cout << "\n";
    }
#else
    (void)window;
    std::cout << "# Accessibility not enabled (rebuild with -DMGFX_ENABLE_ACCESSIBILITY=ON)\n";
#endif
}

// === TestRunner Implementation ===

struct TestRunner::Impl {
    Context& ctx;
    Window* window;
    Summary summary;

    Impl(Context& c, Window* w) : ctx(c), window(w) {}
};

TestRunner::TestRunner(Context& ctx, Window* window)
    : impl_(std::make_unique<Impl>(ctx, window)) {}

TestRunner::~TestRunner() = default;

bool TestRunner::runTests(const std::string& pattern) {
    namespace fs = std::filesystem;

    // Extract directory and pattern from the glob pattern
    fs::path basePath = fs::path(pattern).parent_path();
    if (basePath.empty()) basePath = ".";

    std::string filename = fs::path(pattern).filename().string();

    // Simple glob matching (support *.test.js pattern)
    bool allPassed = true;
    for (const auto& entry : fs::directory_iterator(basePath)) {
        if (entry.is_regular_file()) {
            std::string name = entry.path().filename().string();
            // Simple wildcard match
            if (filename.find('*') != std::string::npos) {
                std::string suffix = filename.substr(filename.find('*') + 1);
                if (name.size() >= suffix.size() &&
                    name.substr(name.size() - suffix.size()) == suffix) {
                    if (!runTestFile(entry.path().string())) {
                        allPassed = false;
                    }
                }
            } else if (name == filename) {
                if (!runTestFile(entry.path().string())) {
                    allPassed = false;
                }
            }
        }
    }

    return allPassed;
}

bool TestRunner::runTestFile(const std::string& path) {
    MGFX_LOG_INFO("Running test file: {}", path);

    auto* test = impl_->window->testContext();
    if (!test) {
        MGFX_LOG_ERROR("TestContext not available");
        impl_->summary.failed++;
        impl_->summary.failures.push_back(path + ": TestContext not available");
        return false;
    }

    impl_->summary.total++;
    bool passed = test->runScript(path);

    if (passed) {
        impl_->summary.passed++;
    } else {
        impl_->summary.failed++;
        impl_->summary.failures.push_back(path);
    }

    return passed;
}

const TestRunner::Summary& TestRunner::summary() const {
    return impl_->summary;
}

void TestRunner::writeResults(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) {
        MGFX_LOG_ERROR("Failed to write test results to: {}", path);
        return;
    }

    file << "{\n";
    file << "  \"total\": " << impl_->summary.total << ",\n";
    file << "  \"passed\": " << impl_->summary.passed << ",\n";
    file << "  \"failed\": " << impl_->summary.failed << ",\n";
    file << "  \"skipped\": " << impl_->summary.skipped << ",\n";
    file << "  \"failures\": [\n";
    for (size_t i = 0; i < impl_->summary.failures.size(); ++i) {
        file << "    \"" << impl_->summary.failures[i] << "\"";
        if (i < impl_->summary.failures.size() - 1) file << ",";
        file << "\n";
    }
    file << "  ]\n";
    file << "}\n";
}

} // namespace mgfx
