// context_menu.js - MGFX native popup menu adapter for litegraph
// Replaces DOM-based LiteGraph.ContextMenu with MGFX's native PopupMenu

(function(global) {
    'use strict';

    // Store for captured submenu items during pre-build phase
    let capturedSubmenuItems = null;
    let isCapturingSubmenu = false;

    /**
     * ContextMenu adapter that uses MGFX's native PopupMenu
     * Supports nested submenus via MGFX's native submenu feature
     */
    function ContextMenu(values, options) {
        options = options || {};

        // If we're in capture mode, just store the values and return
        if (isCapturingSubmenu) {
            capturedSubmenuItems = { values: values, options: options };
            return;
        }

        this.options = options;
        this.values = values || [];
        this.lock = false;
        this.current_submenu = null;
        this.parentMenu = options.parentMenu || null;

        // Link to parent
        if (this.parentMenu) {
            this.parentMenu.lock = true;
            this.parentMenu.current_submenu = this;
        }

        // Store callback for later invocation
        this.callback = options.callback;
        this.ignoreItemCallbacks = options.ignore_item_callbacks;

        // Create MGFX PopupMenu and build it recursively
        this.menu = new PopupMenu(options.title || '');
        this.itemMap = [];
        this.submenuCallbacks = new Map(); // Store callbacks for submenu items

        // Build menu items (including submenus)
        this._buildMenu(values, options);

        // Show menu at event position
        const x = options.event ? (options.event.clientX || options.event.x || 0) : (options.left || 0);
        const y = options.event ? (options.event.clientY || options.event.y || 0) : (options.top || 0);

        // Show menu and handle result
        const result = this.menu.show(x, y);

        // Handle selection
        if (result.index >= 0) {
            this._handleSelection(result.index, result.tag);
        }

        // Cleanup
        if (this.parentMenu) {
            this.parentMenu.lock = false;
            this.parentMenu.current_submenu = null;
        }
    }

    // Try to capture submenu items by calling a callback
    ContextMenu.prototype._captureSubmenuItems = function(callback, value, options) {
        if (!callback) return null;

        // Temporarily enable capture mode
        isCapturingSubmenu = true;
        capturedSubmenuItems = null;

        try {
            // Call the callback - it will try to create a new ContextMenu
            // which we intercept and capture the items
            callback.call(this, value, options, options.event, this, options.node);
        } catch (e) {
            // Callback might fail, that's ok
        }

        isCapturingSubmenu = false;

        const captured = capturedSubmenuItems;
        capturedSubmenuItems = null;
        return captured;
    };

    ContextMenu.prototype._buildMenu = function(values, options) {
        this.itemMap = [];
        let itemIndex = 0;

        for (let i = 0; i < values.length; i++) {
            const value = values[i];

            if (value === null) {
                this.menu.addSeparator();
                continue;
            }

            let content, disabled = false, hasSubmenu = false, submenuData = null, callback = null;

            if (typeof value === 'string') {
                content = value;
            } else if (value && typeof value === 'object') {
                content = value.content || value.title || String(value);
                disabled = !!value.disabled;
                hasSubmenu = !!(value.has_submenu || value.submenu);
                submenuData = value.submenu;
                callback = value.callback;
            } else {
                content = String(value);
            }

            // Handle submenu with static options
            if (hasSubmenu && submenuData && submenuData.options && submenuData.options.length > 0) {
                const submenu = new PopupMenu();
                this._buildSubmenuRecursive(submenu, submenuData.options, submenuData.callback || this.callback, options);

                this.itemMap[itemIndex] = {
                    value: value,
                    content: content,
                    isSubmenu: true
                };

                this.menu.addSubmenu(content, submenu, itemIndex);
                itemIndex++;
            }
            // Handle submenu with dynamic content (callback-based)
            else if (hasSubmenu && callback) {
                // Try to capture submenu items by calling the callback
                const captured = this._captureSubmenuItems(callback, value, options);

                if (captured && captured.values && captured.values.length > 0) {
                    // Successfully captured submenu items - build native submenu
                    const submenu = new PopupMenu(captured.options.title || '');
                    this._buildSubmenuRecursive(submenu, captured.values, captured.options.callback || this.callback, captured.options);

                    this.itemMap[itemIndex] = {
                        value: value,
                        content: content,
                        isSubmenu: true
                    };

                    this.menu.addSubmenu(content, submenu, itemIndex);
                    itemIndex++;
                } else {
                    // Couldn't capture - fall back to regular item that triggers callback
                    let flags = disabled ? MenuItemFlags.Disabled : 0;
                    this.menu.addItem(content, itemIndex, flags);

                    this.itemMap[itemIndex] = {
                        value: value,
                        content: content,
                        disabled: disabled,
                        hasSubmenu: true,
                        callback: callback
                    };
                    this.submenuCallbacks.set(itemIndex, { callback, value, options });
                    itemIndex++;
                }
            }
            // Regular item
            else {
                let flags = disabled ? MenuItemFlags.Disabled : 0;
                this.menu.addItem(content, itemIndex, flags);

                this.itemMap[itemIndex] = {
                    value: value,
                    content: content,
                    disabled: disabled,
                    callback: callback
                };
                itemIndex++;
            }
        }
    };

    ContextMenu.prototype._buildSubmenuRecursive = function(submenu, values, parentCallback, parentOptions) {
        let itemIndex = 0;

        for (let i = 0; i < values.length; i++) {
            const value = values[i];

            if (value === null) {
                submenu.addSeparator();
                continue;
            }

            let content, disabled = false, hasSubmenu = false, submenuData = null, callback = null;

            if (typeof value === 'string') {
                content = value;
            } else if (value && typeof value === 'object') {
                content = value.content || value.title || String(value);
                disabled = !!value.disabled;
                hasSubmenu = !!(value.has_submenu || value.submenu);
                submenuData = value.submenu;
                callback = value.callback;
            } else {
                content = String(value);
            }

            // Handle nested submenu
            if (hasSubmenu && submenuData && submenuData.options && submenuData.options.length > 0) {
                const nestedSubmenu = new PopupMenu();
                this._buildSubmenuRecursive(nestedSubmenu, submenuData.options, submenuData.callback || parentCallback, parentOptions);
                submenu.addSubmenu(content, nestedSubmenu, itemIndex);
                itemIndex++;
            }
            // Handle callback-based submenu
            else if (hasSubmenu && callback) {
                const captured = this._captureSubmenuItems(callback, value, parentOptions);
                if (captured && captured.values && captured.values.length > 0) {
                    const nestedSubmenu = new PopupMenu(captured.options.title || '');
                    this._buildSubmenuRecursive(nestedSubmenu, captured.values, captured.options.callback || parentCallback, captured.options);
                    submenu.addSubmenu(content, nestedSubmenu, itemIndex);
                } else {
                    let flags = disabled ? MenuItemFlags.Disabled : 0;
                    submenu.addItem(content, itemIndex, flags);
                }
                itemIndex++;
            }
            // Regular item
            else {
                let flags = disabled ? MenuItemFlags.Disabled : 0;
                submenu.addItem(content, itemIndex, flags);
                itemIndex++;
            }
        }
    };

    ContextMenu.prototype._handleSelection = function(index, tag) {
        // Find the item - could be in main menu or submenu
        const item = this.itemMap[index];
        if (!item) {
            // Selection might be from a submenu - use tag to find callback
            // For now, just use the global callback
            if (this.callback) {
                // Try to find the value from the original values array
                this.callback.call(this, { content: "selected" }, this.options, this.options.event, this, this.options.node);
            }
            return;
        }

        if (item.isSubmenu) {
            return; // Submenu selection handled by native menu
        }

        // Check if this was a fallback submenu item
        if (item.hasSubmenu && this.submenuCallbacks.has(index)) {
            const { callback, value, options } = this.submenuCallbacks.get(index);
            if (callback) {
                callback.call(this, value, options, options.event, this, options.node);
            }
            return;
        }

        this._executeCallback(item.value, item.callback);
    };

    ContextMenu.prototype._executeCallback = function(value, itemCallback) {
        let callback = null;
        if (!this.ignoreItemCallbacks && itemCallback) {
            callback = itemCallback;
        } else if (!this.ignoreItemCallbacks && value && value.callback) {
            callback = value.callback;
        } else if (this.callback) {
            callback = this.callback;
        }

        if (callback) {
            callback.call(this, value, this.options, this.options.event, this, this.options.node);
        }
    };

    ContextMenu.prototype.addItem = function(name, value, options) {
        options = options || {};
        let flags = options.disabled ? MenuItemFlags.Disabled : 0;
        const index = this.itemMap.length;
        this.menu.addItem(name, index, flags);

        this.itemMap[index] = {
            value: value,
            content: name,
            disabled: options.disabled,
            hasSubmenu: options.has_submenu,
            callback: options.callback
        };

        return { element: null };
    };

    ContextMenu.prototype.close = function(e, ignore_parent_menu) {
        if (this.parentMenu) {
            this.parentMenu.lock = false;
            this.parentMenu.current_submenu = null;
        }
    };

    ContextMenu.prototype.getTopMenu = function() {
        if (this.parentMenu) {
            return this.parentMenu.getTopMenu();
        }
        return this;
    };

    ContextMenu.prototype.getFirstEvent = function() {
        if (this.parentMenu) {
            return this.parentMenu.getFirstEvent();
        }
        return this.options.event;
    };

    // Static methods
    ContextMenu.trigger = function(element, event_name, params, origin) {};
    ContextMenu.isCursorOverElement = function(event, element) { return false; };

    // Export
    global.MGFXContextMenu = ContextMenu;

})(globalThis);
