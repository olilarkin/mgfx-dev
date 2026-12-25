// Puppeteer hides GUI and performance panels before taking its screenshot.
// These adapters leave scene parameters at their author-provided defaults.
export class GUI {
    constructor() { this.domElement = { style: {} }; }
    title() { return this; }
    destroy() {}
    add() { return this; }
    addColor() { return this; }
    addFolder() { return new GUI(); }
    name() { return this; }
    listen() { return this; }
    onChange() { return this; }
    onFinishChange() { return this; }
    step() { return this; }
    min() { return this; }
    max() { return this; }
    close() { return this; }
    open() { return this; }
    hide() { return this; }
    show() { return this; }
    enable() { return this; }
    disable() { return this; }
    updateDisplay() { return this; }
}
export default class Stats {
    constructor() { this.dom = this.domElement = { style: {} }; }
    init() {}
    begin() {}
    end() {}
    update() {}
    showPanel() {}
}

document.body.style = {};
document.body.addEventListener = document.addEventListener;
document.body.removeEventListener = document.removeEventListener;
const create = document.createElement.bind(document);
const elements = new Map();
document.createElement = tag => {
    if (tag !== 'div' && tag !== 'span') return create(tag);
    return { style: {}, addEventListener: document.addEventListener, removeEventListener: document.removeEventListener, appendChild(child) { return child; }, remove() {} };
};
const lookup = document.getElementById.bind(document);
document.getElementById = id => elements.get(id) || lookup(id);

export function mount(entries) {
    for (const [id, tag, content = ''] of entries) {
        const node = document.createElement('div');
        node.id = id;
        node.textContent = content;
        if (tag === 'button') {
            const clicks = new Set();
            node.addEventListener = (type, cb) => { if (type === 'click') clicks.add(cb); };
            node.removeEventListener = (type, cb) => clicks.delete(cb);
            node.click = () => clicks.forEach(fn => fn.call(node, {target: node}));
        }
        elements.set(id, node);
    }
    const start = elements.get('startButton');
    if (start) setTimeout(() => start.click(), 0);
}
