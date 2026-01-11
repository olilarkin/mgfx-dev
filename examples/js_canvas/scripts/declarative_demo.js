/**
 * Declarative Drawing Demo
 *
 * Demonstrates the tagged template literal API for declarative Skia drawings.
 * Inspired by React Native Skia but using pure JavaScript without transpilation.
 */

// ============================================================================
// SKIA DECLARATIVE LIBRARY
// ============================================================================

/**
 * Declarative Drawing Markup for MGFX
 *
 * Usage:
 *   const scene = skia`
 *     <group transform="translate(100, 100)">
 *       <circle cx="50" cy="50" r="40" fill="#FF0000" />
 *       <rect x="0" y="100" width="100" height="50" fill="#00FF00" />
 *     </group>
 *   `;
 *   skia.render(scene);
 */

const skia = (function() {
    'use strict';

    // ========================================
    // XML-like Parser for Tagged Templates
    // ========================================

    function parseMarkup(strings, ...values) {
        let markup = '';
        for (let i = 0; i < strings.length; i++) {
            markup += strings[i];
            if (i < values.length) {
                const val = values[i];
                if (typeof val === 'object') {
                    markup += JSON.stringify(val);
                } else {
                    markup += String(val);
                }
            }
        }
        return parseXMLLike(markup.trim());
    }

    function parseXMLLike(markup) {
        const tokens = tokenize(markup);
        const result = parseTokens(tokens);
        return result.length === 1 ? result[0] : { type: 'group', children: result };
    }

    function tokenize(markup) {
        const tokens = [];
        let i = 0;

        while (i < markup.length) {
            while (i < markup.length && /\s/.test(markup[i])) i++;
            if (i >= markup.length) break;

            if (markup[i] === '<') {
                i++;

                // Check for comment
                if (markup.substring(i, i + 3) === '!--') {
                    // Skip comment
                    const commentEnd = markup.indexOf('-->', i);
                    if (commentEnd >= 0) {
                        i = commentEnd + 3;
                    } else {
                        i = markup.length;
                    }
                    continue;
                }

                const isClosing = markup[i] === '/';
                if (isClosing) i++;

                let tagName = '';
                while (i < markup.length && /[a-zA-Z0-9_-]/.test(markup[i])) {
                    tagName += markup[i++];
                }

                const attrs = {};
                while (i < markup.length && markup[i] !== '>' && markup[i] !== '/') {
                    while (i < markup.length && /\s/.test(markup[i])) i++;
                    if (markup[i] === '>' || markup[i] === '/') break;

                    let attrName = '';
                    while (i < markup.length && /[a-zA-Z0-9_-]/.test(markup[i])) {
                        attrName += markup[i++];
                    }

                    if (!attrName) break;

                    while (i < markup.length && /\s/.test(markup[i])) i++;
                    if (markup[i] === '=') {
                        i++;
                        while (i < markup.length && /\s/.test(markup[i])) i++;

                        const quote = markup[i];
                        if (quote === '"' || quote === "'") {
                            i++;
                            let value = '';
                            while (i < markup.length && markup[i] !== quote) {
                                value += markup[i++];
                            }
                            i++;
                            attrs[attrName] = parseAttributeValue(value);
                        } else {
                            let value = '';
                            while (i < markup.length && !/[\s>\/]/.test(markup[i])) {
                                value += markup[i++];
                            }
                            attrs[attrName] = parseAttributeValue(value);
                        }
                    } else {
                        attrs[attrName] = true;
                    }
                }

                while (i < markup.length && /\s/.test(markup[i])) i++;
                const isSelfClosing = markup[i] === '/';
                if (isSelfClosing) i++;
                if (markup[i] === '>') i++;

                tokens.push({
                    type: isClosing ? 'close' : (isSelfClosing ? 'selfClose' : 'open'),
                    name: tagName.toLowerCase(),
                    attrs
                });
            } else {
                let text = '';
                while (i < markup.length && markup[i] !== '<') {
                    text += markup[i++];
                }
                text = text.trim();
                if (text) {
                    tokens.push({ type: 'text', value: text });
                }
            }
        }

        return tokens;
    }

    function parseAttributeValue(value) {
        if (value.startsWith('[') || value.startsWith('{')) {
            try {
                return JSON.parse(value);
            } catch (e) {
                return value;
            }
        }
        if (/^-?\d+\.?\d*$/.test(value)) {
            return parseFloat(value);
        }
        if (value === 'true') return true;
        if (value === 'false') return false;
        return value;
    }

    function parseTokens(tokens) {
        const result = [];
        let i = 0;

        while (i < tokens.length) {
            const token = tokens[i];

            if (token.type === 'selfClose') {
                result.push(createNode(token.name, token.attrs, []));
                i++;
            } else if (token.type === 'open') {
                const tagName = token.name;
                let depth = 1;
                i++;

                const childTokens = [];
                while (i < tokens.length && depth > 0) {
                    const t = tokens[i];
                    if (t.type === 'open' && t.name === tagName) {
                        depth++;
                        childTokens.push(t);
                    } else if (t.type === 'close' && t.name === tagName) {
                        depth--;
                        if (depth > 0) childTokens.push(t);
                    } else {
                        childTokens.push(t);
                    }
                    i++;
                }

                const parsedChildren = parseTokens(childTokens);
                result.push(createNode(tagName, token.attrs, parsedChildren));
            } else if (token.type === 'text') {
                result.push({ type: 'text', text: token.value });
                i++;
            } else {
                i++;
            }
        }

        return result;
    }

    function createNode(type, attrs, children) {
        const node = { type, ...attrs };
        if (children && children.length > 0) {
            if (children.length === 1 && children[0].type === 'text') {
                node.text = children[0].text;
            } else {
                node.children = children.filter(c => c.type !== 'text');
            }
        }
        return node;
    }

    // ========================================
    // Node Rendering
    // ========================================

    function render(node, canvas) {
        if (!canvas) canvas = ctx;
        if (!node) return;

        if (Array.isArray(node)) {
            for (const child of node) {
                render(child, canvas);
            }
            return;
        }

        const renderer = renderers[node.type];
        if (renderer) {
            renderer(node, canvas);
        } else {
            console.warn(`Unknown node type: ${node.type}`);
        }
    }

    function parseTransform(transform, canvas) {
        if (!transform) return;

        if (typeof transform === 'string') {
            const transforms = transform.match(/\w+\([^)]+\)/g) || [];
            for (const t of transforms) {
                const match = t.match(/(\w+)\(([^)]+)\)/);
                if (!match) continue;

                const fn = match[1];
                const args = match[2].split(/[,\s]+/).map(v => parseFloat(v.trim()));

                switch (fn) {
                    case 'translate':
                        canvas.translate(args[0] || 0, args[1] || 0);
                        break;
                    case 'scale':
                        canvas.scale(args[0] || 1, args[1] !== undefined ? args[1] : args[0] || 1);
                        break;
                    case 'rotate':
                        canvas.rotate(args[0] * Math.PI / 180);
                        break;
                    case 'skewX':
                        canvas.transform(1, 0, Math.tan(args[0] * Math.PI / 180), 1, 0, 0);
                        break;
                    case 'skewY':
                        canvas.transform(1, Math.tan(args[0] * Math.PI / 180), 0, 1, 0, 0);
                        break;
                    case 'matrix':
                        if (args.length >= 6) {
                            canvas.transform(args[0], args[1], args[2], args[3], args[4], args[5]);
                        }
                        break;
                }
            }
        } else if (typeof transform === 'object') {
            if (transform.translate) {
                const [x, y] = Array.isArray(transform.translate) ? transform.translate : [transform.translate, 0];
                canvas.translate(x, y);
            }
            if (transform.rotate !== undefined) {
                canvas.rotate(transform.rotate * Math.PI / 180);
            }
            if (transform.scale !== undefined) {
                const [sx, sy] = Array.isArray(transform.scale) ? transform.scale : [transform.scale, transform.scale];
                canvas.scale(sx, sy);
            }
        }
    }

    function applyStyle(node, canvas) {
        if (node.fill) canvas.fillStyle = node.fill;
        if (node.stroke) canvas.strokeStyle = node.stroke;
        if (node.strokeWidth !== undefined) canvas.lineWidth = node.strokeWidth;
        if (node.lineCap) canvas.lineCap = node.lineCap;
        if (node.lineJoin) canvas.lineJoin = node.lineJoin;
        if (node.opacity !== undefined) canvas.globalAlpha = node.opacity;
        if (node.lineDash) canvas.setLineDash(node.lineDash);
        if (node.font) canvas.font = node.font;
        if (node.textAlign) canvas.textAlign = node.textAlign;
        if (node.textBaseline) canvas.textBaseline = node.textBaseline;
        if (node.shadowColor) canvas.shadowColor = node.shadowColor;
        if (node.shadowBlur !== undefined) canvas.shadowBlur = node.shadowBlur;
        if (node.shadowOffsetX !== undefined) canvas.shadowOffsetX = node.shadowOffsetX;
        if (node.shadowOffsetY !== undefined) canvas.shadowOffsetY = node.shadowOffsetY;
    }

    function fillAndStroke(node, canvas) {
        if (node.fill) canvas.fill();
        if (node.stroke) canvas.stroke();
    }

    // ========================================
    // Node Type Renderers
    // ========================================

    const renderers = {
        group(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            if (node.children) {
                for (const child of node.children) {
                    render(child, canvas);
                }
            }
            canvas.restore();
        },

        circle(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            canvas.beginPath();
            canvas.arc(node.cx || 0, node.cy || 0, node.r || 10, 0, Math.PI * 2);
            fillAndStroke(node, canvas);
            canvas.restore();
        },

        rect(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            const x = node.x || 0;
            const y = node.y || 0;
            const w = node.width || 100;
            const h = node.height || 100;

            if (node.rx || node.ry) {
                const rx = node.rx || node.ry || 0;
                canvas.beginPath();
                canvas.roundRect(x, y, w, h, rx);
                fillAndStroke(node, canvas);
            } else {
                canvas.beginPath();
                canvas.rect(x, y, w, h);
                fillAndStroke(node, canvas);
            }
            canvas.restore();
        },

        rrect(node, canvas) {
            node.rx = node.rx || node.r || 0;
            renderers.rect(node, canvas);
        },

        roundedrect(node, canvas) {
            renderers.rrect(node, canvas);
        },

        ellipse(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            canvas.beginPath();
            canvas.ellipse(
                node.cx || 0, node.cy || 0,
                node.rx || 50, node.ry || 30,
                node.rotation || 0, 0, Math.PI * 2
            );
            fillAndStroke(node, canvas);
            canvas.restore();
        },

        oval(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            const x = node.x || 0;
            const y = node.y || 0;
            const w = node.width || 100;
            const h = node.height || 50;
            canvas.beginPath();
            canvas.ellipse(x + w/2, y + h/2, w/2, h/2, 0, 0, Math.PI * 2);
            fillAndStroke(node, canvas);
            canvas.restore();
        },

        line(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            canvas.beginPath();
            canvas.moveTo(node.x1 || 0, node.y1 || 0);
            canvas.lineTo(node.x2 || 100, node.y2 || 100);
            if (node.stroke) canvas.stroke();
            canvas.restore();
        },

        polyline(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            const points = node.points || [];
            if (points.length >= 2) {
                canvas.beginPath();
                canvas.moveTo(points[0], points[1]);
                for (let i = 2; i < points.length; i += 2) {
                    canvas.lineTo(points[i], points[i + 1]);
                }
                if (node.stroke) canvas.stroke();
            }
            canvas.restore();
        },

        polygon(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            const points = node.points || [];
            if (points.length >= 2) {
                canvas.beginPath();
                canvas.moveTo(points[0], points[1]);
                for (let i = 2; i < points.length; i += 2) {
                    canvas.lineTo(points[i], points[i + 1]);
                }
                canvas.closePath();
                fillAndStroke(node, canvas);
            }
            canvas.restore();
        },

        path(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            if (node.d) {
                const path = new Path2D(node.d);
                if (node.fill) canvas.fill(path);
                if (node.stroke) canvas.stroke(path);
            }
            canvas.restore();
        },

        text(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            const x = node.x || 0;
            const y = node.y || 0;
            const text = node.text || '';

            if (node.fill) {
                canvas.fillText(text, x, y);
            }
            if (node.stroke) {
                canvas.strokeText(text, x, y);
            }
            if (!node.fill && !node.stroke) {
                canvas.fillStyle = '#000000';
                canvas.fillText(text, x, y);
            }
            canvas.restore();
        },

        arc(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            canvas.beginPath();
            canvas.arc(
                node.cx || 0, node.cy || 0, node.r || 50,
                (node.start || 0) * Math.PI / 180,
                (node.end || 360) * Math.PI / 180,
                node.ccw || false
            );
            if (node.fill) canvas.fill();
            if (node.stroke) canvas.stroke();
            canvas.restore();
        },

        image(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);
            if (node.src && images[node.src] && images[node.src].complete) {
                const img = images[node.src];
                canvas.drawImage(img, node.x || 0, node.y || 0,
                    node.width || img.width, node.height || img.height);
            }
            canvas.restore();
        }
    };

    const images = {};

    // ========================================
    // Builder API
    // ========================================

    function createBuilder() {
        const builders = {};
        const nodeTypes = [
            'group', 'circle', 'rect', 'rrect', 'roundedRect',
            'ellipse', 'oval', 'line', 'polyline', 'polygon',
            'path', 'text', 'arc', 'image'
        ];

        for (const type of nodeTypes) {
            builders[type] = function(props, children) {
                const node = { type: type.toLowerCase(), ...props };
                if (children) {
                    if (Array.isArray(children)) {
                        node.children = children;
                    } else if (typeof children === 'string') {
                        node.text = children;
                    }
                }
                return node;
            };
        }
        return builders;
    }

    const builder = createBuilder();

    // ========================================
    // Public API
    // ========================================

    function skiaTag(strings, ...values) {
        return parseMarkup(strings, ...values);
    }

    skiaTag.render = render;
    skiaTag.parse = parseXMLLike;
    Object.assign(skiaTag, builder);

    skiaTag.registerImage = function(src, img) {
        images[src] = img;
    };

    skiaTag.loadImage = function(src) {
        return new Promise((resolve, reject) => {
            const img = new Image();
            img.onload = () => {
                images[src] = img;
                resolve(img);
            };
            img.onerror = reject;
            img.src = src;
        });
    };

    return skiaTag;
})();

