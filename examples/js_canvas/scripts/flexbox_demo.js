// Flexbox Layout Demo - MGFX JavaScript Canvas Demo
// Demonstrates a Flexbox layout system (mimics Facebook Yoga API)
// This pure JS implementation can be replaced with native Yoga bindings

// ============================================================================
// LayoutNode - Flexbox container/item with CSS Flexbox properties
// ============================================================================

class LayoutNode {
    static _nextId = 1;

    constructor(options = {}) {
        this._id = LayoutNode._nextId++;
        this._children = [];
        this._parent = null;

        // Computed layout (after computeLayout)
        this._layout = { x: 0, y: 0, width: 0, height: 0 };

        // Flex container properties
        this._flexDirection = options.flexDirection || 'row';
        this._justifyContent = options.justifyContent || 'flex-start';
        this._alignItems = options.alignItems || 'stretch';
        this._alignContent = options.alignContent || 'flex-start';
        this._flexWrap = options.flexWrap || 'nowrap';
        this._gap = options.gap || 0;

        // Flex item properties
        this._flex = options.flex !== undefined ? options.flex : 0;
        this._flexGrow = options.flexGrow !== undefined ? options.flexGrow : (options.flex || 0);
        this._flexShrink = options.flexShrink !== undefined ? options.flexShrink : 1;
        this._flexBasis = options.flexBasis !== undefined ? options.flexBasis : 'auto';
        this._alignSelf = options.alignSelf || 'auto';

        // Dimensions
        this._width = options.width;
        this._height = options.height;
        this._minWidth = options.minWidth;
        this._minHeight = options.minHeight;
        this._maxWidth = options.maxWidth;
        this._maxHeight = options.maxHeight;
        this._aspectRatio = options.aspectRatio;

        // Spacing
        this._padding = this._parseEdges(options.padding);
        this._margin = this._parseEdges(options.margin);

        // Position
        this._position = options.position || 'relative';
        this._top = options.top;
        this._right = options.right;
        this._bottom = options.bottom;
        this._left = options.left;

        // Rendering
        this._backgroundColor = options.backgroundColor;
        this._borderColor = options.borderColor;
        this._borderWidth = options.borderWidth || 0;
        this._borderRadius = options.borderRadius || 0;
        this._label = options.label || '';
    }

    _parseEdges(value) {
        if (value === undefined || value === null) {
            return { top: 0, right: 0, bottom: 0, left: 0 };
        }
        if (typeof value === 'number') {
            return { top: value, right: value, bottom: value, left: value };
        }
        if (Array.isArray(value)) {
            if (value.length === 1) {
                return { top: value[0], right: value[0], bottom: value[0], left: value[0] };
            } else if (value.length === 2) {
                return { top: value[0], right: value[1], bottom: value[0], left: value[1] };
            } else if (value.length === 4) {
                return { top: value[0], right: value[1], bottom: value[2], left: value[3] };
            }
        }
        return {
            top: value.top || 0,
            right: value.right || 0,
            bottom: value.bottom || 0,
            left: value.left || 0
        };
    }

    // Property setters
    set flexDirection(v) { this._flexDirection = v; }
    set justifyContent(v) { this._justifyContent = v; }
    set alignItems(v) { this._alignItems = v; }
    set flexWrap(v) { this._flexWrap = v; }
    set gap(v) { this._gap = v; }
    set flex(v) { this._flex = v; this._flexGrow = v; }
    set flexGrow(v) { this._flexGrow = v; }
    set flexShrink(v) { this._flexShrink = v; }
    set width(v) { this._width = v; }
    set height(v) { this._height = v; }
    set padding(v) { this._padding = this._parseEdges(v); }
    set margin(v) { this._margin = this._parseEdges(v); }
    set backgroundColor(v) { this._backgroundColor = v; }
    set borderColor(v) { this._borderColor = v; }
    set borderRadius(v) { this._borderRadius = v; }
    set label(v) { this._label = v; }

    // Getters
    get layout() { return this._layout; }
    get children() { return this._children; }

    appendChild(child) {
        if (child._parent) {
            child._parent.removeChild(child);
        }
        this._children.push(child);
        child._parent = this;
        return child;
    }

    removeChild(child) {
        const idx = this._children.indexOf(child);
        if (idx !== -1) {
            this._children.splice(idx, 1);
            child._parent = null;
        }
        return child;
    }

    // Compute layout for this node and all children
    computeLayout(availableWidth, availableHeight) {
        this._computeNode(0, 0, availableWidth, availableHeight);
    }

