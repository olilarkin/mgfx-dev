// Font Rendering Demo - MGFX JavaScript ParagraphBuilder Demo
// Demonstrates rich text layout using ParagraphBuilder API

// Demo sections to showcase different features
const demos = [
    { name: 'Basic Styling', render: renderBasicStyling },
    { name: 'Text Alignment', render: renderTextAlignment },
    { name: 'Decorations', render: renderDecorations },
    { name: 'Rich Text', render: renderRichText },
    { name: 'Truncation', render: renderTruncation },
    { name: 'Line Metrics', render: renderLineMetrics },
    { name: 'Font Families', render: renderCustomFonts },
    { name: 'Emoji', render: renderEmoji },
    { name: 'Multilingual', render: renderMultilingual },
    { name: 'Font Explorer', render: renderFontExplorer },
];

let currentDemo = 0;
let paragraphCache = new Map();
let lastWidth = 0;

// Font Explorer state
let fontExplorerState = {
    fonts: [],           // All available font families
    selectedIndex: 0,    // Currently selected font
    scrollOffset: 0,     // Scroll position in font list
    previewText: 'The quick brown fox jumps over the lazy dog. 0123456789',
    fontSize: 32,        // Preview font size
    initialized: false,
};

// Register custom fonts from the bundled fonts folder
const customFonts = [
    { path: '../fonts/Roboto/Roboto-Regular.ttf', family: 'Roboto' },
    { path: '../fonts/Roboto/Roboto-Bold.ttf', family: 'Roboto' },
    { path: '../fonts/Roboto/Roboto-RegularItalic.ttf', family: 'Roboto' },
    { path: '../fonts/Roboto/Roboto-BoldItalic.ttf', family: 'Roboto' },
    { path: '../fonts/DroidSans.ttf', family: 'Droid Sans' },
    { path: '../fonts/Akronim-Regular.ttf', family: 'Akronim' },
    { path: '../fonts/Inconsolata-Medium.ttf', family: 'Inconsolata' },
    { path: '../fonts/SourceCodePro-Regular.ttf', family: 'Source Code Pro' },
];

let fontsRegistered = false;
function registerFonts() {
    if (fontsRegistered) return;
    console.log('Registering custom fonts...');
    for (const font of customFonts) {
        const success = ParagraphBuilder.registerFont(font.path, font.family);
        if (success) {
            console.log(`  Registered: ${font.family} from ${font.path}`);
        } else {
            console.log(`  Failed: ${font.path}`);
        }
    }
    fontsRegistered = true;
}

// Color palette
const COLORS = {
    background: '#1a1a2e',
    panel: '#16213e',
    accent: '#4ECDC4',
    text: '#FFFFFF',
    textDim: '#888888',
    red: '#FF6B6B',
    orange: '#FF9F43',
    yellow: '#FECA57',
    green: '#26de81',
    blue: '#4ECDC4',
    purple: '#a55eea',
};

