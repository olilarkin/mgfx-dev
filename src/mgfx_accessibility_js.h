#pragma once

// JavaScript bindings for MGFX Accessibility
//
// This header declares the functions needed to expose the accessibility API
// to JavaScript via QuickJS/CHOC.
//
// These bindings are automatically registered when both MGFX_HAS_JS and
// MGFX_HAS_ACCESSIBILITY are defined.

#if defined(MGFX_HAS_JS) && defined(MGFX_HAS_ACCESSIBILITY)

namespace mgfx {

class JsContext;
class AccessibilityContext;

// Register accessibility API on the JavaScript global object
// Called automatically by JsContext when accessibility is enabled
void registerAccessibilityBindings(JsContext* jsContext, AccessibilityContext* a11yContext);

} // namespace mgfx

#endif // MGFX_HAS_JS && MGFX_HAS_ACCESSIBILITY
