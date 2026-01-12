// Liquid Glass Widgets Demo
// A collection of iOS-style "liquid glass" widgets with frosted glass effects
// Demonstrates: SkSL shaders, custom widget rendering, interactive controls

// Get canvas dimensions
const WIDTH = ctx.canvas.width;
const HEIGHT = ctx.canvas.height;

// ─────────────────────────────────────────────────────────────────────────────
// Animated Background Shader
// ─────────────────────────────────────────────────────────────────────────────

const backgroundShaderSource = `
uniform float2 iResolution;
uniform float iTime;

// Simplex noise helper (LYGIA style for SkSL compatibility)
float3 mod289(const in float3 x) { return x - floor(x * (1. / 289.)) * 289.; }
float2 mod289(const in float2 x) { return x - floor(x * (1. / 289.)) * 289.; }
float3 permute(const in float3 x) { return mod289(((x * 34.0) + 1.0) * x); }

float snoise(const in float2 v) {
    const vec4 C = vec4(0.211324865405187, 0.366025403784439,
                        -0.577350269189626, 0.024390243902439);
    vec2 i  = floor(v + dot(v, C.yy));
    vec2 x0 = v - i + dot(i, C.xx);
    vec2 i1 = (x0.x > x0.y) ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    vec4 x12 = x0.xyxy + C.xxzz;
    x12.xy -= i1;
    i = mod289(i);
    vec3 p = permute(permute(i.y + vec3(0.0, i1.y, 1.0)) + i.x + vec3(0.0, i1.x, 1.0));
    vec3 m = max(0.5 - vec3(dot(x0,x0), dot(x12.xy,x12.xy), dot(x12.zw,x12.zw)), 0.0);
    m = m*m; m = m*m;
    vec3 x = 2.0 * fract(p * C.www) - 1.0;
    vec3 h = abs(x) - 0.5;
    vec3 ox = floor(x + 0.5);
    vec3 a0 = x - ox;
    m *= 1.79284291400159 - 0.85373472095314 * (a0*a0 + h*h);
    vec3 g;
    g.x = a0.x * x0.x + h.x * x0.y;
    g.yz = a0.yz * x12.xz + h.yz * x12.yw;
    return 130.0 * dot(m, g);
}

float fbm(float2 p) {
    float f = 0.0;
    float w = 0.5;
    for (int i = 0; i < 4; i++) {
        f += w * snoise(p);
        p *= 2.0;
        w *= 0.5;
    }
    return f;
}

vec4 main(vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution;
    vec2 p = uv * 2.5;

    float t = iTime * 0.4;

    // Flowing noise layers - more movement
    float n1 = fbm(p + vec2(t * 0.8, t * 0.5));
    float n2 = fbm(p * 1.8 + vec2(-t * 0.6, t * 0.4) + n1 * 0.6);
    float n3 = fbm(p * 0.6 + vec2(t * 0.5, -t * 0.7) + n2 * 0.4);

    // Color palette - richer blues and purples with more contrast
    vec3 col1 = vec3(0.03, 0.05, 0.12);   // Deep dark blue
    vec3 col2 = vec3(0.15, 0.08, 0.28);   // Rich purple
    vec3 col3 = vec3(0.05, 0.12, 0.25);   // Navy
    vec3 col4 = vec3(0.25, 0.15, 0.35);   // Bright purple accent

    // Blend colors based on noise - more contrast
    vec3 color = col1;
    color = mix(color, col2, smoothstep(-0.4, 0.4, n1));
    color = mix(color, col3, smoothstep(-0.3, 0.5, n2) * 0.7);
    color = mix(color, col4, smoothstep(-0.1, 0.6, n3) * 0.5);

    // Add flowing bright spots
    float spots = smoothstep(0.3, 0.7, n1 * n2 * 2.5);
    color += vec3(0.2, 0.15, 0.35) * spots * 0.6;

    // Subtle wave patterns
    float wave = sin(uv.x * 8.0 + t * 2.0 + n1 * 3.0) * 0.5 + 0.5;
    wave *= sin(uv.y * 6.0 - t * 1.5 + n2 * 2.0) * 0.5 + 0.5;
    color += vec3(0.08, 0.06, 0.15) * wave * 0.3;

    // Vignette
    vec2 vc = uv - 0.5;
    float vignette = 1.0 - dot(vc, vc) * 0.9;
    color *= vignette;

    // Subtle grain
    float grain = fract(sin(dot(fragCoord, vec2(12.9898, 78.233)) + iTime) * 43758.5453);
    color += (grain - 0.5) * 0.012;

    return vec4(color, 1.0);
}
`;

// ─────────────────────────────────────────────────────────────────────────────
// Liquid Glass Shader (SkSL) - Simplified version without child shader
// ─────────────────────────────────────────────────────────────────────────────

const liquidGlassShaderSource = `
uniform float2 iResolution;
uniform float2 iBounds;      // x, y position of widget
uniform float2 iSize;        // width, height of widget
uniform float iRadius;       // corner radius
uniform float iOpacity;      // glass opacity (0-1)
uniform float4 iTint;        // tint color (RGBA 0-1)
uniform float iHighlight;    // highlight intensity (0-1)
uniform float iDepth;        // 3D depth effect (0-1)
uniform float iTime;         // animation time

// Signed distance function for rounded rectangle
float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

vec4 main(vec2 fragCoord) {
    // Transform to widget-local coordinates
    vec2 localPos = fragCoord - iBounds;
    vec2 center = iSize * 0.5;
    vec2 p = localPos - center;

    // Calculate distance from rounded rect edge
    float d = sdRoundedBox(p, center, iRadius);

    // Outside the widget - fully transparent (with soft falloff)
    if (d > 2.0) {
        return vec4(0.0);
    }

    // Base frosted glass color
    vec3 baseColor = mix(vec3(0.2, 0.22, 0.28), iTint.rgb, iTint.a * 0.5);

    // Add frosted glass effect
    float frost = 0.3 + iOpacity * 0.3;
    vec3 tinted = mix(baseColor, vec3(0.9, 0.92, 0.95), frost);

    // Edge highlight (rim lighting) - softer gradient
    float edge = smoothstep(1.0, -iRadius * 0.4, d);
    float rimLight = (1.0 - edge) * iHighlight * 0.25;

    // Top highlight gradient (3D depth)
    float topGrad = (1.0 - localPos.y / iSize.y) * iDepth * 0.1;

    // Bottom shadow gradient
    float bottomGrad = (localPos.y / iSize.y) * iDepth * 0.06;

    // Combine lighting
    vec3 finalColor = tinted + rimLight + topGrad - bottomGrad;

    // Subtle inner glow - softer
    float innerGlow = smoothstep(-1.0, -iRadius * 0.4, d) * 0.03;
    finalColor += vec3(innerGlow);

    // Anti-aliased edge - wider smoothstep for softer AA
    float alpha = smoothstep(1.5, -1.5, d) * (0.72 + iOpacity * 0.2);

    return vec4(finalColor, alpha);
}
`;