    _computeNode(x, y, availableWidth, availableHeight) {
        // Determine this node's dimensions
        let width = this._resolveDimension(this._width, availableWidth) || availableWidth;
        let height = this._resolveDimension(this._height, availableHeight) || availableHeight;

        // Apply min/max constraints
        if (this._minWidth !== undefined) width = Math.max(width, this._minWidth);
        if (this._maxWidth !== undefined) width = Math.min(width, this._maxWidth);
        if (this._minHeight !== undefined) height = Math.max(height, this._minHeight);
        if (this._maxHeight !== undefined) height = Math.min(height, this._maxHeight);

        // Apply aspect ratio
        if (this._aspectRatio !== undefined) {
            if (this._width !== undefined && this._height === undefined) {
                height = width / this._aspectRatio;
            } else if (this._height !== undefined && this._width === undefined) {
                width = height * this._aspectRatio;
            }
        }

        this._layout = { x, y, width, height };

        // Compute content area (inside padding)
        const contentX = x + this._padding.left;
        const contentY = y + this._padding.top;
        const contentWidth = width - this._padding.left - this._padding.right;
        const contentHeight = height - this._padding.top - this._padding.bottom;

        if (this._children.length === 0) return;

        const isRow = this._flexDirection === 'row' || this._flexDirection === 'row-reverse';
        const isReverse = this._flexDirection === 'row-reverse' || this._flexDirection === 'column-reverse';
        const mainSize = isRow ? contentWidth : contentHeight;
        const crossSize = isRow ? contentHeight : contentWidth;

        // Calculate children sizes
        let totalFixed = 0;
        let totalFlex = 0;
        const childSizes = [];

        for (const child of this._children) {
            const marginMain = isRow
                ? child._margin.left + child._margin.right
                : child._margin.top + child._margin.bottom;

            let size;
            const dimValue = isRow ? child._width : child._height;

            if (child._flexGrow > 0 && dimValue === undefined) {
                // Flexible child
                totalFlex += child._flexGrow;
                size = 0;
            } else {
                // Fixed size child
                size = this._resolveDimension(dimValue, mainSize) || 0;
                totalFixed += size + marginMain;
            }
            childSizes.push({ child, size, marginMain, flex: child._flexGrow });
        }

        // Add gaps
        const totalGap = this._gap * (this._children.length - 1);
        totalFixed += totalGap;

        // Distribute remaining space to flex children
        const remainingSpace = Math.max(0, mainSize - totalFixed);
        if (totalFlex > 0) {
            for (const cs of childSizes) {
                if (cs.flex > 0) {
                    cs.size = (cs.flex / totalFlex) * remainingSpace;
                }
            }
        }

        // Calculate starting position based on justifyContent
        let mainPos = 0;
        let spacing = 0;
        const usedSpace = childSizes.reduce((sum, cs) => sum + cs.size + cs.marginMain, 0) + totalGap;
        const freeSpace = mainSize - usedSpace;

        switch (this._justifyContent) {
            case 'flex-end':
                mainPos = freeSpace;
                break;
            case 'center':
                mainPos = freeSpace / 2;
                break;
            case 'space-between':
                if (this._children.length > 1) {
                    spacing = freeSpace / (this._children.length - 1);
                }
                break;
            case 'space-around':
                spacing = freeSpace / this._children.length;
                mainPos = spacing / 2;
                break;
            case 'space-evenly':
                spacing = freeSpace / (this._children.length + 1);
                mainPos = spacing;
                break;
        }

        // Position children
        const orderedChildren = isReverse ? [...childSizes].reverse() : childSizes;

        for (let i = 0; i < orderedChildren.length; i++) {
            const { child, size, marginMain } = orderedChildren[i];

            const marginCross = isRow
                ? child._margin.top + child._margin.bottom
                : child._margin.left + child._margin.right;

            // Calculate cross-axis position
            let crossPos = 0;
            const childCrossSize = isRow
                ? (this._resolveDimension(child._height, crossSize) || crossSize - marginCross)
                : (this._resolveDimension(child._width, crossSize) || crossSize - marginCross);

            const alignItem = child._alignSelf !== 'auto' ? child._alignSelf : this._alignItems;

            switch (alignItem) {
                case 'flex-end':
                    crossPos = crossSize - childCrossSize - (isRow ? child._margin.bottom : child._margin.right);
                    break;
                case 'center':
                    crossPos = (crossSize - childCrossSize) / 2;
                    break;
                case 'stretch':
                case 'flex-start':
                default:
                    crossPos = isRow ? child._margin.top : child._margin.left;
                    break;
            }

            // Add margin to main position
            mainPos += isRow ? child._margin.left : child._margin.top;

            // Compute child position
            const childX = contentX + (isRow ? mainPos : crossPos);
            const childY = contentY + (isRow ? crossPos : mainPos);
            const childWidth = isRow ? size : childCrossSize;
            const childHeight = isRow ? childCrossSize : size;

            child._computeNode(childX, childY, childWidth, childHeight);

            // Move to next position
            mainPos += size + (isRow ? child._margin.right : child._margin.bottom) + this._gap;
            if (i < orderedChildren.length - 1) {
                mainPos += spacing;
            }
        }
    }