// ============================================================================
// Demo: Basic Styling
// ============================================================================
function renderBasicStyling(x, y, width) {
    const builder = new ParagraphBuilder({ textAlign: 'left' });

    // Title
    builder.pushStyle({ fontFamily: 'sans-serif', fontSize: 28, color: COLORS.accent, bold: true });
    builder.addText('Basic Text Styling\n\n');
    builder.pop();

    // Normal text
    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText('Normal text - ');
    builder.pop();

    // Bold text
    builder.pushStyle({ fontSize: 18, color: COLORS.text, bold: true });
    builder.addText('Bold text - ');
    builder.pop();

    // Italic text
    builder.pushStyle({ fontSize: 18, color: COLORS.text, italic: true });
    builder.addText('Italic text - ');
    builder.pop();

    // Bold italic
    builder.pushStyle({ fontSize: 18, color: COLORS.text, bold: true, italic: true });
    builder.addText('Bold Italic\n\n');
    builder.pop();

    // Different sizes
    builder.pushStyle({ fontSize: 14, color: COLORS.textDim });
    builder.addText('Size 14 - ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText('Size 18 - ');
    builder.pop();

    builder.pushStyle({ fontSize: 24, color: COLORS.text });
    builder.addText('Size 24 - ');
    builder.pop();

    builder.pushStyle({ fontSize: 32, color: COLORS.accent });
    builder.addText('Size 32\n\n');
    builder.pop();

    // Colors
    builder.pushStyle({ fontSize: 20, color: COLORS.red });
    builder.addText('Red ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.orange });
    builder.addText('Orange ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.yellow });
    builder.addText('Yellow ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.green });
    builder.addText('Green ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.blue });
    builder.addText('Blue ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.purple });
    builder.addText('Purple');
    builder.pop();

    const paragraph = builder.build();
    paragraph.layout(width);
    paragraph.paint(x, y);

    const height = paragraph.height;
    paragraph.dispose();
    builder.dispose();

    return height;
}

// ============================================================================
// Demo: Text Alignment
// ============================================================================
function renderTextAlignment(x, y, width) {
    /** @type {(MGFX.Align | "justify")[]} */
    const alignments = ['left', 'center', 'right', 'justify'];
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Text Alignment');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 20;
    titlePara.dispose();
    titleBuilder.dispose();

    const sampleText = 'The quick brown fox jumps over the lazy dog. This sentence demonstrates text alignment and word wrapping behavior.';

    for (const align of alignments) {
        // Label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 14, color: COLORS.textDim, bold: true });
        labelBuilder.addText(align.toUpperCase());
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 5;
        labelPara.dispose();
        labelBuilder.dispose();

        // Aligned text
        const builder = new ParagraphBuilder({ textAlign: align });
        builder.pushStyle({ fontSize: 16, color: COLORS.text });
        builder.addText(sampleText);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 20;
        para.dispose();
        builder.dispose();
    }

    return currentY - y;
}

// ============================================================================
// Demo: Text Decorations
// ============================================================================
function renderDecorations(x, y, width) {
    const builder = new ParagraphBuilder({ textAlign: 'left' });

    // Title
    builder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    builder.addText('Text Decorations\n\n');
    builder.pop();

    // Underline
    builder.pushStyle({ fontSize: 20, color: COLORS.text, decoration: 'underline' });
    builder.addText('Underlined text');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText(' - useful for links\n\n');
    builder.pop();

    // Line-through (strikethrough)
    builder.pushStyle({ fontSize: 20, color: COLORS.text, decoration: 'line-through' });
    builder.addText('Strikethrough text');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText(' - for deleted content\n\n');
    builder.pop();

    // Overline
    builder.pushStyle({ fontSize: 20, color: COLORS.text, decoration: 'overline' });
    builder.addText('Overlined text');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText(' - less common\n\n');
    builder.pop();

    // Colored decoration
    builder.pushStyle({
        fontSize: 20,
        color: COLORS.text,
        decoration: 'underline',
        decorationColor: COLORS.red
    });
    builder.addText('Colored underline');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText(' - for emphasis\n\n');
    builder.pop();

    // Letter spacing
    builder.pushStyle({ fontSize: 20, color: COLORS.text, letterSpacing: 5 });
    builder.addText('WIDE LETTER SPACING');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText('\n\n');
    builder.pop();

    // Background color
    builder.pushStyle({
        fontSize: 20,
        color: COLORS.background,
        backgroundColor: COLORS.yellow
    });
    builder.addText(' Highlighted text ');
    builder.pop();

    builder.pushStyle({ fontSize: 20, color: COLORS.textDim });
    builder.addText(' - with background color');
    builder.pop();

    const paragraph = builder.build();
    paragraph.layout(width);
    paragraph.paint(x, y);

    const height = paragraph.height;
    paragraph.dispose();
    builder.dispose();

    return height;
}

// ============================================================================
// Demo: Rich Text (mixed styles in one paragraph)
// ============================================================================
function renderRichText(x, y, width) {
    const builder = new ParagraphBuilder({ textAlign: 'left', lineHeight: 1.4 });

    // Title
    builder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    builder.addText('Rich Text Example\n\n');
    builder.pop();

    // Article-style paragraph
    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText('In the world of ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.accent, bold: true });
    builder.addText('computer graphics');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(', rendering text is surprisingly complex. Libraries like ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.purple, italic: true });
    builder.addText('Skia');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(' provide powerful ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text, decoration: 'underline' });
    builder.addText('text shaping');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(' and ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text, decoration: 'underline' });
    builder.addText('layout');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(' capabilities that handle ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.orange, bold: true });
    builder.addText('complex scripts');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(', ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.green, bold: true });
    builder.addText('bidirectional text');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText(', and ');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.red, bold: true });
    builder.addText('rich formatting');
    builder.pop();

    builder.pushStyle({ fontSize: 18, color: COLORS.text });
    builder.addText('.\n\n');
    builder.pop();

    // Quote
    builder.pushStyle({ fontSize: 16, color: COLORS.textDim, italic: true });
    builder.addText('"Typography is the craft of endowing human language with a durable visual form."\n');
    builder.pop();

    builder.pushStyle({ fontSize: 14, color: COLORS.accent });
    builder.addText('    \u2014 Robert Bringhurst');
    builder.pop();

    const paragraph = builder.build();
    paragraph.layout(width);
    paragraph.paint(x, y);

    const height = paragraph.height;
    paragraph.dispose();
    builder.dispose();

    return height;
}

// ============================================================================
// Demo: Truncation with ellipsis
// ============================================================================
function renderTruncation(x, y, width) {
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Text Truncation');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 20;
    titlePara.dispose();
    titleBuilder.dispose();

    const longText = 'This is a very long text that will be truncated after a certain number of lines. The ParagraphBuilder supports setting a maximum line count with an ellipsis character to indicate that the text has been cut off.';

    for (let maxLines = 1; maxLines <= 4; maxLines++) {
        // Label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 14, color: COLORS.textDim, bold: true });
        labelBuilder.addText(`MAX ${maxLines} LINE${maxLines > 1 ? 'S' : ''}`);
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 5;
        labelPara.dispose();
        labelBuilder.dispose();

        // Truncated text
        const builder = new ParagraphBuilder({
            textAlign: 'left',
            maxLines: maxLines,
            ellipsis: '...'
        });
        builder.pushStyle({ fontSize: 16, color: COLORS.text });
        builder.addText(longText);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 15;
        para.dispose();
        builder.dispose();
    }

    return currentY - y;
}

// ============================================================================
// Demo: Line Metrics
// ============================================================================
function renderLineMetrics(x, y, width) {
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Line Metrics');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 20;
    titlePara.dispose();
    titleBuilder.dispose();

    // Create a multi-line paragraph
    const builder = new ParagraphBuilder({ textAlign: 'left', lineHeight: 1.3 });
    builder.pushStyle({ fontSize: 20, color: COLORS.text });
    builder.addText('Line 1: The quick brown fox\n');
    builder.addText('Line 2: jumps over the lazy dog\n');
    builder.addText('Line 3: Pack my box with five dozen liquor jugs');
    const para = builder.build();
    para.layout(width);

    // Draw line backgrounds
    const metrics = para.getLineMetrics();
    const lineColors = [COLORS.red, COLORS.green, COLORS.blue];

    for (let i = 0; i < metrics.length; i++) {
        const m = metrics[i];
        ctx.fillStyle = lineColors[i % lineColors.length] + '33'; // Add alpha
        ctx.fillRect(x + m.left, currentY + m.ascent, m.width, m.height);
    }

    // Draw the text
    para.paint(x, currentY);
    currentY += para.height + 20;

    // Show metrics info
    const infoBuilder = new ParagraphBuilder({ textAlign: 'left' });
    infoBuilder.pushStyle({ fontSize: 14, color: COLORS.textDim });
    infoBuilder.addText(`Paragraph Metrics:\n`);
    infoBuilder.addText(`  Total Height: ${para.height.toFixed(1)}px\n`);
    infoBuilder.addText(`  Min Width: ${para.minIntrinsicWidth.toFixed(1)}px\n`);
    infoBuilder.addText(`  Max Width: ${para.maxIntrinsicWidth.toFixed(1)}px\n`);
    infoBuilder.addText(`  Longest Line: ${para.longestLine.toFixed(1)}px\n`);
    infoBuilder.addText(`  Line Count: ${para.lineCount}\n\n`);

    for (let i = 0; i < metrics.length; i++) {
        const m = metrics[i];
        infoBuilder.addText(`Line ${i + 1}: height=${m.height.toFixed(1)}, width=${m.width.toFixed(1)}, chars=${m.startIndex}-${m.endIndex}\n`);
    }

    const infoPara = infoBuilder.build();
    infoPara.layout(width);
    infoPara.paint(x, currentY);
    currentY += infoPara.height;

    para.dispose();
    builder.dispose();
    infoPara.dispose();
    infoBuilder.dispose();

    return currentY - y;
}

// ============================================================================
// Demo: Font Families (System Fonts)
// ============================================================================
function renderCustomFonts(x, y, width) {
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Font Families');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 10;
    titlePara.dispose();
    titleBuilder.dispose();

    // Custom bundled fonts section
    const customSubtitle = new ParagraphBuilder({ textAlign: 'left' });
    customSubtitle.pushStyle({ fontSize: 14, color: COLORS.orange, bold: true });
    customSubtitle.addText('Custom Bundled Fonts (loaded via registerFont)');
    const customSubPara = customSubtitle.build();
    customSubPara.layout(width);
    customSubPara.paint(x, currentY);
    currentY += customSubPara.height + 10;
    customSubPara.dispose();
    customSubtitle.dispose();

    // Custom bundled fonts
    const bundledFonts = [
        { name: 'Roboto', style: 'Sans-serif (Google)' },
        { name: 'Droid Sans', style: 'Sans-serif (Android)' },
        { name: 'Akronim', style: 'Display (Decorative)' },
        { name: 'Inconsolata', style: 'Monospace (Coding)' },
        { name: 'Source Code Pro', style: 'Monospace (Adobe)' },
    ];

    const sampleText = 'The quick brown fox jumps over the lazy dog.';

    for (const font of bundledFonts) {
        // Font name and style label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 11, color: COLORS.accent });
        labelBuilder.addText(font.name);
        labelBuilder.pop();
        labelBuilder.pushStyle({ fontSize: 11, color: COLORS.textDim });
        labelBuilder.addText(' — ' + font.style);
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 2;
        labelPara.dispose();
        labelBuilder.dispose();

        // Sample text in font
        const builder = new ParagraphBuilder({ textAlign: 'left' });
        builder.pushStyle({ fontFamily: font.name, fontSize: 20, color: COLORS.text });
        builder.addText(sampleText);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 10;
        para.dispose();
        builder.dispose();
    }

    currentY += 15;

    // System fonts section
    const subtitleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    subtitleBuilder.pushStyle({ fontSize: 14, color: COLORS.blue, bold: true });
    subtitleBuilder.addText('System Fonts (platform-native)');
    const subtitlePara = subtitleBuilder.build();
    subtitlePara.layout(width);
    subtitlePara.paint(x, currentY);
    currentY += subtitlePara.height + 10;
    subtitlePara.dispose();
    subtitleBuilder.dispose();

    // System fonts on macOS (fewer to fit screen)
    const systemFonts = [
        { name: 'Helvetica Neue', style: 'Sans-serif (Swiss)' },
        { name: 'Avenir', style: 'Sans-serif (Geometric)' },
        { name: 'Times New Roman', style: 'Serif (Old Style)' },
        { name: 'Georgia', style: 'Serif (Transitional)' },
        { name: 'Menlo', style: 'Monospace (Coding)' },
        { name: 'American Typewriter', style: 'Slab Serif' },
    ];

    for (const font of systemFonts) {
        // Font name and style label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 11, color: COLORS.accent });
        labelBuilder.addText(font.name);
        labelBuilder.pop();
        labelBuilder.pushStyle({ fontSize: 11, color: COLORS.textDim });
        labelBuilder.addText(' — ' + font.style);
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 2;
        labelPara.dispose();
        labelBuilder.dispose();

        // Sample text in font
        const builder = new ParagraphBuilder({ textAlign: 'left' });
        builder.pushStyle({ fontFamily: font.name, fontSize: 20, color: COLORS.text });
        builder.addText(sampleText);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 12;
        para.dispose();
        builder.dispose();
    }

    return currentY - y;
}

// ============================================================================
// Demo: Emoji Rendering
// ============================================================================
function renderEmoji(x, y, width) {
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Emoji Rendering');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 20;
    titlePara.dispose();
    titleBuilder.dispose();

    // Common emoji
    const emojiSections = [
        { label: 'Faces', text: '😀 😃 😄 😁 😆 😅 🤣 😂 🙂 😊 😇 🥰 😍 🤩 😘 😗' },
        { label: 'Gestures', text: '👋 🤚 🖐️ ✋ 🖖 👌 🤌 🤏 ✌️ 🤞 🤟 🤘 🤙 👈 👉 👆' },
        { label: 'Animals', text: '🐶 🐱 🐭 🐹 🐰 🦊 🐻 🐼 🐨 🐯 🦁 🐮 🐷 🐸 🐵 🐔' },
        { label: 'Food', text: '🍎 🍐 🍊 🍋 🍌 🍉 🍇 🍓 🫐 🍈 🍒 🍑 🥭 🍍 🥥 🥝' },
        { label: 'Travel', text: '🚗 🚕 🚙 🚌 🚎 🏎️ 🚓 🚑 🚒 🚐 🛻 🚚 🚛 🚜 🏍️ 🛵' },
        { label: 'Flags', text: '🏳️ 🏴 🏁 🚩 🏳️‍🌈 🏳️‍⚧️ 🇺🇸 🇬🇧 🇫🇷 🇩🇪 🇯🇵 🇨🇳 🇰🇷 🇧🇷 🇮🇳 🇷🇺' },
        { label: 'Symbols', text: '❤️ 🧡 💛 💚 💙 💜 🖤 🤍 🤎 💔 ❣️ 💕 💞 💓 💗 💖' },
        { label: 'Weather', text: '☀️ 🌤️ ⛅ 🌥️ ☁️ 🌦️ 🌧️ ⛈️ 🌩️ 🌨️ ❄️ 🌬️ 💨 🌪️ 🌈 ⚡' },
    ];

    for (const section of emojiSections) {
        // Label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 12, color: COLORS.textDim });
        labelBuilder.addText(section.label);
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 2;
        labelPara.dispose();
        labelBuilder.dispose();

        // Emoji text (uses Apple Color Emoji on macOS)
        const builder = new ParagraphBuilder({ textAlign: 'left' });
        builder.pushStyle({ fontFamily: 'Apple Color Emoji', fontSize: 24, color: COLORS.text });
        builder.addText(section.text);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 10;
        para.dispose();
        builder.dispose();
    }

    // Mixed text with emoji
    currentY += 10;
    const mixedBuilder = new ParagraphBuilder({ textAlign: 'left' });
    mixedBuilder.pushStyle({ fontSize: 14, color: COLORS.textDim, bold: true });
    mixedBuilder.addText('Mixed Text with Emoji:\n');
    mixedBuilder.pop();
    mixedBuilder.pushStyle({ fontSize: 18, color: COLORS.text });
    mixedBuilder.addText('Hello World! 👋 How are you today? 😊 Let\'s code! 💻');
    const mixedPara = mixedBuilder.build();
    mixedPara.layout(width);
    mixedPara.paint(x, currentY);
    currentY += mixedPara.height;
    mixedPara.dispose();
    mixedBuilder.dispose();

    return currentY - y;
}

// ============================================================================
// Demo: Multilingual Text
// ============================================================================
function renderMultilingual(x, y, width) {
    let currentY = y;

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Multilingual Text');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 20;
    titlePara.dispose();
    titleBuilder.dispose();

    // Multilingual samples using system fonts
    const languages = [
        { label: 'English', text: 'The quick brown fox jumps over the lazy dog.', font: 'Helvetica' },
        { label: 'Arabic (العربية)', text: 'الحروف العربية جميلة جدا. مرحبا بكم في عالم الخطوط.', font: 'Geeza Pro', rtl: true },
        { label: 'Hebrew (עברית)', text: 'שלום עולם! זוהי דוגמה לטקסט בעברית.', font: 'Arial Hebrew', rtl: true },
        { label: 'Chinese (中文)', text: '中文是世界上最古老的书写系统之一。你好世界！', font: 'PingFang SC' },
        { label: 'Japanese (日本語)', text: 'こんにちは世界！日本語のテキストです。美しい文字。', font: 'Hiragino Sans' },
        { label: 'Korean (한국어)', text: '안녕하세요 세계! 한글은 아름다운 문자입니다.', font: 'Apple SD Gothic Neo' },
        { label: 'Thai (ไทย)', text: 'สวัสดีโลก! นี่คือข้อความภาษาไทย ภาษาไทยสวยงามมาก', font: 'Thonburi' },
        { label: 'Hindi (हिन्दी)', text: 'नमस्ते दुनिया! यह हिंदी में एक उदाहरण पाठ है।', font: 'Kohinoor Devanagari' },
        { label: 'Greek (Ελληνικά)', text: 'Γειά σου κόσμε! Αυτό είναι ελληνικό κείμενο.', font: 'Helvetica' },
        { label: 'Russian (Русский)', text: 'Привет мир! Это пример текста на русском языке.', font: 'Helvetica' },
    ];

    for (const lang of languages) {
        // Language label
        const labelBuilder = new ParagraphBuilder({ textAlign: 'left' });
        labelBuilder.pushStyle({ fontSize: 12, color: COLORS.accent });
        labelBuilder.addText(lang.label);
        const labelPara = labelBuilder.build();
        labelPara.layout(width);
        labelPara.paint(x, currentY);
        currentY += labelPara.height + 2;
        labelPara.dispose();
        labelBuilder.dispose();

        // Text in native script
        const align = lang.rtl ? 'right' : 'left';
        const builder = new ParagraphBuilder({ textAlign: align });
        builder.pushStyle({ fontFamily: lang.font, fontSize: 20, color: COLORS.text });
        builder.addText(lang.text);
        const para = builder.build();
        para.layout(width);
        para.paint(x, currentY);
        currentY += para.height + 12;
        para.dispose();
        builder.dispose();
    }

    return currentY - y;
}

// ============================================================================
// Demo: Font Explorer
// ============================================================================
function renderFontExplorer(x, y, width) {
    // Initialize font list on first render
    if (!fontExplorerState.initialized) {
        console.log('Enumerating system fonts...');
        fontExplorerState.fonts = FontManager.enumerateFamilies();
        console.log(`Found ${fontExplorerState.fonts.length} font families`);
        fontExplorerState.initialized = true;
    }

    let currentY = y;
    const fonts = fontExplorerState.fonts;
    const selectedFont = fonts[fontExplorerState.selectedIndex] || 'sans-serif';

    // Title
    const titleBuilder = new ParagraphBuilder({ textAlign: 'left' });
    titleBuilder.pushStyle({ fontSize: 28, color: COLORS.accent, bold: true });
    titleBuilder.addText('Font Explorer');
    const titlePara = titleBuilder.build();
    titlePara.layout(width);
    titlePara.paint(x, currentY);
    currentY += titlePara.height + 5;
    titlePara.dispose();
    titleBuilder.dispose();

    // Instructions
    const instrBuilder = new ParagraphBuilder({ textAlign: 'left' });
    instrBuilder.pushStyle({ fontSize: 12, color: COLORS.textDim });
    instrBuilder.addText('Use UP/DOWN arrows or W/S to navigate fonts  |  +/- to change size  |  ' + fonts.length + ' fonts available');
    const instrPara = instrBuilder.build();
    instrPara.layout(width);
    instrPara.paint(x, currentY);
    currentY += instrPara.height + 15;
    instrPara.dispose();
    instrBuilder.dispose();

    // Preview area
    const previewHeight = 120;
    ctx.fillStyle = COLORS.panel;
    ctx.fillRect(x - 10, currentY - 5, width + 20, previewHeight);

    // Selected font name
    const fontNameBuilder = new ParagraphBuilder({ textAlign: 'left' });
    fontNameBuilder.pushStyle({ fontSize: 14, color: COLORS.accent, bold: true });
    fontNameBuilder.addText(selectedFont);
    fontNameBuilder.pop();
    fontNameBuilder.pushStyle({ fontSize: 14, color: COLORS.textDim });
    fontNameBuilder.addText(` (${fontExplorerState.fontSize}pt)`);
    const fontNamePara = fontNameBuilder.build();
    fontNamePara.layout(width);
    fontNamePara.paint(x, currentY);
    currentY += fontNamePara.height + 8;
    fontNamePara.dispose();
    fontNameBuilder.dispose();

    // Preview text in selected font
    const previewBuilder = new ParagraphBuilder({ textAlign: 'left' });
    previewBuilder.pushStyle({
        fontFamily: selectedFont,
        fontSize: fontExplorerState.fontSize,
        color: COLORS.text
    });
    previewBuilder.addText(fontExplorerState.previewText);
    const previewPara = previewBuilder.build();
    previewPara.layout(width);
    previewPara.paint(x, currentY);
    currentY += Math.min(previewPara.height, 70) + 10;
    previewPara.dispose();
    previewBuilder.dispose();

    currentY = y + 170; // Fixed position after preview

    // Font list header
    const listHeaderBuilder = new ParagraphBuilder({ textAlign: 'left' });
    listHeaderBuilder.pushStyle({ fontSize: 12, color: COLORS.textDim, bold: true });
    listHeaderBuilder.addText(`FONT LIST (${fontExplorerState.selectedIndex + 1}/${fonts.length})`);
    const listHeaderPara = listHeaderBuilder.build();
    listHeaderPara.layout(width);
    listHeaderPara.paint(x, currentY);
    currentY += listHeaderPara.height + 8;
    listHeaderPara.dispose();
    listHeaderBuilder.dispose();

    // Font list (show ~15 fonts at a time)
    const listItemHeight = 28;
    const visibleCount = 12;
    const listHeight = visibleCount * listItemHeight;

    // Adjust scroll offset to keep selected item visible
    if (fontExplorerState.selectedIndex < fontExplorerState.scrollOffset) {
        fontExplorerState.scrollOffset = fontExplorerState.selectedIndex;
    } else if (fontExplorerState.selectedIndex >= fontExplorerState.scrollOffset + visibleCount) {
        fontExplorerState.scrollOffset = fontExplorerState.selectedIndex - visibleCount + 1;
    }

    // Draw font list background
    ctx.fillStyle = '#0a0a15';
    ctx.fillRect(x - 5, currentY - 2, width + 10, listHeight + 4);

    // Draw visible fonts
    for (let i = 0; i < visibleCount && fontExplorerState.scrollOffset + i < fonts.length; i++) {
        const fontIndex = fontExplorerState.scrollOffset + i;
        const fontName = fonts[fontIndex];
        const isSelected = fontIndex === fontExplorerState.selectedIndex;
        const itemY = currentY + i * listItemHeight;

        // Selection highlight
        if (isSelected) {
            ctx.fillStyle = COLORS.accent + '40';
            ctx.fillRect(x - 5, itemY - 2, width + 10, listItemHeight);
        }

        // Font name in its own font
        const itemBuilder = new ParagraphBuilder({ textAlign: 'left' });
        const itemColor = isSelected ? COLORS.accent : COLORS.text;
        itemBuilder.pushStyle({
            fontFamily: fontName,
            fontSize: 16,
            color: itemColor,
            bold: isSelected
        });
        itemBuilder.addText(fontName);
        const itemPara = itemBuilder.build();
        itemPara.layout(width - 20);
        itemPara.paint(x, itemY);
        itemPara.dispose();
        itemBuilder.dispose();
    }

    currentY += listHeight + 10;

    // Scrollbar
    if (fonts.length > visibleCount) {
        const scrollbarX = x + width + 2;
        const scrollbarHeight = listHeight;
        const thumbHeight = Math.max(20, (visibleCount / fonts.length) * scrollbarHeight);
        const thumbY = (fontExplorerState.scrollOffset / (fonts.length - visibleCount)) * (scrollbarHeight - thumbHeight);

        ctx.fillStyle = '#333';
        ctx.fillRect(scrollbarX, currentY - listHeight - 10, 4, scrollbarHeight);
        ctx.fillStyle = COLORS.accent;
        ctx.fillRect(scrollbarX, currentY - listHeight - 10 + thumbY, 4, thumbHeight);
    }

    return currentY - y;
}

// ============================================================================
// Main rendering
// ============================================================================
function draw() {
    const gameWidth = ctx.canvas.width;
    const gameHeight = ctx.canvas.height;

    // Clear background
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, gameWidth, gameHeight);

    // Draw header
    ctx.fillStyle = COLORS.panel;
    ctx.fillRect(0, 0, gameWidth, 60);

    ctx.font = 'bold 24px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = COLORS.accent;
    ctx.fillText('ParagraphBuilder Demo', 20, 40);

    ctx.font = '16px sans-serif';
    ctx.textAlign = 'right';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText(`Demo ${currentDemo + 1}/${demos.length}: ${demos[currentDemo].name}`, gameWidth - 20, 40);

    // Draw navigation hint
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('Click or press SPACE to cycle demos  |  Press R to reload', gameWidth / 2, gameHeight - 20);

    // Draw current demo
    const padding = 40;
    const contentWidth = Math.min(gameWidth - padding * 2, 700);
    const contentX = (gameWidth - contentWidth) / 2;

    demos[currentDemo].render(contentX, 80, contentWidth);
}

function gameLoop(timestamp) {
    draw();
    requestAnimationFrame(gameLoop);
}

// Event handlers
canvas.addEventListener('click', () => {
    currentDemo = (currentDemo + 1) % demos.length;
});

canvas.addEventListener('keydown', (event) => {
    // Font Explorer specific controls
    if (demos[currentDemo].name === 'Font Explorer') {
        const fonts = fontExplorerState.fonts;
        if (event.key === 'ArrowUp' || event.key === 'w' || event.key === 'W') {
            fontExplorerState.selectedIndex = Math.max(0, fontExplorerState.selectedIndex - 1);
            return;
        } else if (event.key === 'ArrowDown' || event.key === 's' || event.key === 'S') {
            fontExplorerState.selectedIndex = Math.min(fonts.length - 1, fontExplorerState.selectedIndex + 1);
            return;
        } else if (event.key === 'PageUp') {
            fontExplorerState.selectedIndex = Math.max(0, fontExplorerState.selectedIndex - 10);
            return;
        } else if (event.key === 'PageDown') {
            fontExplorerState.selectedIndex = Math.min(fonts.length - 1, fontExplorerState.selectedIndex + 10);
            return;
        } else if (event.key === '+' || event.key === '=') {
            fontExplorerState.fontSize = Math.min(72, fontExplorerState.fontSize + 4);
            return;
        } else if (event.key === '-' || event.key === '_') {
            fontExplorerState.fontSize = Math.max(12, fontExplorerState.fontSize - 4);
            return;
        } else if (event.key === 'Home') {
            fontExplorerState.selectedIndex = 0;
            return;
        } else if (event.key === 'End') {
            fontExplorerState.selectedIndex = fonts.length - 1;
            return;
        }
    }

    // Global demo navigation
    if (event.key === ' ') {
        currentDemo = (currentDemo + 1) % demos.length;
    } else if (event.key === 'ArrowRight') {
        currentDemo = (currentDemo + 1) % demos.length;
    } else if (event.key === 'ArrowLeft') {
        currentDemo = (currentDemo - 1 + demos.length) % demos.length;
    }
});

// Start
console.log('Font Rendering Demo starting...');
console.log('ParagraphBuilder and Paragraph classes available:', typeof ParagraphBuilder !== 'undefined');

// Register custom fonts before starting
registerFonts();

requestAnimationFrame(gameLoop);