// ============================================================================
// DEMO APPLICATION
// ============================================================================

console.log("=== Declarative Drawing Demo ===");
console.log("Press arrow keys or click to navigate between examples");

// ========================================
// Example Scenes
// ========================================

const examples = [];

// Example 1: Basic Shapes
examples.push({
    name: "Basic Shapes",
    description: "Circles, rectangles, and ellipses with fill and stroke",
    render: () => skia`
        <group>
            <circle cx="100" cy="100" r="60" fill="#FF6B6B" />
            <circle cx="100" cy="100" r="60" stroke="#C0392B" strokeWidth="4" />

            <rect x="200" y="50" width="120" height="100" fill="#4ECDC4" />
            <rect x="200" y="50" width="120" height="100" stroke="#16A085" strokeWidth="4" />

            <ellipse cx="450" cy="100" rx="70" ry="45" fill="#9B59B6" />
            <ellipse cx="450" cy="100" rx="70" ry="45" stroke="#8E44AD" strokeWidth="4" />

            <text x="100" y="200" fill="#2C3E50" font="bold 16px sans-serif" textAlign="center">Circle</text>
            <text x="260" y="200" fill="#2C3E50" font="bold 16px sans-serif" textAlign="center">Rectangle</text>
            <text x="450" y="200" fill="#2C3E50" font="bold 16px sans-serif" textAlign="center">Ellipse</text>
        </group>
    `
});

