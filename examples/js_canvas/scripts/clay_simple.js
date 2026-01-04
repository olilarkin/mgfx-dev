// Simple Clay UI Test - No hover effects
// Tests if text flickering is related to hover state changes

const COLORS = {
    background: [30, 30, 40, 255],
    sidebar: [45, 45, 60, 255],
    header: [50, 50, 70, 255],
    content: [35, 35, 50, 255],
    card: [50, 50, 70, 255],
    primary: [100, 150, 255, 255],
    textPrimary: [255, 255, 255, 255],
    textSecondary: [180, 180, 200, 255],
};

let width = canvas.width, height = canvas.height;

Clay.init(width, height);

canvas.addEventListener('resize', (e) => {
    width = e.width;
    height = e.height;
    Clay.setDimensions(width, height);
});

function render() {
    ctx.fillStyle = `rgb(${COLORS.background[0]}, ${COLORS.background[1]}, ${COLORS.background[2]})`;
    ctx.fillRect(0, 0, width, height);

    Clay.beginLayout();

    Clay.open('root', { width: 'grow', height: 'grow', direction: 'row' });

    // Sidebar
    Clay.open('sidebar', { width: 200, height: 'grow', padding: 16, childGap: 8, direction: 'column' },
              { color: COLORS.sidebar });
    Clay.open('logo', { width: 'grow', padding: 12, alignX: 'center' }, { color: COLORS.header, cornerRadius: 8 });
    Clay.text('MGFX App', { color: COLORS.textPrimary, fontSize: 20 });
    Clay.close();

    Clay.open('menuItems', { width: 'grow', direction: 'column', childGap: 4 });
    Clay.open('item1', { width: 'grow', padding: 12 }, { color: COLORS.primary, cornerRadius: 6 });
    Clay.text('Dashboard', { color: COLORS.textPrimary, fontSize: 14 });
    Clay.close();
    Clay.open('item2', { width: 'grow', padding: 12 });
    Clay.text('Projects', { color: COLORS.textSecondary, fontSize: 14 });
    Clay.close();
    Clay.open('item3', { width: 'grow', padding: 12 });
    Clay.text('Settings', { color: COLORS.textSecondary, fontSize: 14 });
    Clay.close();
    Clay.close(); // menuItems

    Clay.close(); // sidebar

    // Main content
    Clay.open('main', { width: 'grow', height: 'grow', padding: 24, direction: 'column', childGap: 16 },
              { color: COLORS.content });
    Clay.open('header', { width: 'grow', height: 60, alignY: 'center' });
    Clay.text('Welcome to MGFX', { color: COLORS.textPrimary, fontSize: 24 });
    Clay.close();

    // Cards
    Clay.open('cards', { width: 'grow', direction: 'row', childGap: 16 });
    for (let i = 0; i < 4; i++) {
        Clay.open('card', i, { width: 'grow', padding: 20, direction: 'column', childGap: 8 },
                  { color: COLORS.card, cornerRadius: 12 });
        Clay.text('Card ' + (i + 1), { color: COLORS.textSecondary, fontSize: 12 });
        Clay.text(String(i * 10 + 5), { color: COLORS.primary, fontSize: 36 });
        Clay.close();
    }
    Clay.close();

    Clay.close(); // main
    Clay.close(); // root

    Clay.endLayout();
    requestAnimationFrame(render);
}

console.log('Simple Clay UI Test starting...');
requestAnimationFrame(render);
