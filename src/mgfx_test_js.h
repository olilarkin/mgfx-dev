#pragma once

// JavaScript bindings for MGFX UI Test Automation
//
// Provides mgfx.test namespace for automated UI testing from JavaScript:
//
//   // Click a button by name
//   mgfx.test.click("submit-button");
//
//   // Set slider value
//   mgfx.test.setValue("volume-slider", 0.75);
//
//   // Wait for frames and assert
//   await mgfx.test.waitFrames(2);
//   mgfx.test.assertValue("volume-slider", 0.75);
//
//   // List accessible nodes
//   const nodes = mgfx.test.listNodes();
//   nodes.forEach(n => console.log(n.name, n.role));

#if defined(MGFX_HAS_JS) && defined(MGFX_HAS_ACCESSIBILITY)

namespace mgfx {

class JsContext;
class TestContext;

// Register test automation bindings with a JavaScript context
// Creates the mgfx.test namespace with UI automation methods
void registerTestBindings(JsContext* jsContext, TestContext* testContext);

} // namespace mgfx

#endif // MGFX_HAS_JS && MGFX_HAS_ACCESSIBILITY