// Example 2: Transforms
examples.push({
    name: "Transforms",
    description: "Translation, rotation, and scaling",
    render: () => skia`
        <group>
            <!-- Original -->
            <rect x="50" y="80" width="80" height="80" fill="#3498DB" />
            <text x="90" y="200" fill="#2C3E50" font="14px sans-serif" textAlign="center">Original</text>

            <!-- Translated -->
            <group transform="translate(150, 0)">
                <rect x="50" y="80" width="80" height="80" fill="#E74C3C" />
            </group>
            <text x="240" y="200" fill="#2C3E50" font="14px sans-serif" textAlign="center">Translated</text>

            <!-- Rotated -->
            <group transform="translate(390, 120) rotate(30)">
                <rect x="-40" y="-40" width="80" height="80" fill="#2ECC71" />
            </group>
            <text x="390" y="200" fill="#2C3E50" font="14px sans-serif" textAlign="center">Rotated 30deg</text>

            <!-- Scaled -->
            <group transform="translate(530, 120) scale(0.7, 0.7)">
                <rect x="-40" y="-40" width="80" height="80" fill="#F39C12" />
            </group>
            <text x="530" y="200" fill="#2C3E50" font="14px sans-serif" textAlign="center">Scaled 0.7x</text>
        </group>
    `
});