// ─────────────────────────────────────────────────────────────────────────────
// Glass Highlight Shader (for interactive elements)
// ─────────────────────────────────────────────────────────────────────────────

const glassHighlightShaderSource = `
uniform float2 iResolution;
uniform float2 iBounds;
uniform float2 iSize;
uniform float iRadius;
uniform float4 iColor;       // base color
uniform float iGlow;         // glow intensity
uniform float iPressed;      // pressed state (0-1)

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

vec4 main(vec2 fragCoord) {
    vec2 localPos = fragCoord - iBounds;
    vec2 center = iSize * 0.5;
    vec2 p = localPos - center;

    float d = sdRoundedBox(p, center, iRadius);

    if (d > 3.0) return vec4(0.0);

    // Base color with smooth gradient
    float gradY = localPos.y / iSize.y;
    vec3 color = iColor.rgb;
    color = mix(color * 1.25, color * 0.75, smoothstep(0.0, 1.0, gradY));

    // Pressed state darkens
    color = mix(color, color * 0.65, iPressed);

    // Soft edge glow
    float edgeGlow = exp(-abs(d) * 0.4) * iGlow;
    color += iColor.rgb * edgeGlow * 0.4;

    // Inner highlight at top - softer
    float topHighlight = smoothstep(0.8, 0.0, gradY) * 0.15 * (1.0 - iPressed);
    color += vec3(topHighlight);

    // Wider smoothstep for softer AA
    float alpha = smoothstep(2.0, -1.5, d) * iColor.a;

    return vec4(color, alpha);
}
`;

// ─────────────────────────────────────────────────────────────────────────────
// Knob Arc Shader
// ─────────────────────────────────────────────────────────────────────────────

const knobArcShaderSource = `
uniform float2 iResolution;
uniform float2 iCenter;
uniform float iRadius;
uniform float iTrackWidth;
uniform float iValue;        // 0-1 value
uniform float4 iTrackColor;
uniform float4 iValueColor;
uniform float iGlow;

const float PI = 3.14159265359;
const float START_ANGLE = PI * 0.75;   // 225 degrees (7 o'clock)
const float END_ANGLE = PI * 2.25;     // 405 degrees (5 o'clock)

vec4 main(vec2 fragCoord) {
    vec2 p = fragCoord - iCenter;
    float dist = length(p);
    float angle = atan(-p.y, p.x) + PI;  // Negate Y for screen coords (Y down)

    // Adjust angle to match our arc
    if (angle < START_ANGLE - PI) angle += 2.0 * PI;

    // Distance from arc centerline
    float arcDist = abs(dist - iRadius);
    float halfWidth = iTrackWidth * 0.5;

    // Soft outer boundary
    if (arcDist > halfWidth + 3.0) return vec4(0.0);

    // Soft arc ends (angle boundaries)
    float startFade = smoothstep(START_ANGLE - 0.03, START_ANGLE + 0.03, angle);
    float endFade = smoothstep(END_ANGLE + 0.03, END_ANGLE - 0.03, angle);
    float arcMask = startFade * endFade;
    if (arcMask < 0.01) return vec4(0.0);

    // Calculate value angle with soft transition
    float valueAngle = START_ANGLE + iValue * (END_ANGLE - START_ANGLE);
    float valueFade = smoothstep(valueAngle + 0.02, valueAngle - 0.02, angle);

    // Blend between track and value colors
    vec4 color = mix(iTrackColor, iValueColor, valueFade);

    // Soft radial edges - wider smoothstep for better AA
    float edgeAlpha = smoothstep(halfWidth + 2.0, halfWidth - 1.5, arcDist);

    // Glow effect for value portion
    float glow = valueFade * exp(-arcDist * 0.25) * iGlow * 0.25;

    return vec4(color.rgb + glow, color.a * edgeAlpha * arcMask);
}
`;

// ─────────────────────────────────────────────────────────────────────────────
// Shader Compilation
// ─────────────────────────────────────────────────────────────────────────────

let backgroundShader = null;
let liquidGlassShader = null;
let glassHighlightShader = null;
let knobArcShader = null;

try {
    backgroundShader = new RuntimeShader(backgroundShaderSource);
    console.log('Background shader compiled');
} catch (e) {
    console.error('Background shader failed:', e.message);
}

try {
    liquidGlassShader = new RuntimeShader(liquidGlassShaderSource);
    console.log('Liquid glass shader compiled');
} catch (e) {
    console.error('Liquid glass shader failed:', e.message);
}

try {
    glassHighlightShader = new RuntimeShader(glassHighlightShaderSource);
    console.log('Glass highlight shader compiled');
} catch (e) {
    console.error('Glass highlight shader failed:', e.message);
}

try {
    knobArcShader = new RuntimeShader(knobArcShaderSource);
    console.log('Knob arc shader compiled');
} catch (e) {
    console.error('Knob arc shader failed:', e.message);
}

// ─────────────────────────────────────────────────────────────────────────────
// Color Utilities
// ─────────────────────────────────────────────────────────────────────────────

