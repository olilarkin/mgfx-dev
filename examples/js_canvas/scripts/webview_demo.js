// WebView Demo
// Demonstrates embedding web content in an MGFX window

// Check if WebView is available
if (!mgfx.hasWebView()) {
    console.log('WebView not available - build with MGFX_ENABLE_WEBVIEW=ON');
    // Still show the main canvas
}

// State
let webViewWindow = null;
let webView = null;
let messageCount = 0;

// Main canvas dimensions
const width = ctx.canvas.width;
const height = ctx.canvas.height;

// Draw main window
function draw() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, w, h);

    // Title
    ctx.fillStyle = '#E8E8E8';
    ctx.font = '24px sans-serif';
    ctx.fillText('WebView Demo', 20, 40);

    // Status
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#9E9E9E';

    if (mgfx.hasWebView()) {
        ctx.fillText('WebView support: Available', 20, 70);
    } else {
        ctx.fillStyle = '#FF6B6B';
        ctx.fillText('WebView support: Not available (build with MGFX_ENABLE_WEBVIEW=ON)', 20, 70);
    }

    ctx.fillStyle = '#9E9E9E';
    ctx.fillText('Press W to toggle WebView window', 20, 100);
    ctx.fillText('Messages received from WebView: ' + messageCount, 20, 130);

    if (webViewWindow) {
        ctx.fillStyle = '#4ECDC4';
        ctx.fillText('WebView window is open', 20, 160);
    }

    requestAnimationFrame(draw);
}

// Create WebView window
function openWebViewWindow() {
    if (webViewWindow) return;
    if (!mgfx.hasWebView()) {
        console.log('WebView not available');
        return;
    }

    console.log('Creating WebView window...');

    // Create window
    webViewWindow = mgfx.createWindow({
        title: 'WebView Window',
        width: 500,
        height: 400,
        resizable: true
    });

    if (!webViewWindow) {
        console.error('Failed to create window');
        return;
    }

    // Create WebView attached to window
    webView = new MgfxWebView(webViewWindow, {
        enableDevTools: true
    });

    // Handle messages from WebView
    webView.onMessage((json) => {
        console.log('Message from WebView:', json);
        messageCount++;
        try {
            const data = JSON.parse(json);
            console.log('Parsed:', data);
        } catch (e) {
            // Not JSON, that's ok
        }
    });

    // Load content when ready
    webView.onReady(() => {
        console.log('WebView ready, loading HTML...');
        webView.loadHTML(`
<!DOCTYPE html>
<html>
<head>
    <title>MGFX WebView</title>
    <style>
        body {
            font-family: -apple-system, system-ui, sans-serif;
            display: flex;
            flex-direction: column;
            justify-content: center;
            align-items: center;
            min-height: 100vh;
            margin: 0;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: white;
        }
        .container { text-align: center; padding: 20px; }
        h1 { font-size: 1.8em; margin-bottom: 0.5em; text-shadow: 2px 2px 4px rgba(0,0,0,0.3); }
        p { font-size: 1em; opacity: 0.9; margin: 10px 0; }
        button {
            padding: 12px 24px;
            font-size: 16px;
            border: none;
            border-radius: 8px;
            background: rgba(255,255,255,0.2);
            color: white;
            cursor: pointer;
            margin: 8px;
            transition: all 0.2s;
            backdrop-filter: blur(10px);
        }
        button:hover {
            background: rgba(255,255,255,0.3);
            transform: translateY(-2px);
        }
        #counter {
            font-size: 3em;
            font-weight: bold;
            margin: 20px 0;
            text-shadow: 2px 2px 4px rgba(0,0,0,0.3);
        }
        .info {
            margin-top: 20px;
            padding: 15px;
            background: rgba(0,0,0,0.2);
            border-radius: 8px;
            font-size: 0.9em;
        }
    </style>
</head>
<body>
    <div class="container">
        <h1>Hello from WebView!</h1>
        <p>This is HTML rendered inside an MGFX window</p>
        <div id="counter">0</div>
        <div>
            <button onclick="increment()">+ Increment</button>
            <button onclick="decrement()">- Decrement</button>
        </div>
        <button onclick="sendToApp()">Send to C++/JS</button>
        <div class="info">
            Click "Send to C++/JS" to send the counter value<br>
            to the host application via mgfx.send()
        </div>
    </div>
    <script>
        let count = 0;
        function updateDisplay() {
            document.getElementById('counter').textContent = count;
        }
        function increment() {
            count++;
            updateDisplay();
        }
        function decrement() {
            count--;
            updateDisplay();
        }
        function sendToApp() {
            mgfx.send({ type: 'counter', value: count, timestamp: Date.now() });
        }
    </script>
</body>
</html>
        `);
    });

    webView.onLoaded(() => {
        console.log('WebView content loaded');
    });

    // Render callback (WebView handles its own rendering, but MGFX needs something)
    webViewWindow.setRenderCallback(() => {
        // WebView covers the window
    });

    console.log('WebView window created with ID:', webViewWindow.id);
}

// Close WebView window
function closeWebViewWindow() {
    if (!webViewWindow) return;

    console.log('Closing WebView window');

    if (webView) {
        webView.destroy();
        webView = null;
    }

    webViewWindow.destroy();
    webViewWindow = null;
}

// Toggle WebView window
function toggleWebView() {
    if (webViewWindow && webViewWindow.isValid) {
        closeWebViewWindow();
    } else {
        // Check if window was closed via native button
        if (webViewWindow && !webViewWindow.isValid) {
            webViewWindow = null;
            webView = null;
        }
        openWebViewWindow();
    }
}

// Keyboard handler
canvas.addEventListener('keydown', (e) => {
    const key = e.key.toLowerCase();
    if (key === 'w') {
        toggleWebView();
    }
});

// Start
console.log('WebView Demo');
console.log('Press W to toggle WebView window');
console.log('WebView available:', mgfx.hasWebView());

draw();