// Example 3: Nested Groups (animated)
examples.push({
    name: "Nested Groups",
    description: "Hierarchical transforms with animation",
    render: () => {
        const time = Date.now() / 1000;
        const angle = (time * 30) % 360;

        return skia`
            <group transform="translate(300, 150)">
                <!-- Outer rotating group -->
                <group transform="rotate(${angle})">
                    <!-- Inner circles -->
                    <circle cx="0" cy="-80" r="25" fill="#E74C3C" />
                    <circle cx="80" cy="0" r="25" fill="#3498DB" />
                    <circle cx="0" cy="80" r="25" fill="#2ECC71" />
                    <circle cx="-80" cy="0" r="25" fill="#F39C12" />

                    <!-- Center -->
                    <circle cx="0" cy="0" r="40" fill="#9B59B6" />

                    <!-- Connecting lines -->
                    <line x1="0" y1="-55" x2="0" y2="-25" stroke="#ECF0F1" strokeWidth="3" />
                    <line x1="55" y1="0" x2="25" y2="0" stroke="#ECF0F1" strokeWidth="3" />
                    <line x1="0" y1="55" x2="0" y2="25" stroke="#ECF0F1" strokeWidth="3" />
                    <line x1="-55" y1="0" x2="-25" y2="0" stroke="#ECF0F1" strokeWidth="3" />
                </group>

                <text x="0" y="180" fill="#2C3E50" font="16px sans-serif" textAlign="center">Rotating Group</text>
            </group>
        `;
    }
});