function hexToRGBA(hex, alpha = 1.0) {
    const r = ((hex >> 16) & 0xFF) / 255;
    const g = ((hex >> 8) & 0xFF) / 255;
    const b = (hex & 0xFF) / 255;
    return [r, g, b, alpha];
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassWidget Base Class
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassWidget {
    constructor(x, y, w, h) {
        this.x = x;
        this.y = y;
        this.width = w;
        this.height = h;
        this.value = 0.5;
        this.radius = Math.min(w, h) * 0.2;
        this.opacity = 0.6;
        this.tint = [0.6, 0.7, 0.9, 0.3];  // Light blue tint
        this.accentColor = 0x4A90D9;       // Blue accent
        this.isHovered = false;
        this.isPressed = false;
        this.isDragging = false;
        this.onValueChange = null;
        this.label = '';
        this.showValue = true;
    }

    contains(mx, my) {
        return mx >= this.x && mx < this.x + this.width &&
               my >= this.y && my < this.y + this.height;
    }

    setValue(v) {
        const oldValue = this.value;
        this.value = Math.max(0, Math.min(1, v));
        if (this.value !== oldValue && this.onValueChange) {
            this.onValueChange(this.value, this);
        }
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            this.isDragging = true;
            return true;
        }
        return false;
    }

    onMouseUp(mx, my) {
        this.isPressed = false;
        this.isDragging = false;
    }

    onMouseMove(mx, my) {
        this.isHovered = this.contains(mx, my);
    }

    draw(time) {
        // Override in subclasses
    }

    drawGlassBackground(time) {
        if (!liquidGlassShader || !liquidGlassShader.isValid) return;

        liquidGlassShader.setUniform('iResolution', WIDTH, HEIGHT);
        liquidGlassShader.setUniform('iBounds', this.x, this.y);
        liquidGlassShader.setUniform('iSize', this.width, this.height);
        liquidGlassShader.setUniform('iRadius', this.radius);
        liquidGlassShader.setUniform('iOpacity', this.opacity);
        liquidGlassShader.setUniform('iTint', ...this.tint);
        liquidGlassShader.setUniform('iHighlight', this.isHovered ? 0.8 : 0.4);
        liquidGlassShader.setUniform('iDepth', 0.8);
        liquidGlassShader.setUniform('iTime', time);

        liquidGlassShader.draw(this.x, this.y, this.width, this.height);
    }

    drawLabel() {
        if (!this.label) return;

        ctx.save();
        ctx.font = '12px system-ui, -apple-system, sans-serif';
        ctx.fillStyle = 'rgba(255, 255, 255, 0.9)';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'top';
        ctx.fillText(this.label, this.x + this.width / 2, this.y + this.height + 6);
        ctx.restore();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassKnob
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassKnob extends LiquidGlassWidget {
    constructor(x, y, size) {
        super(x, y, size, size);
        this.radius = size * 0.45;
        this.trackWidth = size * 0.08;
        this.dragStartY = 0;
        this.dragStartValue = 0;
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            this.isDragging = true;
            this.dragStartY = my;
            this.dragStartValue = this.value;
            return true;
        }
        return false;
    }

    onMouseDrag(mx, my) {
        if (this.isDragging) {
            const delta = (this.dragStartY - my) / 150;
            this.setValue(this.dragStartValue + delta);
        }
    }

    draw(time) {
        const cx = this.x + this.width / 2;
        const cy = this.y + this.height / 2;
        const outerRadius = Math.min(this.width, this.height) / 2 - 4;

        // Draw glass background (circular)
        this.drawGlassBackground(time);

        // Draw arc track and value
        if (knobArcShader && knobArcShader.isValid) {
            const trackRadius = outerRadius - this.trackWidth;
            knobArcShader.setUniform('iResolution', WIDTH, HEIGHT);
            knobArcShader.setUniform('iCenter', cx, cy);
            knobArcShader.setUniform('iRadius', trackRadius);
            knobArcShader.setUniform('iTrackWidth', this.trackWidth);
            knobArcShader.setUniform('iValue', this.value);
            knobArcShader.setUniform('iTrackColor', 0.3, 0.3, 0.35, 0.6);
            knobArcShader.setUniform('iValueColor', ...hexToRGBA(this.accentColor, 0.9));
            knobArcShader.setUniform('iGlow', this.isHovered ? 1.0 : 0.5);

            knobArcShader.draw(
                cx - outerRadius - 5, cy - outerRadius - 5,
                outerRadius * 2 + 10, outerRadius * 2 + 10);
        }

        // Draw indicator dot
        const angle = Math.PI * 0.75 + this.value * Math.PI * 1.5;  // 225 to 495 degrees
        const indicatorRadius = outerRadius - this.trackWidth * 2.5;
        const dotX = cx + Math.cos(angle) * indicatorRadius;
        const dotY = cy + Math.sin(angle) * indicatorRadius;

        ctx.save();
        ctx.beginPath();
        ctx.arc(dotX, dotY, 4, 0, Math.PI * 2);
        ctx.fillStyle = `rgba(255, 255, 255, ${this.isPressed ? 1.0 : 0.9})`;
        ctx.shadowColor = `#${this.accentColor.toString(16).padStart(6, '0')}`;
        ctx.shadowBlur = 8;
        ctx.fill();
        ctx.restore();

        // Draw value text
        if (this.showValue) {
            ctx.save();
            ctx.font = 'bold 14px system-ui, -apple-system, sans-serif';
            ctx.fillStyle = 'rgba(255, 255, 255, 0.95)';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(Math.round(this.value * 100), cx, cy);
            ctx.restore();
        }

        this.drawLabel();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassHSlider
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassHSlider extends LiquidGlassWidget {
    constructor(x, y, w, h) {
        super(x, y, w, h);
        this.handleRadius = h * 0.4;
        this.trackHeight = h * 0.3;
    }

    getHandleX() {
        const trackLeft = this.x + this.handleRadius;
        const trackRight = this.x + this.width - this.handleRadius;
        return trackLeft + this.value * (trackRight - trackLeft);
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            this.isDragging = true;
            this.updateValueFromMouse(mx);
            return true;
        }
        return false;
    }

    onMouseDrag(mx, my) {
        if (this.isDragging) {
            this.updateValueFromMouse(mx);
        }
    }

    updateValueFromMouse(mx) {
        const trackLeft = this.x + this.handleRadius;
        const trackRight = this.x + this.width - this.handleRadius;
        const v = (mx - trackLeft) / (trackRight - trackLeft);
        this.setValue(v);
    }

    draw(time) {
        const cy = this.y + this.height / 2;
        const handleX = this.getHandleX();

        // Draw glass background
        this.drawGlassBackground(time);

        // Draw track background
        const trackY = cy - this.trackHeight / 2;
        ctx.save();
        ctx.beginPath();
        ctx.roundRect(
            this.x + this.handleRadius, trackY,
            this.width - this.handleRadius * 2, this.trackHeight,
            this.trackHeight / 2
        );
        ctx.fillStyle = 'rgba(60, 60, 70, 0.6)';
        ctx.fill();

        // Draw value fill
        ctx.beginPath();
        ctx.roundRect(
            this.x + this.handleRadius, trackY,
            handleX - this.x - this.handleRadius, this.trackHeight,
            this.trackHeight / 2
        );
        const gradient = ctx.createLinearGradient(this.x, 0, this.x + this.width, 0);
        const accentHex = '#' + this.accentColor.toString(16).padStart(6, '0');
        gradient.addColorStop(0, accentHex + 'CC');
        gradient.addColorStop(1, accentHex);
        ctx.fillStyle = gradient;
        ctx.fill();
        ctx.restore();

        // Draw handle with glass effect
        if (glassHighlightShader && glassHighlightShader.isValid) {
            const handleSize = this.handleRadius * 2;
            glassHighlightShader.setUniform('iResolution', WIDTH, HEIGHT);
            glassHighlightShader.setUniform('iBounds', handleX - this.handleRadius, cy - this.handleRadius);
            glassHighlightShader.setUniform('iSize', handleSize, handleSize);
            glassHighlightShader.setUniform('iRadius', this.handleRadius);
            glassHighlightShader.setUniform('iColor', 0.95, 0.95, 0.98, 0.95);
            glassHighlightShader.setUniform('iGlow', this.isHovered ? 0.8 : 0.3);
            glassHighlightShader.setUniform('iPressed', this.isPressed ? 1.0 : 0.0);

            glassHighlightShader.draw(
                handleX - this.handleRadius - 2, cy - this.handleRadius - 2,
                handleSize + 4, handleSize + 4);
        }

        // Draw value text
        if (this.showValue) {
            ctx.save();
            ctx.font = '11px system-ui, -apple-system, sans-serif';
            ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(Math.round(this.value * 100), handleX, cy);
            ctx.restore();
        }

        this.drawLabel();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassVSlider
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassVSlider extends LiquidGlassWidget {
    constructor(x, y, w, h) {
        super(x, y, w, h);
        this.handleRadius = w * 0.35;
        this.trackWidth = w * 0.25;
    }

    getHandleY() {
        const trackTop = this.y + this.handleRadius;
        const trackBottom = this.y + this.height - this.handleRadius;
        return trackBottom - this.value * (trackBottom - trackTop);
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            this.isDragging = true;
            this.updateValueFromMouse(my);
            return true;
        }
        return false;
    }

    onMouseDrag(mx, my) {
        if (this.isDragging) {
            this.updateValueFromMouse(my);
        }
    }

    updateValueFromMouse(my) {
        const trackTop = this.y + this.handleRadius;
        const trackBottom = this.y + this.height - this.handleRadius;
        const v = 1.0 - (my - trackTop) / (trackBottom - trackTop);
        this.setValue(v);
    }

    draw(time) {
        const cx = this.x + this.width / 2;
        const handleY = this.getHandleY();

        // Draw glass background
        this.drawGlassBackground(time);

        // Draw track background
        const trackX = cx - this.trackWidth / 2;
        ctx.save();
        ctx.beginPath();
        ctx.roundRect(
            trackX, this.y + this.handleRadius,
            this.trackWidth, this.height - this.handleRadius * 2,
            this.trackWidth / 2
        );
        ctx.fillStyle = 'rgba(60, 60, 70, 0.6)';
        ctx.fill();

        // Draw value fill (from bottom)
        const fillHeight = this.y + this.height - this.handleRadius - handleY;
        if (fillHeight > 0) {
            ctx.beginPath();
            ctx.roundRect(
                trackX, handleY,
                this.trackWidth, fillHeight,
                this.trackWidth / 2
            );
            const gradient = ctx.createLinearGradient(0, this.y + this.height, 0, this.y);
            const accentHex = '#' + this.accentColor.toString(16).padStart(6, '0');
            gradient.addColorStop(0, accentHex + 'CC');
            gradient.addColorStop(1, accentHex);
            ctx.fillStyle = gradient;
            ctx.fill();
        }
        ctx.restore();

        // Draw handle with glass effect
        if (glassHighlightShader && glassHighlightShader.isValid) {
            const handleSize = this.handleRadius * 2;
            glassHighlightShader.setUniform('iResolution', WIDTH, HEIGHT);
            glassHighlightShader.setUniform('iBounds', cx - this.handleRadius, handleY - this.handleRadius);
            glassHighlightShader.setUniform('iSize', handleSize, handleSize);
            glassHighlightShader.setUniform('iRadius', this.handleRadius);
            glassHighlightShader.setUniform('iColor', 0.95, 0.95, 0.98, 0.95);
            glassHighlightShader.setUniform('iGlow', this.isHovered ? 0.8 : 0.3);
            glassHighlightShader.setUniform('iPressed', this.isPressed ? 1.0 : 0.0);

            glassHighlightShader.draw(
                cx - this.handleRadius - 2, handleY - this.handleRadius - 2,
                handleSize + 4, handleSize + 4);
        }

        // Draw value text
        if (this.showValue) {
            ctx.save();
            ctx.font = '10px system-ui, -apple-system, sans-serif';
            ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(Math.round(this.value * 100), cx, handleY);
            ctx.restore();
        }

        this.drawLabel();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassButton
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassButton extends LiquidGlassWidget {
    constructor(x, y, w, h, text) {
        super(x, y, w, h);
        this.text = text || 'Button';
        this.onClick = null;
        this.showValue = false;
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            return true;
        }
        return false;
    }

    onMouseUp(mx, my) {
        if (this.isPressed && this.contains(mx, my) && this.onClick) {
            this.onClick(this);
        }
        this.isPressed = false;
        this.isDragging = false;
    }

    draw(time) {
        // Draw glass background with pressed state
        const savedOpacity = this.opacity;
        if (this.isPressed) {
            this.opacity = 0.8;
        }
        this.drawGlassBackground(time);
        this.opacity = savedOpacity;

        // Draw button highlight overlay
        if (glassHighlightShader && glassHighlightShader.isValid) {
            const color = this.isPressed
                ? [0.4, 0.5, 0.7, 0.3]
                : (this.isHovered ? [0.6, 0.7, 0.9, 0.2] : [0.5, 0.6, 0.8, 0.1]);

            glassHighlightShader.setUniform('iResolution', WIDTH, HEIGHT);
            glassHighlightShader.setUniform('iBounds', this.x, this.y);
            glassHighlightShader.setUniform('iSize', this.width, this.height);
            glassHighlightShader.setUniform('iRadius', this.radius);
            glassHighlightShader.setUniform('iColor', ...color);
            glassHighlightShader.setUniform('iGlow', this.isHovered ? 0.5 : 0.2);
            glassHighlightShader.setUniform('iPressed', this.isPressed ? 1.0 : 0.0);

            glassHighlightShader.draw(this.x - 1, this.y - 1, this.width + 2, this.height + 2);
        }

        // Draw text
        ctx.save();
        ctx.font = 'bold 14px system-ui, -apple-system, sans-serif';
        ctx.fillStyle = this.isPressed
            ? 'rgba(255, 255, 255, 0.7)'
            : 'rgba(255, 255, 255, 0.95)';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        const textY = this.y + this.height / 2 + (this.isPressed ? 1 : 0);
        ctx.fillText(this.text, this.x + this.width / 2, textY);
        ctx.restore();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassSwitch
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassSwitch extends LiquidGlassWidget {
    constructor(x, y, w, h) {
        super(x, y, w, h);
        this.value = 0;  // 0 = off, 1 = on
        this.animatedValue = 0;
        this.showValue = false;
    }

    get isOn() { return this.value > 0.5; }

    toggle() {
        this.setValue(this.isOn ? 0 : 1);
    }

    onMouseDown(mx, my) {
        if (this.contains(mx, my)) {
            this.isPressed = true;
            return true;
        }
        return false;
    }

    onMouseUp(mx, my) {
        if (this.isPressed && this.contains(mx, my)) {
            this.toggle();
        }
        this.isPressed = false;
        this.isDragging = false;
    }

    draw(time) {
        // Animate value
        const targetValue = this.value;
        this.animatedValue += (targetValue - this.animatedValue) * 0.2;

        const trackHeight = this.height * 0.6;
        const trackY = this.y + (this.height - trackHeight) / 2;
        const handleSize = trackHeight * 0.85;
        const handlePadding = (trackHeight - handleSize) / 2;

        // Draw track background with state-dependent color
        const trackRadius = trackHeight / 2;

        // Background track
        ctx.save();
        ctx.beginPath();
        ctx.roundRect(this.x, trackY, this.width, trackHeight, trackRadius);

        // Interpolate between off and on colors
        const offColor = [60, 60, 70];
        const onColor = hexToRGBA(this.accentColor).slice(0, 3).map(c => c * 255);
        const r = Math.round(offColor[0] + (onColor[0] - offColor[0]) * this.animatedValue);
        const g = Math.round(offColor[1] + (onColor[1] - offColor[1]) * this.animatedValue);
        const b = Math.round(offColor[2] + (onColor[2] - offColor[2]) * this.animatedValue);
        ctx.fillStyle = `rgba(${r}, ${g}, ${b}, 0.7)`;
        ctx.fill();

        // Inner shadow
        ctx.beginPath();
        ctx.roundRect(this.x + 1, trackY + 1, this.width - 2, trackHeight - 2, trackRadius - 1);
        ctx.strokeStyle = 'rgba(0, 0, 0, 0.2)';
        ctx.lineWidth = 1;
        ctx.stroke();
        ctx.restore();

        // Calculate handle position
        const handleTravel = this.width - handleSize - handlePadding * 2;
        const handleX = this.x + handlePadding + this.animatedValue * handleTravel;
        const handleY = trackY + handlePadding;

        // Draw handle with glass effect
        if (glassHighlightShader && glassHighlightShader.isValid) {
            glassHighlightShader.setUniform('iResolution', WIDTH, HEIGHT);
            glassHighlightShader.setUniform('iBounds', handleX, handleY);
            glassHighlightShader.setUniform('iSize', handleSize, handleSize);
            glassHighlightShader.setUniform('iRadius', handleSize / 2);
            glassHighlightShader.setUniform('iColor', 0.98, 0.98, 1.0, 0.98);
            glassHighlightShader.setUniform('iGlow', this.isHovered ? 0.6 : 0.3);
            glassHighlightShader.setUniform('iPressed', this.isPressed ? 0.3 : 0.0);

            glassHighlightShader.draw(
                handleX - 2, handleY - 2, handleSize + 4, handleSize + 4);
        }

        this.drawLabel();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassKeyboard - Musical Keyboard
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassKeyboard extends LiquidGlassWidget {
    constructor(x, y, w, h, startNote = 48, numKeys = 25) {
        super(x, y, w, h);
        this.startNote = startNote;  // C3 by default
        this.numKeys = numKeys;
        this.radius = 8;
        this.opacity = 0.4;
        this.showValue = false;

        // Note state (128 MIDI notes, velocity 0-1)
        this.noteVelocities = new Array(128).fill(0);
        this.currentNote = -1;  // Currently pressed by mouse

        // Appearance
        this.whiteKeyColor = [0.95, 0.95, 0.98];
        this.blackKeyColor = [0.15, 0.15, 0.18];
        this.pressedColor = [0.29, 0.56, 0.89];  // Blue
        this.blackKeyWidthRatio = 0.58;
        this.blackKeyHeightRatio = 0.62;

        // Callbacks
        this.onNoteOn = null;
        this.onNoteOff = null;
    }

    // Check if a note is a black key
    static isBlackKey(note) {
        const n = note % 12;
        return n === 1 || n === 3 || n === 6 || n === 8 || n === 10;
    }

    // Count white keys in the range
    countWhiteKeys() {
        let count = 0;
        for (let i = 0; i < this.numKeys; i++) {
            if (!LiquidGlassKeyboard.isBlackKey(this.startNote + i)) {
                count++;
            }
        }
        return count;
    }

    // Get rectangle for a specific note
    keyRect(note) {
        const whiteKeys = this.countWhiteKeys();
        const whiteKeyWidth = this.width / whiteKeys;

        // Count white keys before this note
        let whiteKeyIndex = 0;
        for (let i = this.startNote; i < note; i++) {
            if (!LiquidGlassKeyboard.isBlackKey(i)) {
                whiteKeyIndex++;
            }
        }

        if (LiquidGlassKeyboard.isBlackKey(note)) {
            // Black key positioned relative to white key before it
            const blackWidth = whiteKeyWidth * this.blackKeyWidthRatio;
            const blackHeight = this.height * this.blackKeyHeightRatio;
            const x = this.x + (whiteKeyIndex * whiteKeyWidth) - (blackWidth * 0.5);
            return { x, y: this.y, width: blackWidth, height: blackHeight };
        } else {
            // White key
            const x = this.x + whiteKeyIndex * whiteKeyWidth;
            return { x, y: this.y, width: whiteKeyWidth, height: this.height };
        }
    }

    // Find note at screen position
    noteAtPosition(mx, my) {
        if (!this.contains(mx, my)) return -1;

        // Check black keys first (they're on top)
        for (let i = 0; i < this.numKeys; i++) {
            const note = this.startNote + i;
            if (LiquidGlassKeyboard.isBlackKey(note)) {
                const rect = this.keyRect(note);
                if (mx >= rect.x && mx < rect.x + rect.width &&
                    my >= rect.y && my < rect.y + rect.height) {
                    return note;
                }
            }
        }

        // Then check white keys
        for (let i = 0; i < this.numKeys; i++) {
            const note = this.startNote + i;
            if (!LiquidGlassKeyboard.isBlackKey(note)) {
                const rect = this.keyRect(note);
                if (mx >= rect.x && mx < rect.x + rect.width &&
                    my >= rect.y && my < rect.y + rect.height) {
                    return note;
                }
            }
        }

        return -1;
    }

    // External note control
    setNoteOn(note, velocity = 1.0) {
        if (note >= 0 && note < 128) {
            this.noteVelocities[note] = Math.max(0, Math.min(1, velocity));
        }
    }

    setNoteOff(note) {
        if (note >= 0 && note < 128) {
            this.noteVelocities[note] = 0;
        }
    }

    allNotesOff() {
        this.noteVelocities.fill(0);
        this.currentNote = -1;
    }

    isNoteOn(note) {
        return note >= 0 && note < 128 && this.noteVelocities[note] > 0;
    }

    onMouseDown(mx, my) {
        const note = this.noteAtPosition(mx, my);
        if (note >= 0) {
            this.isPressed = true;
            this.isDragging = true;
            this.currentNote = note;
            this.noteVelocities[note] = 0.8;
            if (this.onNoteOn) {
                this.onNoteOn(note, 0.8);
            }
            return true;
        }
        return false;
    }

    onMouseUp(mx, my) {
        if (this.currentNote >= 0) {
            const note = this.currentNote;
            this.noteVelocities[note] = 0;
            if (this.onNoteOff) {
                this.onNoteOff(note, 0);
            }
            this.currentNote = -1;
        }
        this.isPressed = false;
        this.isDragging = false;
    }

    onMouseDrag(mx, my) {
        if (!this.isDragging) return;

        const note = this.noteAtPosition(mx, my);

        // Note changed during drag
        if (note !== this.currentNote) {
            // Turn off old note
            if (this.currentNote >= 0) {
                this.noteVelocities[this.currentNote] = 0;
                if (this.onNoteOff) {
                    this.onNoteOff(this.currentNote, 0);
                }
            }

            // Turn on new note
            if (note >= 0) {
                this.currentNote = note;
                this.noteVelocities[note] = 0.8;
                if (this.onNoteOn) {
                    this.onNoteOn(note, 0.8);
                }
            } else {
                this.currentNote = -1;
            }
        }
    }

    draw(time) {
        // Draw glass background
        this.drawGlassBackground(time);

        const whiteKeys = this.countWhiteKeys();
        const whiteKeyWidth = this.width / whiteKeys;
        const gap = 2;  // Gap between white keys

        // Draw white keys first
        for (let i = 0; i < this.numKeys; i++) {
            const note = this.startNote + i;
            if (!LiquidGlassKeyboard.isBlackKey(note)) {
                const rect = this.keyRect(note);
                const isPressed = this.noteVelocities[note] > 0;
                const velocity = this.noteVelocities[note];

                // Key color
                let color;
                if (isPressed) {
                    // Blend between white and pressed color based on velocity
                    color = this.pressedColor.map((c, idx) =>
                        this.whiteKeyColor[idx] + (c - this.whiteKeyColor[idx]) * velocity
                    );
                } else {
                    color = this.whiteKeyColor;
                }

                // Draw white key with rounded bottom corners
                ctx.save();
                ctx.beginPath();
                const cornerRadius = 4;
                ctx.moveTo(rect.x + gap/2, rect.y);
                ctx.lineTo(rect.x + rect.width - gap/2, rect.y);
                ctx.lineTo(rect.x + rect.width - gap/2, rect.y + rect.height - cornerRadius);
                ctx.arcTo(rect.x + rect.width - gap/2, rect.y + rect.height,
                         rect.x + rect.width - gap/2 - cornerRadius, rect.y + rect.height, cornerRadius);
                ctx.lineTo(rect.x + gap/2 + cornerRadius, rect.y + rect.height);
                ctx.arcTo(rect.x + gap/2, rect.y + rect.height,
                         rect.x + gap/2, rect.y + rect.height - cornerRadius, cornerRadius);
                ctx.closePath();

                // Gradient fill for 3D effect
                const gradient = ctx.createLinearGradient(rect.x, rect.y, rect.x, rect.y + rect.height);
                gradient.addColorStop(0, `rgba(${Math.round(color[0]*255)}, ${Math.round(color[1]*255)}, ${Math.round(color[2]*255)}, 0.95)`);
                gradient.addColorStop(0.1, `rgba(${Math.round(color[0]*255)}, ${Math.round(color[1]*255)}, ${Math.round(color[2]*255)}, 0.98)`);
                gradient.addColorStop(0.9, `rgba(${Math.round(color[0]*230)}, ${Math.round(color[1]*230)}, ${Math.round(color[2]*230)}, 0.95)`);
                gradient.addColorStop(1, `rgba(${Math.round(color[0]*200)}, ${Math.round(color[1]*200)}, ${Math.round(color[2]*200)}, 0.9)`);
                ctx.fillStyle = gradient;
                ctx.fill();

                // Subtle border
                ctx.strokeStyle = 'rgba(0, 0, 0, 0.15)';
                ctx.lineWidth = 1;
                ctx.stroke();

                // Pressed effect - inner shadow
                if (isPressed) {
                    ctx.beginPath();
                    ctx.moveTo(rect.x + gap/2, rect.y);
                    ctx.lineTo(rect.x + rect.width - gap/2, rect.y);
                    ctx.strokeStyle = `rgba(${Math.round(this.pressedColor[0]*150)}, ${Math.round(this.pressedColor[1]*150)}, ${Math.round(this.pressedColor[2]*150)}, 0.5)`;
                    ctx.lineWidth = 3;
                    ctx.stroke();
                }

                ctx.restore();
            }
        }

        // Draw black keys on top
        for (let i = 0; i < this.numKeys; i++) {
            const note = this.startNote + i;
            if (LiquidGlassKeyboard.isBlackKey(note)) {
                const rect = this.keyRect(note);
                const isPressed = this.noteVelocities[note] > 0;
                const velocity = this.noteVelocities[note];

                // Key color
                let color;
                if (isPressed) {
                    color = this.pressedColor.map((c, idx) =>
                        this.blackKeyColor[idx] + (c - this.blackKeyColor[idx]) * velocity * 0.7
                    );
                } else {
                    color = this.blackKeyColor;
                }

                ctx.save();
                ctx.beginPath();
                const cornerRadius = 3;
                ctx.roundRect(rect.x, rect.y, rect.width, rect.height, [0, 0, cornerRadius, cornerRadius]);

                // Gradient for 3D effect
                const gradient = ctx.createLinearGradient(rect.x, rect.y, rect.x, rect.y + rect.height);
                gradient.addColorStop(0, `rgba(${Math.round(color[0]*280)}, ${Math.round(color[1]*280)}, ${Math.round(color[2]*280)}, 1)`);
                gradient.addColorStop(0.3, `rgba(${Math.round(color[0]*255)}, ${Math.round(color[1]*255)}, ${Math.round(color[2]*255)}, 1)`);
                gradient.addColorStop(0.8, `rgba(${Math.round(color[0]*200)}, ${Math.round(color[1]*200)}, ${Math.round(color[2]*200)}, 1)`);
                gradient.addColorStop(1, `rgba(${Math.round(color[0]*150)}, ${Math.round(color[1]*150)}, ${Math.round(color[2]*150)}, 0.95)`);
                ctx.fillStyle = gradient;
                ctx.fill();

                // Highlight on left edge
                ctx.beginPath();
                ctx.moveTo(rect.x + 1, rect.y + 2);
                ctx.lineTo(rect.x + 1, rect.y + rect.height - cornerRadius);
                ctx.strokeStyle = 'rgba(255, 255, 255, 0.1)';
                ctx.lineWidth = 1;
                ctx.stroke();

                // Pressed glow
                if (isPressed) {
                    ctx.shadowColor = `rgba(${Math.round(this.pressedColor[0]*255)}, ${Math.round(this.pressedColor[1]*255)}, ${Math.round(this.pressedColor[2]*255)}, 0.6)`;
                    ctx.shadowBlur = 8;
                    ctx.beginPath();
                    ctx.roundRect(rect.x, rect.y, rect.width, rect.height, [0, 0, cornerRadius, cornerRadius]);
                    ctx.fill();
                }

                ctx.restore();
            }
        }

        this.drawLabel();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// LiquidGlassPanel (Container)
// ─────────────────────────────────────────────────────────────────────────────

class LiquidGlassPanel extends LiquidGlassWidget {
    constructor(x, y, w, h, title) {
        super(x, y, w, h);
        this.title = title || '';
        this.titleHeight = 32;
        this.radius = 14;  // Fixed small radius for panels
        this.opacity = 0.5;
        this.tint = [0.5, 0.55, 0.7, 0.25];
        this.showValue = false;
    }

    draw(time) {
        // Draw glass background
        this.drawGlassBackground(time);

        // Draw title bar
        if (this.title) {
            // Title divider line
            ctx.save();
            ctx.beginPath();
            ctx.moveTo(this.x + 12, this.y + this.titleHeight);
            ctx.lineTo(this.x + this.width - 12, this.y + this.titleHeight);
            ctx.strokeStyle = 'rgba(255, 255, 255, 0.15)';
            ctx.lineWidth = 1;
            ctx.stroke();

            // Title text
            ctx.font = 'bold 13px system-ui, -apple-system, sans-serif';
            ctx.fillStyle = 'rgba(255, 255, 255, 0.85)';
            ctx.textAlign = 'left';
            ctx.textBaseline = 'middle';
            ctx.fillText(this.title, this.x + 14, this.y + this.titleHeight / 2 + 1);
            ctx.restore();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Demo Application
// ─────────────────────────────────────────────────────────────────────────────

// Background gradient animation
let time = 0;

function drawBackground() {
    // Use animated shader for background
    if (backgroundShader && backgroundShader.isValid) {
        backgroundShader.setUniform('iResolution', WIDTH, HEIGHT);
        backgroundShader.setUniform('iTime', time);
        backgroundShader.draw(0, 0, WIDTH, HEIGHT);
    } else {
        // Fallback to solid color if shader failed
        ctx.fillStyle = '#0a0c14';
        ctx.fillRect(0, 0, WIDTH, HEIGHT);
    }
}

// Create widgets
const widgets = [];
const margin = 30;

// Panel 1: Knobs
const panel1 = new LiquidGlassPanel(margin, margin, 320, 180, 'KNOBS');
widgets.push(panel1);

const knobColors = [0x4A90D9, 0x50C878, 0xE74C3C, 0x9B59B6];
for (let i = 0; i < 4; i++) {
    const knob = new LiquidGlassKnob(margin + 25 + i * 75, margin + 55, 60);
    knob.accentColor = knobColors[i];
    knob.label = '';  // No labels
    knob.value = 0.25 + i * 0.2;
    widgets.push(knob);
}

// Panel 2: Horizontal Sliders
const panel2 = new LiquidGlassPanel(margin, margin + 200, 320, 160, 'HORIZONTAL SLIDERS');
widgets.push(panel2);

const sliderColors = [0x4A90D9, 0xF39C12, 0x1ABC9C];
const sliderLabels = ['Volume', 'Brightness', 'Speed'];
for (let i = 0; i < 3; i++) {
    const slider = new LiquidGlassHSlider(margin + 20, margin + 200 + 50 + i * 36, 280, 28);
    slider.accentColor = sliderColors[i];
    slider.label = '';
    slider.value = 0.3 + i * 0.25;
    widgets.push(slider);
}

// Labels for sliders
const sliderLabelWidgets = sliderLabels.map((label, i) => ({
    text: label,
    x: margin + 25,
    y: margin + 200 + 45 + i * 36
}));

// Panel 3: Vertical Sliders
const panel3 = new LiquidGlassPanel(margin + 340, margin, 180, 360, 'VERTICAL SLIDERS');
widgets.push(panel3);

const vsliderColors = [0xE74C3C, 0x3498DB, 0x2ECC71, 0xF1C40F];
for (let i = 0; i < 4; i++) {
    const vslider = new LiquidGlassVSlider(margin + 360 + i * 40, margin + 50, 30, 260);
    vslider.accentColor = vsliderColors[i];
    vslider.label = '';  // No labels
    vslider.value = 0.5 + Math.sin(i) * 0.3;
    widgets.push(vslider);
}

// Panel 4: Buttons and Switches
const panel4 = new LiquidGlassPanel(margin + 540, margin, 230, 180, 'BUTTONS & SWITCHES');
widgets.push(panel4);

const btn1 = new LiquidGlassButton(margin + 560, margin + 50, 90, 36, 'Play');
btn1.accentColor = 0x2ECC71;
btn1.onClick = (b) => console.log('Play clicked!');
widgets.push(btn1);

const btn2 = new LiquidGlassButton(margin + 660, margin + 50, 90, 36, 'Stop');
btn2.accentColor = 0xE74C3C;
btn2.onClick = (b) => console.log('Stop clicked!');
widgets.push(btn2);

const switchLabels = ['Bypass', 'Stereo', 'HQ'];
for (let i = 0; i < 3; i++) {
    const sw = new LiquidGlassSwitch(margin + 560 + i * 70, margin + 110, 54, 30);
    sw.accentColor = 0x4A90D9;
    sw.label = switchLabels[i];
    sw.value = i === 1 ? 1 : 0;
    widgets.push(sw);
}

// Panel 5: Mixed Controls
const panel5 = new LiquidGlassPanel(margin + 540, margin + 200, 230, 160, 'FILTER');
widgets.push(panel5);

const filterKnob = new LiquidGlassKnob(margin + 560, margin + 240, 80);
filterKnob.accentColor = 0x9B59B6;
filterKnob.label = '';  // No labels
filterKnob.value = 0.65;
widgets.push(filterKnob);

const resKnob = new LiquidGlassKnob(margin + 670, margin + 240, 80);
resKnob.accentColor = 0xE67E22;
resKnob.label = '';  // No labels
resKnob.value = 0.35;
widgets.push(resKnob);

// Panel 6: Keyboard
const panel6 = new LiquidGlassPanel(margin, margin + 380, 740, 130, 'KEYBOARD');
widgets.push(panel6);

const keyboard = new LiquidGlassKeyboard(margin + 10, margin + 415, 720, 85, 48, 25);  // C3, 2 octaves
keyboard.pressedColor = [0.29, 0.78, 0.47];  // Green pressed color
keyboard.onNoteOn = (note, velocity) => {
    const noteNames = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
    const octave = Math.floor(note / 12) - 1;
    const noteName = noteNames[note % 12];
    console.log(`Note On: ${noteName}${octave} (${note}) vel=${Math.round(velocity * 127)}`);
};
keyboard.onNoteOff = (note, velocity) => {
    const noteNames = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
    const octave = Math.floor(note / 12) - 1;
    const noteName = noteNames[note % 12];
    console.log(`Note Off: ${noteName}${octave} (${note})`);
};
widgets.push(keyboard);

// Title
function drawTitle() {
    ctx.save();
    ctx.font = 'bold 24px system-ui, -apple-system, sans-serif';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.9)';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'top';
    ctx.fillText('Liquid Glass Widgets', WIDTH - margin, margin);

    ctx.font = '14px system-ui, -apple-system, sans-serif';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillText('iOS-style frosted glass UI components', WIDTH - margin, margin + 30);
    ctx.restore();
}

// Mouse state
let mouseX = 0, mouseY = 0;
let mouseDown = false;
let activeWidget = null;

// Event handlers
canvas.addEventListener('mousemove', (event) => {
    mouseX = event.clientX;
    mouseY = event.clientY;

    if (activeWidget && activeWidget.isDragging) {
        if (activeWidget.onMouseDrag) {
            activeWidget.onMouseDrag(mouseX, mouseY);
        }
    }

    widgets.forEach(w => w.onMouseMove(mouseX, mouseY));
});

canvas.addEventListener('mousedown', (event) => {
    mouseDown = true;
    const x = event.clientX;
    const y = event.clientY;

    // Check widgets in reverse order (top-most first)
    for (let i = widgets.length - 1; i >= 0; i--) {
        if (widgets[i].onMouseDown(x, y)) {
            activeWidget = widgets[i];
            break;
        }
    }
});

canvas.addEventListener('mouseup', (event) => {
    mouseDown = false;
    const x = event.clientX;
    const y = event.clientY;

    widgets.forEach(w => w.onMouseUp(x, y));
    activeWidget = null;
});

// Main render loop
function draw() {
    time += 0.016;

    // Draw background
    drawBackground();

    // Draw widgets
    widgets.forEach(w => w.draw(time));

    // Draw slider labels separately (not part of widget)
    ctx.save();
    ctx.font = '11px system-ui, -apple-system, sans-serif';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.7)';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    sliderLabelWidgets.forEach(l => {
        ctx.fillText(l.text, l.x, l.y);
    });
    ctx.restore();

    // Draw title
    drawTitle();

    requestAnimationFrame(draw);
}

console.log('Liquid Glass Widgets Demo loaded');
console.log('Widgets created:', widgets.length);
console.log('Shaders available:', {
    liquidGlass: liquidGlassShader && liquidGlassShader.isValid,
    glassHighlight: glassHighlightShader && glassHighlightShader.isValid,
    knobArc: knobArcShader && knobArcShader.isValid
});

requestAnimationFrame(draw);
