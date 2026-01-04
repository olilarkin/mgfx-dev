// Clay UI Demo - MGFX JavaScript Canvas
// Demonstrates the Clay UI layout library with Canvas2D rendering

const COLORS = {
    background: [30, 30, 40, 255],
    sidebar: [45, 45, 60, 255],
    sidebarHover: [55, 55, 75, 255],
    header: [50, 50, 70, 255],
    content: [35, 35, 50, 255],
    card: [50, 50, 70, 255],
    cardHover: [60, 60, 85, 255],
    primary: [100, 150, 255, 255],
    success: [100, 200, 150, 255],
    danger: [255, 100, 100, 255],
    textPrimary: [255, 255, 255, 255],
    textSecondary: [180, 180, 200, 255],
    textMuted: [120, 120, 140, 255],
};

let selectedMenuItem = 0;
const menuItems = ['Dashboard', 'Projects', 'Tasks', 'Settings'];
const cardData = [
    { title: 'Active Projects', value: '12', color: COLORS.primary },
    { title: 'Completed Tasks', value: '48', color: COLORS.success },
    { title: 'Pending Reviews', value: '7', color: COLORS.danger },
    { title: 'Team Members', value: '24', color: COLORS.primary },
];

let mouseX = 0, mouseY = 0, mousePressed = false;
let width = canvas.width, height = canvas.height;

Clay.init(width, height);

canvas.addEventListener('mousemove', (e) => { mouseX = e.clientX; mouseY = e.clientY; });
canvas.addEventListener('mousedown', () => { mousePressed = true; });
canvas.addEventListener('mouseup', () => { mousePressed = false; });
canvas.addEventListener('resize', (e) => {
    width = e.width;
    height = e.height;
    Clay.setDimensions(width, height);
});

function render() {
    ctx.fillStyle = `rgb(${COLORS.background[0]}, ${COLORS.background[1]}, ${COLORS.background[2]})`;
    ctx.fillRect(0, 0, width, height);

    Clay.setPointerState(mouseX, mouseY, mousePressed);
    Clay.beginLayout();

    Clay.open('root', { width: 'grow', height: 'grow', direction: 'row' });
    renderSidebar();
    Clay.open('mainContent', { width: 'grow', height: 'grow', direction: 'column' });
    renderHeader();
    renderContent();
    Clay.close();
    Clay.close();

    Clay.endLayout();
    requestAnimationFrame(render);
}

function renderSidebar() {
    Clay.open('sidebar', { width: 200, height: 'grow', padding: 16, childGap: 8, direction: 'column' },
              { color: COLORS.sidebar });

    Clay.open('logoContainer', { width: 'grow', padding: 12, alignX: 'center' }, { color: COLORS.header, cornerRadius: 8 });
    Clay.text('MGFX App', { color: COLORS.textPrimary, fontSize: 20 });
    Clay.close();

    Clay.open('spacer1', { height: 16 }); Clay.close();

    for (let i = 0; i < menuItems.length; i++) {
        const isSelected = i === selectedMenuItem;
        const isHovered = Clay.isHovered();

        Clay.open('menuItem', i, { width: 'grow', padding: 12, alignY: 'center' },
                  { color: isSelected ? COLORS.primary : (isHovered ? COLORS.sidebarHover : [0,0,0,0]), cornerRadius: 6 });
        Clay.text(menuItems[i], { color: isSelected ? COLORS.textPrimary : COLORS.textSecondary, fontSize: 14 });
        if (isHovered && mousePressed) selectedMenuItem = i;
        Clay.close();
    }

    Clay.open('sidebarSpacer', { height: 'grow' }); Clay.close();
    Clay.open('sidebarFooter', { width: 'grow', padding: 8, alignX: 'center' });
    Clay.text('v1.0.0', { color: COLORS.textMuted, fontSize: 12 });
    Clay.close();

    Clay.close();
}

function renderHeader() {
    Clay.open('header', { width: 'grow', height: 60, padding: 16, direction: 'row', alignY: 'center', childGap: 16 },
              { color: COLORS.header });

    Clay.open('headerTitle', { width: 'grow' });
    Clay.text(menuItems[selectedMenuItem], { color: COLORS.textPrimary, fontSize: 24 });
    Clay.close();

    Clay.open('searchBox', { width: 200, height: 36, padding: 8, alignY: 'center' },
              { color: COLORS.content, cornerRadius: 18 });
    Clay.text('Search...', { color: COLORS.textMuted, fontSize: 14 });
    Clay.close();

    Clay.open('avatar', { width: 36, height: 36, alignX: 'center', alignY: 'center' },
              { color: COLORS.primary, cornerRadius: 18 });
    Clay.text('U', { color: COLORS.textPrimary, fontSize: 16 });
    Clay.close();

    Clay.close();
}

function renderContent() {
    Clay.open('content', { width: 'grow', height: 'grow', padding: 24, direction: 'column', childGap: 24 },
              { color: COLORS.content });

    Clay.open('cardsRow', { width: 'grow', direction: 'row', childGap: 16 });
    for (let i = 0; i < cardData.length; i++) {
        const card = cardData[i];
        const isHovered = Clay.isHovered();
        Clay.open('card', i, { width: 'grow', padding: 20, direction: 'column', childGap: 8 },
                  { color: isHovered ? COLORS.cardHover : COLORS.card, cornerRadius: 12 });
        Clay.text(card.title, { color: COLORS.textSecondary, fontSize: 12 });
        Clay.text(card.value, { color: card.color, fontSize: 36 });
        Clay.close();
    }
    Clay.close();

    Clay.open('mainPanel', { width: 'grow', height: 'grow', padding: 20, direction: 'column', childGap: 16 },
              { color: COLORS.card, cornerRadius: 12 });
    Clay.text('Recent Activity', { color: COLORS.textPrimary, fontSize: 18 });

    const activities = [
        'New project created: "Website Redesign"',
        'Task completed by John: "Update documentation"',
        'Meeting scheduled for tomorrow at 2 PM',
        'New team member joined: Sarah',
        'Deployment successful: Production v2.1.0'
    ];

    for (let i = 0; i < activities.length; i++) {
        const isHovered = Clay.isHovered();
        Clay.open('activityItem', i, { width: 'grow', padding: 12, direction: 'row', alignY: 'center', childGap: 12 },
                  { color: isHovered ? [60, 60, 80, 255] : [0, 0, 0, 0], cornerRadius: 6 });
        Clay.open('bullet', i, { width: 8, height: 8 }, { color: COLORS.primary, cornerRadius: 4 });
        Clay.close();
        Clay.text(activities[i], { color: COLORS.textSecondary, fontSize: 14 });
        Clay.open('timeSpacer', i, { width: 'grow' }); Clay.close();
        Clay.text(`${i + 1}h ago`, { color: COLORS.textMuted, fontSize: 12 });
        Clay.close();
    }

    Clay.close();
    Clay.close();
}

console.log('Clay UI Demo starting...');
console.log('Move mouse to interact with UI elements');
requestAnimationFrame(render);