// Example 4: Rounded Rectangles
examples.push({
    name: "Rounded Rectangles",
    description: "Various corner radius styles",
    render: () => skia`
        <group>
            <rrect x="50" y="60" width="120" height="80" r="10" fill="#1ABC9C" />
            <text x="110" y="170" fill="#2C3E50" font="14px sans-serif" textAlign="center">r=10</text>

            <rrect x="200" y="60" width="120" height="80" r="25" fill="#E91E63" />
            <text x="260" y="170" fill="#2C3E50" font="14px sans-serif" textAlign="center">r=25</text>

            <rrect x="350" y="60" width="120" height="80" r="40" fill="#673AB7" />
            <text x="410" y="170" fill="#2C3E50" font="14px sans-serif" textAlign="center">r=40 (pill)</text>

            <rrect x="500" y="60" width="80" height="80" r="40" fill="#FF5722" />
            <text x="540" y="170" fill="#2C3E50" font="14px sans-serif" textAlign="center">Circle-ish</text>
        </group>
    `
});

// Example 5: Lines and Polygons
examples.push({
    name: "Lines & Polygons",
    description: "Line segments and closed shapes",
    render: () => skia`
        <group>
            <!-- Star using polygon -->
            <polygon points="[150, 40, 180, 120, 260, 120, 195, 170, 220, 250, 150, 200, 80, 250, 105, 170, 40, 120, 120, 120]"
                     fill="#FFD700" stroke="#FF8C00" strokeWidth="3" />
            <text x="150" y="290" fill="#2C3E50" font="14px sans-serif" textAlign="center">Star (polygon)</text>

            <!-- Triangle -->
            <polygon points="[350, 60, 450, 200, 250, 200]"
                     fill="#00BCD4" stroke="#0097A7" strokeWidth="3" />
            <text x="350" y="240" fill="#2C3E50" font="14px sans-serif" textAlign="center">Triangle</text>

            <!-- Polyline (open) -->
            <polyline points="[500, 200, 530, 100, 560, 180, 590, 80, 620, 160]"
                      stroke="#E91E63" strokeWidth="4" lineCap="round" lineJoin="round" />
            <text x="560" y="240" fill="#2C3E50" font="14px sans-serif" textAlign="center">Polyline</text>
        </group>
    `
});

