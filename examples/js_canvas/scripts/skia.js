/**
 * Declarative Drawing Markup for MGFX
 *
 * Provides a tagged template literal API for declarative Skia drawings,
 * inspired by React Native Skia but without requiring React or JSX transpilation.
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
        // Combine template literal parts with interpolated values
        let markup = '';
        for (let i = 0; i < strings.length; i++) {
            markup += strings[i];
            if (i < values.length) {
                // Convert values to attribute-safe strings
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
            // Skip whitespace between tags
            while (i < markup.length && /\s/.test(markup[i])) i++;
            if (i >= markup.length) break;

            if (markup[i] === '<') {
                // Parse tag
                const tagStart = i;
                i++;

                // Check for closing tag
                const isClosing = markup[i] === '/';
                if (isClosing) i++;

                // Parse tag name
                let tagName = '';
                while (i < markup.length && /[a-zA-Z0-9_-]/.test(markup[i])) {
                    tagName += markup[i++];
                }

                // Parse attributes
                const attrs = {};
                while (i < markup.length && markup[i] !== '>' && markup[i] !== '/') {
                    // Skip whitespace
                    while (i < markup.length && /\s/.test(markup[i])) i++;
                    if (markup[i] === '>' || markup[i] === '/') break;

                    // Parse attribute name
                    let attrName = '';
                    while (i < markup.length && /[a-zA-Z0-9_-]/.test(markup[i])) {
                        attrName += markup[i++];
                    }

                    if (!attrName) break;

                    // Skip whitespace and equals
                    while (i < markup.length && /\s/.test(markup[i])) i++;
                    if (markup[i] === '=') {
                        i++;
                        while (i < markup.length && /\s/.test(markup[i])) i++;

                        // Parse attribute value
                        const quote = markup[i];
                        if (quote === '"' || quote === "'") {
                            i++;
                            let value = '';
                            while (i < markup.length && markup[i] !== quote) {
                                value += markup[i++];
                            }
                            i++; // Skip closing quote
                            attrs[attrName] = parseAttributeValue(value);
                        } else {
                            // Unquoted value (until whitespace or >)
                            let value = '';
                            while (i < markup.length && !/[\s>\/]/.test(markup[i])) {
                                value += markup[i++];
                            }
                            attrs[attrName] = parseAttributeValue(value);
                        }
                    } else {
                        // Boolean attribute
                        attrs[attrName] = true;
                    }
                }

                // Check for self-closing
                while (i < markup.length && /\s/.test(markup[i])) i++;
                const isSelfClosing = markup[i] === '/';
                if (isSelfClosing) i++;

                // Skip closing >
                if (markup[i] === '>') i++;

                tokens.push({
                    type: isClosing ? 'close' : (isSelfClosing ? 'selfClose' : 'open'),
                    name: tagName.toLowerCase(),
                    attrs
                });
            } else {
                // Text content (for text nodes)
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
        // Try to parse as JSON (for arrays, objects)
        if (value.startsWith('[') || value.startsWith('{')) {
            try {
                return JSON.parse(value);
            } catch (e) {
                return value;
            }
        }

        // Try to parse as number
        if (/^-?\d+\.?\d*$/.test(value)) {
            return parseFloat(value);
        }

        // Boolean
        if (value === 'true') return true;
        if (value === 'false') return false;

        // String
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
                // Find matching close tag and collect children
                const children = [];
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

                // Recursively parse children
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
            // For text nodes, extract text content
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

        // Handle arrays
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

    // Transform parsing helper
    function parseTransform(transform, canvas) {
        if (!transform) return;

        if (typeof transform === 'string') {
            // Parse CSS-like transform string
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
                        canvas.rotate(args[0] * Math.PI / 180); // Convert degrees to radians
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
            // Object-style transform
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
            if (transform.origin) {
                // Note: origin should be applied before other transforms
            }
        }
    }

    // Style application helper
    function applyStyle(node, canvas) {
        if (node.fill) {
            canvas.fillStyle = node.fill;
        }
        if (node.stroke) {
            canvas.strokeStyle = node.stroke;
        }
        if (node.strokeWidth !== undefined) {
            canvas.lineWidth = node.strokeWidth;
        }
        if (node.lineCap) {
            canvas.lineCap = node.lineCap;
        }
        if (node.lineJoin) {
            canvas.lineJoin = node.lineJoin;
        }
        if (node.opacity !== undefined) {
            canvas.globalAlpha = node.opacity;
        }
        if (node.lineDash) {
            canvas.setLineDash(node.lineDash);
        }
        if (node.font) {
            canvas.font = node.font;
        }
        if (node.textAlign) {
            canvas.textAlign = node.textAlign;
        }
        if (node.textBaseline) {
            canvas.textBaseline = node.textBaseline;
        }
        // Shadow
        if (node.shadowColor) {
            canvas.shadowColor = node.shadowColor;
        }
        if (node.shadowBlur !== undefined) {
            canvas.shadowBlur = node.shadowBlur;
        }
        if (node.shadowOffsetX !== undefined) {
            canvas.shadowOffsetX = node.shadowOffsetX;
        }
        if (node.shadowOffsetY !== undefined) {
            canvas.shadowOffsetY = node.shadowOffsetY;
        }
    }

    function fillAndStroke(node, canvas) {
        if (node.fill) {
            canvas.fill();
        }
        if (node.stroke) {
            canvas.stroke();
        }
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
                // Rounded rectangle
                const rx = node.rx || node.ry || 0;
                const ry = node.ry || node.rx || 0;
                canvas.beginPath();
                canvas.roundRect(x, y, w, h, [rx, ry]);
                fillAndStroke(node, canvas);
            } else {
                canvas.beginPath();
                canvas.rect(x, y, w, h);
                fillAndStroke(node, canvas);
            }

            canvas.restore();
        },

        rrect(node, canvas) {
            // Alias for rounded rect
            node.rx = node.rx || node.r || 0;
            node.ry = node.ry || node.r || 0;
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
                node.cx || 0,
                node.cy || 0,
                node.rx || 50,
                node.ry || 30,
                node.rotation || 0,
                0,
                Math.PI * 2
            );
            fillAndStroke(node, canvas);

            canvas.restore();
        },

        oval(node, canvas) {
            // Oval defined by bounding rect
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

            if (node.stroke) {
                canvas.stroke();
            }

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
                // SVG path data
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
            const text = node.text || node.children?.[0]?.text || '';

            if (node.fill) {
                canvas.fillText(text, x, y);
            }
            if (node.stroke) {
                canvas.strokeText(text, x, y);
            }
            // Default to fill if neither specified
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
                node.cx || 0,
                node.cy || 0,
                node.r || 50,
                (node.start || 0) * Math.PI / 180,
                (node.end || 360) * Math.PI / 180,
                node.ccw || false
            );

            if (node.fill) canvas.fill();
            if (node.stroke) canvas.stroke();

            canvas.restore();
        },

        // Gradient definitions
        lineargradient(node, canvas) {
            // This creates a gradient that can be referenced
            const grad = canvas.createLinearGradient(
                node.x1 || 0,
                node.y1 || 0,
                node.x2 || 100,
                node.y2 || 0
            );

            if (node.children) {
                for (const stop of node.children) {
                    if (stop.type === 'stop') {
                        grad.addColorStop(stop.offset || 0, stop.color || '#000000');
                    }
                }
            }

            // Store for reference
            if (node.id) {
                gradients[node.id] = grad;
            }

            return grad;
        },

        radialgradient(node, canvas) {
            const grad = canvas.createRadialGradient(
                node.cx || 50,
                node.cy || 50,
                node.fr || 0,
                node.fx || node.cx || 50,
                node.fy || node.cy || 50,
                node.r || 50
            );

            if (node.children) {
                for (const stop of node.children) {
                    if (stop.type === 'stop') {
                        grad.addColorStop(stop.offset || 0, stop.color || '#000000');
                    }
                }
            }

            if (node.id) {
                gradients[node.id] = grad;
            }

            return grad;
        },

        stop(node, canvas) {
            // Handled by gradient parents
        },

        // Clip path
        clip(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);

            // Render clip shape
            if (node.children && node.children.length > 0) {
                const clipChild = node.children[0];
                canvas.beginPath();

                switch (clipChild.type) {
                    case 'circle':
                        canvas.arc(clipChild.cx || 0, clipChild.cy || 0, clipChild.r || 10, 0, Math.PI * 2);
                        break;
                    case 'rect':
                        canvas.rect(clipChild.x || 0, clipChild.y || 0, clipChild.width || 100, clipChild.height || 100);
                        break;
                    case 'path':
                        if (clipChild.d) {
                            const path = new Path2D(clipChild.d);
                            canvas.clip(path);
                            // Render remaining children
                            for (let i = 1; i < node.children.length; i++) {
                                render(node.children[i], canvas);
                            }
                            canvas.restore();
                            return;
                        }
                        break;
                }

                canvas.clip();

                // Render remaining children within clip
                for (let i = 1; i < node.children.length; i++) {
                    render(node.children[i], canvas);
                }
            }

            canvas.restore();
        },

        // Image
        image(node, canvas) {
            canvas.save();
            parseTransform(node.transform, canvas);
            applyStyle(node, canvas);

            if (node.src && typeof Image !== 'undefined') {
                // Note: This assumes image is already loaded
                // For async loading, use the Image class directly
                const img = images[node.src];
                if (img && img.complete) {
                    canvas.drawImage(
                        img,
                        node.x || 0,
                        node.y || 0,
                        node.width || img.width,
                        node.height || img.height
                    );
                }
            }

            canvas.restore();
        }
    };

    // Storage for gradients and images
    const gradients = {};
    const images = {};

    // ========================================
    // Builder API (alternative to markup)
    // ========================================

    function createBuilder() {
        const builders = {};

        const nodeTypes = [
            'group', 'circle', 'rect', 'rrect', 'roundedRect',
            'ellipse', 'oval', 'line', 'polyline', 'polygon',
            'path', 'text', 'arc', 'image', 'clip',
            'linearGradient', 'radialGradient', 'stop'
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

    // The tagged template literal function
    function skiaTag(strings, ...values) {
        return parseMarkup(strings, ...values);
    }

    // Attach methods to the function
    skiaTag.render = render;
    skiaTag.parse = parseXMLLike;

    // Builder methods
    Object.assign(skiaTag, builder);

    // Gradient/image registration
    skiaTag.registerGradient = function(id, gradient) {
        gradients[id] = gradient;
    };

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

    // Clear caches
    skiaTag.clear = function() {
        for (const key in gradients) delete gradients[key];
        for (const key in images) delete images[key];
    };

    return skiaTag;
})();

// Export for ES modules (if supported)
if (typeof module !== 'undefined' && module.exports) {
    module.exports = skia;
}