    _resolveDimension(value, available) {
        if (value === undefined || value === 'auto') return undefined;
        if (typeof value === 'number') return value;
        if (typeof value === 'string' && value.endsWith('%')) {
            return (parseFloat(value) / 100) * available;
        }
        return parseFloat(value) || undefined;
    }

    getComputedLayout() {
        return {
            x: this._layout.x,
            y: this._layout.y,
            width: this._layout.width,
            height: this._layout.height,
            children: this._children.map(c => c.getComputedLayout())
        };
    }

    // Render this node and children
    render(ctx) {
        const { x, y, width, height } = this._layout;

        // Draw background
        if (this._backgroundColor) {
            ctx.fillStyle = this._backgroundColor;
            if (this._borderRadius > 0) {
                ctx.beginPath();
                ctx.roundRect(x, y, width, height, this._borderRadius);
                ctx.fill();
            } else {
                ctx.fillRect(x, y, width, height);
            }
        }

        // Draw border
        if (this._borderWidth > 0 && this._borderColor) {
            ctx.strokeStyle = this._borderColor;
            ctx.lineWidth = this._borderWidth;
            if (this._borderRadius > 0) {
                ctx.beginPath();
                ctx.roundRect(x, y, width, height, this._borderRadius);
                ctx.stroke();
            } else {
                ctx.strokeRect(x, y, width, height);
            }
        }

        // Draw label
        if (this._label) {
            ctx.save();
            ctx.font = '12px sans-serif';
            ctx.fillStyle = this._borderColor || '#666';
            ctx.textAlign = 'left';
            ctx.textBaseline = 'top';
            ctx.fillText(this._label, x + 6, y + 4);
            ctx.restore();
        }

        // Render children
        for (const child of this._children) {
            child.render(ctx);
        }
    }
}

// ============================================================================
// Demo Application
// ============================================================================

const COLORS = {
    bg: '#1a1a2e',
    panel: '#16213e',
    header: '#e94560',
    sidebar: '#0f3460',
    content: '#533483',
    footer: '#1a1a2e',
    card1: '#7B2D8E',
    card2: '#3D5A80',
    card3: '#2A9D8F',
    card4: '#E76F51',
    text: '#FFFFFF',
    textMuted: 'rgba(255,255,255,0.6)',
    border: 'rgba(255,255,255,0.1)'
};

let root;
let layoutMode = 0;
const LAYOUT_MODES = ['Dashboard', 'Holy Grail', 'Card Grid', 'Nested Flex'];