// Example 6: SVG Paths
examples.push({
    name: "SVG Paths",
    description: "Complex shapes using SVG path syntax",
    render: () => skia`
        <group>
            <!-- Heart shape -->
            <group transform="translate(100, 120) scale(2, 2)">
                <path d="M 0,-15 C -25,-40 -50,0 0,30 C 50,0 25,-40 0,-15 Z"
                      fill="#E91E63" />
            </group>
            <text x="100" y="230" fill="#2C3E50" font="14px sans-serif" textAlign="center">Heart</text>

            <!-- Bezier curve -->
            <path d="M 250,180 C 250,80 400,80 400,180"
                  stroke="#9C27B0" strokeWidth="4" />
            <circle cx="250" cy="180" r="5" fill="#673AB7" />
            <circle cx="400" cy="180" r="5" fill="#673AB7" />
            <text x="325" y="230" fill="#2C3E50" font="14px sans-serif" textAlign="center">Bezier Curve</text>

            <!-- Arrow -->
            <path d="M 500,150 L 600,150 L 580,120 M 600,150 L 580,180"
                  stroke="#FF5722" strokeWidth="5" lineCap="round" lineJoin="round" />
            <text x="550" y="230" fill="#2C3E50" font="14px sans-serif" textAlign="center">Arrow</text>
        </group>
    `
});

// Example 7: Text Styling
examples.push({
    name: "Text Styling",
    description: "Various text styles and alignments",
    render: () => skia`
        <group>
            <text x="50" y="60" fill="#2C3E50" font="32px sans-serif">Large Text</text>
            <text x="50" y="100" fill="#3498DB" font="bold 24px sans-serif">Bold Blue</text>
            <text x="50" y="140" fill="#E74C3C" font="italic 20px sans-serif">Italic Red</text>
            <text x="50" y="180" fill="#27AE60" font="bold italic 18px sans-serif">Bold Italic Green</text>

            <!-- Stroked text -->
            <text x="350" y="80" stroke="#9B59B6" strokeWidth="2" font="bold 36px sans-serif">Outlined</text>

            <!-- Text alignment -->
            <line x1="350" y1="130" x2="350" y2="220" stroke="#BDC3C7" strokeWidth="1" />
            <text x="350" y="150" fill="#2C3E50" font="16px sans-serif" textAlign="left">Left</text>
            <text x="350" y="180" fill="#2C3E50" font="16px sans-serif" textAlign="center">Center</text>
            <text x="350" y="210" fill="#2C3E50" font="16px sans-serif" textAlign="right">Right</text>
        </group>
    `
});

// Example 8: Opacity and Shadows
examples.push({
    name: "Opacity & Shadows",
    description: "Transparency and drop shadows",
    render: () => skia`
        <group>
            <!-- Overlapping circles with opacity -->
            <circle cx="120" cy="120" r="60" fill="#E74C3C" opacity="0.7" />
            <circle cx="180" cy="120" r="60" fill="#3498DB" opacity="0.7" />
            <circle cx="150" cy="180" r="60" fill="#2ECC71" opacity="0.7" />
            <text x="150" y="270" fill="#2C3E50" font="14px sans-serif" textAlign="center">Opacity 0.7</text>

            <!-- Shapes with shadows -->
            <rect x="300" y="80" width="100" height="100"
                  fill="#9B59B6"
                  shadowColor="rgba(0,0,0,0.5)"
                  shadowBlur="15"
                  shadowOffsetX="8"
                  shadowOffsetY="8" />
            <text x="350" y="220" fill="#2C3E50" font="14px sans-serif" textAlign="center">Shadow</text>

            <!-- Soft glow effect -->
            <circle cx="520" cy="130" r="50"
                    fill="#F39C12"
                    shadowColor="rgba(243, 156, 18, 0.8)"
                    shadowBlur="30"
                    shadowOffsetX="0"
                    shadowOffsetY="0" />
            <text x="520" y="220" fill="#2C3E50" font="14px sans-serif" textAlign="center">Glow</text>
        </group>
    `
});

