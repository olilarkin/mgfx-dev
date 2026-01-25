// storage.js - In-memory localStorage shim for MGFX
// Provides localStorage API backed by a simple JS object

(function(global) {
    'use strict';

    const storage = {};

    global.localStorage = {
        getItem: function(key) {
            return storage.hasOwnProperty(key) ? storage[key] : null;
        },

        setItem: function(key, value) {
            storage[key] = String(value);
        },

        removeItem: function(key) {
            delete storage[key];
        },

        clear: function() {
            for (const key in storage) {
                if (storage.hasOwnProperty(key)) {
                    delete storage[key];
                }
            }
        },

        get length() {
            return Object.keys(storage).length;
        },

        key: function(index) {
            const keys = Object.keys(storage);
            return index < keys.length ? keys[index] : null;
        }
    };

    // Also provide sessionStorage with the same implementation
    global.sessionStorage = global.localStorage;

})(globalThis);