function createDashboardLayout() {
    root = new LayoutNode({
        flexDirection: 'column',
        backgroundColor: COLORS.bg,
        padding: 0
    });

    // Header
    const header = new LayoutNode({
        height: 60,
        backgroundColor: COLORS.header,
        flexDirection: 'row',
        alignItems: 'center',
        justifyContent: 'space-between',
        padding: [0, 20],
        label: 'Header'
    });

    // Header items
    header.appendChild(new LayoutNode({
        width: 120, height: 30,
        backgroundColor: 'rgba(255,255,255,0.2)',
        borderRadius: 4,
        label: 'Logo'
    }));

    const nav = new LayoutNode({
        flexDirection: 'row',
        gap: 10,
        height: 30
    });
    for (let i = 0; i < 4; i++) {
        nav.appendChild(new LayoutNode({
            width: 60, height: 30,
            backgroundColor: 'rgba(255,255,255,0.1)',
            borderRadius: 4
        }));
    }
    header.appendChild(nav);

    header.appendChild(new LayoutNode({
        width: 36, height: 36,
        backgroundColor: 'rgba(255,255,255,0.3)',
        borderRadius: 18
    }));

    root.appendChild(header);

    // Main content area
    const main = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        gap: 0
    });

    // Sidebar
    const sidebar = new LayoutNode({
        width: 200,
        backgroundColor: COLORS.sidebar,
        flexDirection: 'column',
        padding: 15,
        gap: 8,
        label: 'Sidebar'
    });

    for (let i = 0; i < 6; i++) {
        sidebar.appendChild(new LayoutNode({
            height: 36,
            backgroundColor: i === 0 ? 'rgba(233,69,96,0.3)' : 'rgba(255,255,255,0.05)',
            borderRadius: 6,
            borderWidth: i === 0 ? 1 : 0,
            borderColor: COLORS.header
        }));
    }

    main.appendChild(sidebar);

    // Content area
    const content = new LayoutNode({
        flex: 1,
        flexDirection: 'column',
        padding: 20,
        gap: 20,
        backgroundColor: COLORS.panel,
        label: 'Content'
    });

    // Stats row
    const stats = new LayoutNode({
        height: 100,
        flexDirection: 'row',
        gap: 15
    });

    const statColors = [COLORS.card1, COLORS.card2, COLORS.card3, COLORS.card4];
    for (let i = 0; i < 4; i++) {
        stats.appendChild(new LayoutNode({
            flex: 1,
            backgroundColor: statColors[i],
            borderRadius: 10,
            label: `Stat ${i + 1}`
        }));
    }
    content.appendChild(stats);

    // Charts area
    const charts = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        gap: 15
    });

    charts.appendChild(new LayoutNode({
        flex: 2,
        backgroundColor: 'rgba(255,255,255,0.05)',
        borderRadius: 10,
        borderWidth: 1,
        borderColor: COLORS.border,
        label: 'Main Chart'
    }));

    charts.appendChild(new LayoutNode({
        flex: 1,
        backgroundColor: 'rgba(255,255,255,0.05)',
        borderRadius: 10,
        borderWidth: 1,
        borderColor: COLORS.border,
        label: 'Side Panel'
    }));

    content.appendChild(charts);
    main.appendChild(content);
    root.appendChild(main);

    // Footer
    root.appendChild(new LayoutNode({
        height: 40,
        backgroundColor: COLORS.footer,
        borderWidth: 1,
        borderColor: COLORS.border,
        label: 'Footer'
    }));
}

function createHolyGrailLayout() {
    root = new LayoutNode({
        flexDirection: 'column',
        backgroundColor: COLORS.bg,
        padding: 10,
        gap: 10
    });

    // Header
    root.appendChild(new LayoutNode({
        height: 80,
        backgroundColor: COLORS.header,
        borderRadius: 8,
        label: 'Header',
        flexDirection: 'row',
        alignItems: 'center',
        justifyContent: 'center'
    }));

    // Middle section
    const middle = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        gap: 10
    });

    // Left sidebar
    middle.appendChild(new LayoutNode({
        width: 150,
        backgroundColor: COLORS.sidebar,
        borderRadius: 8,
        label: 'Nav'
    }));

    // Main content
    middle.appendChild(new LayoutNode({
        flex: 1,
        backgroundColor: COLORS.content,
        borderRadius: 8,
        label: 'Main Content'
    }));

    // Right sidebar
    middle.appendChild(new LayoutNode({
        width: 150,
        backgroundColor: COLORS.sidebar,
        borderRadius: 8,
        label: 'Aside'
    }));

    root.appendChild(middle);

    // Footer
    root.appendChild(new LayoutNode({
        height: 60,
        backgroundColor: COLORS.footer,
        borderRadius: 8,
        borderWidth: 1,
        borderColor: COLORS.border,
        label: 'Footer'
    }));
}

function createCardGridLayout() {
    root = new LayoutNode({
        flexDirection: 'column',
        backgroundColor: COLORS.bg,
        padding: 20,
        gap: 20
    });

    // Title bar
    root.appendChild(new LayoutNode({
        height: 50,
        backgroundColor: COLORS.header,
        borderRadius: 8,
        flexDirection: 'row',
        alignItems: 'center',
        padding: [0, 20],
        label: 'Card Grid Demo'
    }));

    // Card container with wrap
    const cards = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        flexWrap: 'wrap',
        gap: 15,
        alignContent: 'flex-start',
        padding: 10,
        backgroundColor: 'rgba(255,255,255,0.02)',
        borderRadius: 8
    });

    const cardColors = [
        '#FF6B6B', '#4ECDC4', '#45B7D1', '#96CEB4',
        '#FFEAA7', '#DDA0DD', '#98D8C8', '#F7DC6F',
        '#BB8FCE', '#85C1E9', '#F8B500', '#00CED1'
    ];

    for (let i = 0; i < 12; i++) {
        cards.appendChild(new LayoutNode({
            width: 150,
            height: 120,
            backgroundColor: cardColors[i],
            borderRadius: 10,
            label: `Card ${i + 1}`
        }));
    }

    root.appendChild(cards);
}

