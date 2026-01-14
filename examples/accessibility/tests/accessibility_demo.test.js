// accessibility_demo.test.js
// UI tests for the Accessibility Demo application
//
// Run with: ./build/release/accessibility_demo --test tests/accessibility_demo.test.js
//
// These tests demonstrate MGFX's accessibility-based UI testing framework.
// Tests interact with UI elements using semantic actions (click, setValue)
// rather than synthetic mouse events, ensuring accessibility compliance.

describe('Button Controls', () => {
    it('should click the Play button', async () => {
        // Find the button
        const button = mgfx.test.findNode('Play');
        expect(button).not.toBeNull();
        expect(button.role).toBe('Button');

        // Click it
        mgfx.test.click('Play');

        // Wait for UI update
        await mgfx.test.waitFrames(2);

        // Could assert state changes here if the demo tracked them
        console.log('Play button clicked successfully');
    });

    it('should click the Stop button', async () => {
        mgfx.test.click('Stop');
        await mgfx.test.waitFrames(2);
        console.log('Stop button clicked successfully');
    });

    it('should click the Reset button', async () => {
        mgfx.test.click('Reset');
        await mgfx.test.waitFrames(2);
        console.log('Reset button clicked successfully');
    });
});

describe('Slider Controls', () => {
    it('should list available nodes', () => {
        const nodes = mgfx.test.listNodes();
        console.log(`Found ${nodes.length} accessible nodes:`);
        nodes.forEach(n => {
            console.log(`  - ${n.role}: "${n.name}" at (${n.x}, ${n.y})`);
        });
        expect(nodes.length).toBeGreaterThan(0);
    });

    it('should find the Volume slider', () => {
        const slider = mgfx.test.findNode('Volume');
        expect(slider).not.toBeNull();
        expect(slider.role).toBe('Slider');
        console.log(`Volume slider: value=${slider.numericValue}, range=[${slider.minValue}, ${slider.maxValue}]`);
    });

    it('should set Volume slider value', async () => {
        // Set to 50%
        mgfx.test.setValue('Volume', 0.5);
        await mgfx.test.waitFrames(2);

        // Verify the value changed
        const slider = mgfx.test.findNode('Volume');
        expect(slider.numericValue).toBeCloseTo(0.5, 1);
        console.log('Volume set to 50%');
    });

    it('should increment the Volume slider', async () => {
        const before = mgfx.test.findNode('Volume').numericValue;

        mgfx.test.increment('Volume');
        await mgfx.test.waitFrames(1);

        const after = mgfx.test.findNode('Volume').numericValue;
        expect(after).toBeGreaterThan(before);
        console.log(`Volume incremented: ${before} -> ${after}`);
    });

    it('should decrement the Volume slider', async () => {
        const before = mgfx.test.findNode('Volume').numericValue;

        mgfx.test.decrement('Volume');
        await mgfx.test.waitFrames(1);

        const after = mgfx.test.findNode('Volume').numericValue;
        expect(after).toBeLessThan(before);
        console.log(`Volume decremented: ${before} -> ${after}`);
    });

    it('should set Pan slider to center', async () => {
        mgfx.test.setValue('Pan', 0.0);
        await mgfx.test.waitFrames(2);

        const slider = mgfx.test.findNode('Pan');
        expect(slider.numericValue).toBeCloseTo(0.0, 1);
        console.log('Pan centered');
    });
});

describe('Checkbox Controls', () => {
    it('should find the Mute checkbox', () => {
        const checkbox = mgfx.test.findNode('Mute');
        expect(checkbox).not.toBeNull();
        expect(checkbox.role).toBe('CheckBox');
        console.log(`Mute checkbox: checked=${checkbox.checked}`);
    });

    it('should toggle the Mute checkbox', async () => {
        const before = mgfx.test.findNode('Mute').checked;

        mgfx.test.toggle('Mute');
        await mgfx.test.waitFrames(2);

        const after = mgfx.test.findNode('Mute').checked;
        expect(after).toBe(!before);
        console.log(`Mute toggled: ${before} -> ${after}`);
    });

    it('should toggle the Loop checkbox', async () => {
        const before = mgfx.test.findNode('Loop').checked;

        mgfx.test.toggle('Loop');
        await mgfx.test.waitFrames(2);

        const after = mgfx.test.findNode('Loop').checked;
        expect(after).toBe(!before);
        console.log(`Loop toggled: ${before} -> ${after}`);
    });
});

describe('Focus Management', () => {
    it('should focus the Play button', async () => {
        mgfx.test.focus('Play');
        await mgfx.test.waitFrames(1);

        const button = mgfx.test.findNode('Play');
        expect(button.focused).toBe(true);
        console.log('Play button focused');
    });

    it('should focus the Volume slider', async () => {
        mgfx.test.focus('Volume');
        await mgfx.test.waitFrames(1);

        const slider = mgfx.test.findNode('Volume');
        expect(slider.focused).toBe(true);
        console.log('Volume slider focused');
    });
});

describe('Screenshots', () => {
    it('should capture a screenshot', async () => {
        // Wait for stable state
        await mgfx.test.waitFrames(5);

        // Capture screenshot
        mgfx.test.screenshot('/tmp/accessibility_test.jpg', 80);
        console.log('Screenshot captured to /tmp/accessibility_test.jpg');
    });
});

// Run all tests when this script is executed
(async () => {
    console.log('Starting Accessibility Demo UI Tests');
    console.log('====================================\n');

    const results = await mgfx.test.runTests();

    console.log('\n====================================');
    console.log(`Tests completed: ${results.passed}/${results.total} passed`);

    if (results.failed > 0) {
        console.log('\nFailed tests:');
        results.errors.forEach(e => {
            console.log(`  - ${e.test}: ${e.error}`);
        });
    }
})();