// Example 9: Progress Ring (animated)
examples.push({
    name: "Progress Ring",
    description: "Animated arc demonstration",
    render: () => {
        const time = Date.now() / 1000;
        const progress = ((time * 50) % 360);
        const percent = Math.floor((progress / 360) * 100);

        return skia`
            <group>
                <!-- Background ring -->
                <circle cx="300" cy="150" r="80" stroke="#ECF0F1" strokeWidth="16" />

                <!-- Progress arc -->
                <arc cx="300" cy="150" r="80" start="-90" end="${-90 + progress}"
                     stroke="#00BCD4" strokeWidth="16" lineCap="round" />

                <!-- Center text -->
                <text x="300" y="150" fill="#2C3E50" font="bold 36px sans-serif"
                      textAlign="center" textBaseline="middle">${percent}%</text>

                <text x="300" y="280" fill="#2C3E50" font="16px sans-serif" textAlign="center">
                    Animated Progress Ring
                </text>
            </group>
        `;
    }
});

// Example 10: Complex Scene
examples.push({
    name: "Complex Scene",
    description: "A complete illustration using all features",
    render: () => {
        const time = Date.now() / 1000;
        const bounce = Math.sin(time * 2) * 10;
        const cloudOffset = (time * 20) % 800 - 100;

        return skia`
            <group>
                <!-- Sky -->
                <rect x="0" y="0" width="700" height="300" fill="#87CEEB" />

                <!-- Sun with glow -->
                <circle cx="550" cy="70" r="45" fill="#FFD700"
                        shadowColor="rgba(255, 215, 0, 0.6)"
                        shadowBlur="30" />

                <!-- Animated clouds -->
                <group transform="translate(${cloudOffset}, 0)">
                    <circle cx="100" cy="60" r="30" fill="white" />
                    <circle cx="130" cy="50" r="35" fill="white" />
                    <circle cx="165" cy="55" r="28" fill="white" />
                </group>

                <!-- Ground -->
                <rect x="0" y="200" width="700" height="100" fill="#90EE90" />

                <!-- Tree -->
                <rect x="480" y="140" width="30" height="80" fill="#8B4513" />
                <circle cx="495" cy="100" r="50" fill="#228B22" />
                <circle cx="455" cy="120" r="35" fill="#2E8B57" />
                <circle cx="535" cy="115" r="38" fill="#2E8B57" />

                <!-- House -->
                <rect x="100" y="140" width="150" height="100" fill="#DEB887" />
                <polygon points="[100, 140, 175, 80, 250, 140]" fill="#8B0000" />
                <rect x="140" y="180" width="40" height="60" fill="#8B4513" />
                <circle cx="170" cy="210" r="4" fill="#FFD700" />
                <rect x="200" y="160" width="30" height="30" fill="#87CEEB" stroke="#FFFFFF" strokeWidth="2" />

                <!-- Bouncing ball with shadow -->
                <circle cx="350" cy="${180 + bounce}" r="20" fill="#E74C3C"
                        shadowColor="rgba(0,0,0,0.3)"
                        shadowBlur="10"
                        shadowOffsetX="5"
                        shadowOffsetY="5" />

                <!-- Bird -->
                <polyline points="[${300 + Math.sin(time) * 50}, 50, ${310 + Math.sin(time) * 50}, 40, ${320 + Math.sin(time) * 50}, 50]"
                          stroke="#333" strokeWidth="2" lineCap="round" lineJoin="round" />
            </group>
        `;
    }
});

// Example 11: Builder API
examples.push({
    name: "Builder API",
    description: "Alternative object-based syntax",
    render: () => {
        return skia.group({}, [
            skia.text({ x: 300, y: 40, text: "Using skia.group(), skia.circle(), etc.",
                       fill: "#2C3E50", font: "16px sans-serif", textAlign: "center" }),

            skia.group({ transform: "translate(150, 150)" }, [
                skia.circle({ cx: 0, cy: 0, r: 50, fill: "#E74C3C" }),
                skia.text({ x: 0, y: 80, text: "skia.circle()", fill: "#666", font: "12px sans-serif", textAlign: "center" })
            ]),

            skia.group({ transform: "translate(300, 150)" }, [
                skia.rect({ x: -40, y: -40, width: 80, height: 80, fill: "#3498DB" }),
                skia.text({ x: 0, y: 80, text: "skia.rect()", fill: "#666", font: "12px sans-serif", textAlign: "center" })
            ]),

            skia.group({ transform: "translate(450, 150)" }, [
                skia.polygon({ points: [0, -50, 45, 40, -45, 40], fill: "#2ECC71" }),
                skia.text({ x: 0, y: 80, text: "skia.polygon()", fill: "#666", font: "12px sans-serif", textAlign: "center" })
            ])
        ]);
    }
});