function createNestedFlexLayout() {
    root = new LayoutNode({
        flexDirection: 'row',
        backgroundColor: COLORS.bg,
        padding: 15,
        gap: 15
    });

    // Left column
    const left = new LayoutNode({
        flex: 1,
        flexDirection: 'column',
        gap: 15
    });

    left.appendChild(new LayoutNode({
        height: 100,
        backgroundColor: COLORS.header,
        borderRadius: 8,
        label: 'Box A'
    }));

    const leftBottom = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        gap: 15
    });

    leftBottom.appendChild(new LayoutNode({
        flex: 1,
        backgroundColor: COLORS.card1,
        borderRadius: 8,
        label: 'Box B'
    }));

    leftBottom.appendChild(new LayoutNode({
        flex: 1,
        backgroundColor: COLORS.card2,
        borderRadius: 8,
        label: 'Box C'
    }));

    left.appendChild(leftBottom);
    root.appendChild(left);

    // Center column
    const center = new LayoutNode({
        flex: 2,
        flexDirection: 'column',
        gap: 15
    });

    center.appendChild(new LayoutNode({
        flex: 2,
        backgroundColor: COLORS.content,
        borderRadius: 8,
        label: 'Main Area'
    }));

    const centerBottom = new LayoutNode({
        flex: 1,
        flexDirection: 'row',
        gap: 15
    });

    for (let i = 0; i < 3; i++) {
        centerBottom.appendChild(new LayoutNode({
            flex: 1,
            backgroundColor: [COLORS.card3, COLORS.card4, COLORS.sidebar][i],
            borderRadius: 8,
            label: `Panel ${i + 1}`
        }));
    }

    center.appendChild(centerBottom);
    root.appendChild(center);

    // Right column
    const right = new LayoutNode({
        width: 180,
        flexDirection: 'column',
        gap: 15
    });

    for (let i = 0; i < 4; i++) {
        right.appendChild(new LayoutNode({
            flex: 1,
            backgroundColor: `rgba(255,255,255,${0.05 + i * 0.03})`,
            borderRadius: 8,
            borderWidth: 1,
            borderColor: COLORS.border,
            label: `Item ${i + 1}`
        }));
    }

    root.appendChild(right);
}

function switchLayout() {
    layoutMode = (layoutMode + 1) % LAYOUT_MODES.length;
    initLayout();
}

function initLayout() {
    switch (layoutMode) {
        case 0: createDashboardLayout(); break;
        case 1: createHolyGrailLayout(); break;
        case 2: createCardGridLayout(); break;
        case 3: createNestedFlexLayout(); break;
    }
}

// Drawing
let canvasWidth, canvasHeight;

function draw(timestamp) {
    canvasWidth = ctx.canvas.width;
    canvasHeight = ctx.canvas.height;

    // Clear
    ctx.fillStyle = COLORS.bg;
    ctx.fillRect(0, 0, canvasWidth, canvasHeight);

    // Compute and render layout
    root.computeLayout(canvasWidth, canvasHeight);
    root.render(ctx);

    // Draw overlay info
    ctx.save();

    // Mode indicator
    ctx.fillStyle = 'rgba(0,0,0,0.7)';
    ctx.beginPath();
    ctx.roundRect(10, canvasHeight - 50, 280, 40, 8);
    ctx.fill();

    ctx.font = 'bold 14px sans-serif';
    ctx.fillStyle = COLORS.text;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillText(`Layout: ${LAYOUT_MODES[layoutMode]}`, 20, canvasHeight - 30);

    ctx.font = '12px sans-serif';
    ctx.fillStyle = COLORS.textMuted;
    ctx.textAlign = 'right';
    ctx.fillText('Click to switch', 280, canvasHeight - 30);

    // Title
    ctx.fillStyle = 'rgba(0,0,0,0.5)';
    ctx.beginPath();
    ctx.roundRect(canvasWidth - 220, 10, 210, 35, 8);
    ctx.fill();

    ctx.font = 'bold 14px sans-serif';
    ctx.fillStyle = COLORS.header;
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    ctx.fillText('Flexbox Layout Demo', canvasWidth - 20, 28);

    ctx.restore();

    requestAnimationFrame(draw);
}

// Event handlers
canvas.addEventListener('click', () => {
    switchLayout();
});

canvas.addEventListener('keydown', (event) => {
    if (event.key === ' ' || event.key === 'Enter') {
        switchLayout();
    }
    if (event.key === 'r' || event.key === 'R') {
        initLayout();
    }
});

// Start
console.log('Flexbox Layout Demo starting...');
console.log('Click or press SPACE to switch layouts');
initLayout();
requestAnimationFrame(draw);
