// Accessibility Demo
//
// Demonstrates MGFX accessibility support using AccessKit.
// This example creates a simple UI with accessible controls that work
// with screen readers like VoiceOver (macOS), Narrator (Windows), and Orca (Linux).
//
// Build with: cmake -B build -DMGFX_ENABLE_ACCESSIBILITY=ON
// Run with: ./build/accessibility_demo

#include "accessibility_demo.h"

int main(int argc, char* argv[]) {
    AccessibilityDemo demo;
    return demo.run(argc, argv);
}