// ========================================
// Navigation and Rendering
// ========================================

let currentExample = 0;
const PADDING = 30;

function drawExample(timestamp) {
    const cw = ctx.canvas.width;
    const ch = ctx.canvas.height;

    // Background
    ctx.fillStyle = '#F5F5F5';
    ctx.fillRect(0, 0, cw, ch);

    // Header
    ctx.fillStyle = '#2C3E50';
    ctx.fillRect(0, 0, cw, 50);

    ctx.fillStyle = '#FFFFFF';
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('Declarative Drawing Demo', cw / 2, 25);

    // Example info
    const example = examples[currentExample];
    ctx.fillStyle = '#34495E';
    ctx.fillRect(0, 50, cw, 40);

    ctx.fillStyle = '#FFFFFF';
    ctx.font = '16px sans-serif';
    ctx.fillText(`${currentExample + 1}/${examples.length}: ${example.name}`, cw / 2, 62);

    ctx.fillStyle = '#95A5A6';
    ctx.font = '12px sans-serif';
    ctx.fillText(example.description, cw / 2, 80);

    // Drawing area
    ctx.save();
    ctx.translate(0, 90);

    // White background for drawing
    ctx.fillStyle = '#FFFFFF';
    ctx.fillRect(PADDING, 0, cw - PADDING * 2, ch - 130);

    // Clip to drawing area
    ctx.beginPath();
    ctx.rect(PADDING, 0, cw - PADDING * 2, ch - 130);
    ctx.clip();

    ctx.translate(PADDING, 0);

    // Render the declarative scene
    try {
        const scene = example.render();
        skia.render(scene, ctx);
    } catch (e) {
        ctx.fillStyle = '#E74C3C';
        ctx.font = '14px sans-serif';
        ctx.textAlign = 'left';
        ctx.fillText('Error: ' + e.message, 20, 30);
        console.error('Render error:', e);
    }

    ctx.restore();

    // Navigation hints
    ctx.fillStyle = '#95A5A6';
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText('Arrow keys or click sides to navigate', cw / 2, ch - 15);

    // Navigation arrows
    if (currentExample > 0) {
        ctx.fillStyle = 'rgba(0, 0, 0, 0.2)';
        ctx.beginPath();
        ctx.moveTo(20, ch / 2);
        ctx.lineTo(40, ch / 2 - 20);
        ctx.lineTo(40, ch / 2 + 20);
        ctx.closePath();
        ctx.fill();
    }

    if (currentExample < examples.length - 1) {
        ctx.fillStyle = 'rgba(0, 0, 0, 0.2)';
        ctx.beginPath();
        ctx.moveTo(cw - 20, ch / 2);
        ctx.lineTo(cw - 40, ch / 2 - 20);
        ctx.lineTo(cw - 40, ch / 2 + 20);
        ctx.closePath();
        ctx.fill();
    }

    requestAnimationFrame(drawExample);
}

// Event handlers
canvas.addEventListener('keydown', (e) => {
    const key = e.key.toLowerCase();
    if (key === 'arrowright' || key === 'd') {
        if (currentExample < examples.length - 1) currentExample++;
    } else if (key === 'arrowleft' || key === 'a') {
        if (currentExample > 0) currentExample--;
    } else if (key === 'home') {
        currentExample = 0;
    } else if (key === 'end') {
        currentExample = examples.length - 1;
    }
});

canvas.addEventListener('click', (e) => {
    const cw = ctx.canvas.width;
    if (e.clientX < cw / 3) {
        if (currentExample > 0) currentExample--;
    } else if (e.clientX > 2 * cw / 3) {
        if (currentExample < examples.length - 1) currentExample++;
    }
});

canvas.addEventListener('wheel', (e) => {
    if (e.deltaY > 0) {
        if (currentExample < examples.length - 1) currentExample++;
    } else if (e.deltaY < 0) {
        if (currentExample > 0) currentExample--;
    }
});

// Start
console.log(`Loaded ${examples.length} examples`);
requestAnimationFrame(drawExample);
