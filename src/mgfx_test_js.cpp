// mgfx_test_js.cpp
// JavaScript bindings for MGFX UI Test Automation

#include "mgfx_test_js.h"

#if defined(MGFX_HAS_JS) && defined(MGFX_HAS_ACCESSIBILITY)

#include "mgfx_test.h"
#include "mgfx_js.h"

// CHOC provides the QuickJS wrapper
#include <choc/javascript/choc_javascript_QuickJS.h>

#include <string>
#include <vector>

namespace mgfx {

// The actual registration happens when the JsContext preamble is built.
// This file provides the JavaScript source that creates the mgfx.test namespace.
//
// The test API is exposed as:
//
//   mgfx.test.click(nameOrId)       - Activate a node
//   mgfx.test.setValue(name, value) - Set numeric value
//   mgfx.test.setText(name, text)   - Set text value
//   mgfx.test.increment(name)       - Increment value
//   mgfx.test.decrement(name)       - Decrement value
//   mgfx.test.toggle(name)          - Toggle checkbox/switch
//   mgfx.test.focus(name)           - Focus a node
//   mgfx.test.listNodes()           - Get all accessible nodes
//   mgfx.test.findNode(name)        - Find node by name
//   mgfx.test.assertValue(name, expected, tolerance) - Assert numeric value
//   mgfx.test.assertText(name, expected)  - Assert text value
//   mgfx.test.assertChecked(name, expected) - Assert checked state
//   mgfx.test.screenshot(path, quality) - Capture screenshot
//   mgfx.test.waitFrames(n)         - Wait for N frames (returns Promise)

void registerTestBindings(JsContext* jsContext, TestContext* testContext) {
    if (!jsContext || !testContext) return;

    // The test bindings will be registered through the JsContext's native function
    // registration mechanism. This function is called during JsContext initialization.
    //
    // Example usage in JavaScript:
    //
    // describe('Button Tests', () => {
    //     it('should click the play button', async () => {
    //         mgfx.test.click('play-button');
    //         await mgfx.test.waitFrames(2);
    //         mgfx.test.assertChecked('playing-indicator', true);
    //     });
    //
    //     it('should adjust volume slider', async () => {
    //         mgfx.test.setValue('volume-slider', 0.5);
    //         await mgfx.test.waitFrames(1);
    //         mgfx.test.assertValue('volume-slider', 0.5, 0.01);
    //     });
    // });
    //
    // The actual native function bindings are:
    //
    // _test_click(name)          -> testContext->click(name)
    // _test_setValue(name, val)  -> testContext->setValue(name, val)
    // _test_setText(name, text)  -> testContext->setText(name, text)
    // _test_increment(name)      -> testContext->increment(name)
    // _test_decrement(name)      -> testContext->decrement(name)
    // _test_toggle(name)         -> testContext->toggle(name)
    // _test_focus(name)          -> testContext->focus(name)
    // _test_listNodes()          -> testContext->listNodes()
    // _test_screenshot(path, q)  -> testContext->screenshot(path, q)
    // _test_assertValue(...)     -> testContext->assertValue(...)
    // etc.

    // Note: The actual registration is done in JsContext::Impl when test bindings
    // are enabled. This function provides the preamble JavaScript code.
}

// JavaScript preamble code for the test namespace
// This is appended to the JsContext preamble when accessibility is enabled
const char* getTestJsPreamble() {
    return R"JS(
// MGFX Test Automation API
// Provides semantic UI testing via accessibility tree

(function() {
    const mgfx = globalThis.mgfx || (globalThis.mgfx = {});

    mgfx.test = {
        // === Node Actions ===

        click: function(nameOrId) {
            if (typeof nameOrId === 'number') {
                return _test_click_id(nameOrId);
            }
            return _test_click(nameOrId);
        },

        doubleClick: function(nameOrId) {
            if (typeof nameOrId === 'number') {
                return _test_doubleClick_id(nameOrId);
            }
            return _test_doubleClick(nameOrId);
        },

        setValue: function(name, value) {
            return _test_setValue(name, value);
        },

        setText: function(name, text) {
            return _test_setText(name, text);
        },

        increment: function(name) {
            return _test_increment(name);
        },

        decrement: function(name) {
            return _test_decrement(name);
        },

        toggle: function(name) {
            return _test_toggle(name);
        },

        focus: function(name) {
            return _test_focus(name);
        },

        expand: function(name) {
            return _test_expand(name);
        },

        collapse: function(name) {
            return _test_collapse(name);
        },

        // === Node Discovery ===

        listNodes: function() {
            return _test_listNodes();
        },

        findNode: function(name) {
            return _test_findNode(name);
        },

        nodeAtPoint: function(x, y) {
            return _test_nodeAtPoint(x, y);
        },

        // === Timing ===

        waitFrames: function(count) {
            return new Promise((resolve) => {
                _test_waitFrames(count, resolve);
            });
        },

        frameCount: function() {
            return _test_frameCount();
        },

        // === Screenshots ===

        screenshot: function(path, quality = 90) {
            return _test_screenshot(path, quality);
        },

        screenshotRegion: function(path, x, y, w, h, quality = 90) {
            return _test_screenshotRegion(path, x, y, w, h, quality);
        },

        compareScreenshot: function(baseline, threshold = 0.01) {
            return _test_compareScreenshot(baseline, threshold);
        },

        // === Assertions ===

        assertNodeExists: function(name) {
            const result = _test_assertNodeExists(name);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message}`);
            }
            return result;
        },

        assertValue: function(name, expected, tolerance = 0.001) {
            const result = _test_assertValue(name, expected, tolerance);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message} (expected: ${result.expected}, actual: ${result.actual})`);
            }
            return result;
        },

        assertText: function(name, expected) {
            const result = _test_assertText(name, expected);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message} (expected: ${result.expected}, actual: ${result.actual})`);
            }
            return result;
        },

        assertChecked: function(name, expected) {
            const result = _test_assertChecked(name, expected);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message}`);
            }
            return result;
        },

        assertFocused: function(name) {
            const result = _test_assertFocused(name);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message}`);
            }
            return result;
        },

        assertDisabled: function(name, expected = true) {
            const result = _test_assertDisabled(name, expected);
            if (!result.passed) {
                throw new Error(`Assertion failed: ${result.message}`);
            }
            return result;
        }
    };

    // === Simple Test Framework ===

    let _tests = [];
    let _currentSuite = null;
    let _results = { total: 0, passed: 0, failed: 0, errors: [] };

    globalThis.describe = function(name, fn) {
        const prevSuite = _currentSuite;
        _currentSuite = name;
        try {
            fn();
        } finally {
            _currentSuite = prevSuite;
        }
    };

    globalThis.it = function(name, fn) {
        const fullName = _currentSuite ? `${_currentSuite} > ${name}` : name;
        _tests.push({ name: fullName, fn });
    };

    globalThis.test = globalThis.it;

    globalThis.expect = function(actual) {
        return {
            toBe: function(expected) {
                if (actual !== expected) {
                    throw new Error(`Expected ${expected} but got ${actual}`);
                }
            },
            toEqual: function(expected) {
                if (JSON.stringify(actual) !== JSON.stringify(expected)) {
                    throw new Error(`Expected ${JSON.stringify(expected)} but got ${JSON.stringify(actual)}`);
                }
            },
            toBeTruthy: function() {
                if (!actual) {
                    throw new Error(`Expected truthy value but got ${actual}`);
                }
            },
            toBeFalsy: function() {
                if (actual) {
                    throw new Error(`Expected falsy value but got ${actual}`);
                }
            },
            toBeGreaterThan: function(expected) {
                if (!(actual > expected)) {
                    throw new Error(`Expected ${actual} > ${expected}`);
                }
            },
            toBeLessThan: function(expected) {
                if (!(actual < expected)) {
                    throw new Error(`Expected ${actual} < ${expected}`);
                }
            },
            toBeCloseTo: function(expected, precision = 2) {
                const pow = Math.pow(10, precision);
                if (Math.round(actual * pow) !== Math.round(expected * pow)) {
                    throw new Error(`Expected ${actual} to be close to ${expected}`);
                }
            },
            toBeNull: function() {
                if (actual !== null) {
                    throw new Error(`Expected null but got ${actual}`);
                }
            },
            toBeUndefined: function() {
                if (actual !== undefined) {
                    throw new Error(`Expected undefined but got ${actual}`);
                }
            },
            not: {
                toBe: function(expected) {
                    if (actual === expected) {
                        throw new Error(`Expected ${actual} not to be ${expected}`);
                    }
                },
                toBeNull: function() {
                    if (actual === null) {
                        throw new Error(`Expected non-null value`);
                    }
                },
                toBeUndefined: function() {
                    if (actual === undefined) {
                        throw new Error(`Expected defined value`);
                    }
                }
            }
        };
    };

    // Run all registered tests
    mgfx.test.runTests = async function() {
        _results = { total: 0, passed: 0, failed: 0, errors: [] };

        for (const test of _tests) {
            _results.total++;
            try {
                const result = test.fn();
                if (result instanceof Promise) {
                    await result;
                }
                _results.passed++;
                console.log(`✓ ${test.name}`);
            } catch (err) {
                _results.failed++;
                _results.errors.push({ test: test.name, error: err.message });
                console.error(`✗ ${test.name}: ${err.message}`);
            }
        }

        console.log(`\nResults: ${_results.passed}/${_results.total} passed`);
        if (_results.failed > 0) {
            console.log(`${_results.failed} test(s) failed`);
        }

        return _results;
    };

    mgfx.test.getResults = function() {
        return _results;
    };
})();
)JS";
}

} // namespace mgfx

#endif // MGFX_HAS_JS && MGFX_HAS_ACCESSIBILITY
