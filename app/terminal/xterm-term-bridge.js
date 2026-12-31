/**
 * xterm-term-bridge.js — xterm.js terminal bridge for ios-linuxkit.
 *
 * Drop-in alternative to term.js (Ghostty). Uses the same native bridge API
 * (window.exports / webkit.messageHandlers) so the Obj-C host code doesn't
 * need changes — only the HTML entry point differs (xterm-term.html vs term.html).
 *
 * Build switch: in Terminal.m, load xterm-term.html instead of term.html to use
 * the xterm.js renderer instead of Ghostty WebGL/Canvas2D.
 */

(async () => {
    'use strict';

    window.exports = {
        write() {},
        getSize: () => [0, 0],
        copy: () => false,
        setFocused() {},
        scrollToBottom() {},
        newScrollTop() {},
        updateStyle() {},
        getCharacterSize: () => [0, 0],
        clearScrollback() {},
        setUserGesture() {},
        setAccessibilityEnabled() {},
    };

    const terminalElement = document.getElementById('terminal');
    const { Terminal, FitAddon, WebLinksAddon, LigaturesAddon } = window.xtermModules || {};
    const { CanvasAddon } = window.CanvasAddon || {};
    if (!Terminal || !FitAddon || !WebLinksAddon || !LigaturesAddon) {
        window.__terminalBootstrapLog?.('terminal xterm modules were not loaded');
        return;
    }
    if (!CanvasAddon) {
        window.__terminalBootstrapLog?.('terminal xterm canvas addon was not loaded');
        return;
    }

    const ansiColorNames = [
        'black',
        'red',
        'green',
        'yellow',
        'blue',
        'magenta',
        'cyan',
        'white',
        'brightBlack',
        'brightRed',
        'brightGreen',
        'brightYellow',
        'brightBlue',
        'brightMagenta',
        'brightCyan',
        'brightWhite',
    ];

    // ── Native bridge (same as term.js) ──────────────────────────────────────
    const native = new Proxy({}, {
        get(_, prop) {
            return (...args) => {
                if (!window.webkit?.messageHandlers?.[prop])
                    return;
                let body = null;
                if (args.length == 1)
                    body = args[0];
                else if (args.length > 1)
                    body = args;
                window.webkit.messageHandlers[prop].postMessage(body);
            };
        }
    });

    // ── Style state ──────────────────────────────────────────────────────────
    let styleState = {
        foregroundColor: '#d4d4d4',
        backgroundColor: '#1e1e1e',
        cursorColor: undefined,
        fontSize: 12,
        fontFamily: '"JetBrainsMono Nerd Font Mono", "FiraCode Nerd Font Mono", ui-monospace, "SFMono-Regular", Menlo, Monaco, monospace',
        colorPaletteOverrides: undefined,
        blinkCursor: false,
        cursorShape: 'BLOCK',
    };
    styleState = {...styleState, ...normalizeStyleUpdate(window.__terminalInitialStyle)};
    applyDocumentStyle(styleState);
    await loadConfiguredFont(styleState);

    let resizeFrame = null;
    let pendingScrollSync = false;
    let lastNativeScrollHeight;
    let lastNativeScrollTop;
    let nativeScrollRequest = null;
    let oldProps = {};
    let xtermAppActive = null;
    let selectionAnchor = null;
    let touchGesture = null;
    let glideFrame = null;
    let settleTimer = null;

    // ── Terminal setup ────────────────────────────────────────────────────────
    const term = new Terminal({
        cols: 80,
        rows: 24,
        fontSize: styleState.fontSize,
        fontFamily: styleState.fontFamily,
        theme: {
            foreground: styleState.foregroundColor,
            background: styleState.backgroundColor,
            cursor: styleState.cursorColor || styleState.foregroundColor,
            cursorAccent: styleState.backgroundColor,
        },
        cursorBlink: styleState.blinkCursor,
        cursorStyle: cursorStyleForXterm(styleState.cursorShape),
        allowTransparency: true,
        scrollback: 10000,
        convertEol: false,
        disableStdin: true,  // iOS handles text input natively
        allowProposedApi: true,
        overviewRuler: {width: 0},
        smoothScrollDuration: 0,
        windowsMode: false,
    });

    const fitAddon = new FitAddon();
    term.loadAddon(new CanvasAddon());
    term.loadAddon(fitAddon);
    term.loadAddon(new WebLinksAddon());

    term.onData((data) => {
        native.sendInput(data);
        syncApplicationCursor();
    });
    term.onResize(() => {
        native.resize();
        scheduleScrollSync();
    });
    term.onScroll(scheduleScrollSync);
    term.onCursorMove(syncApplicationCursor);
    term.onSelectionChange(() => native.selectionChanged(term.getSelection()));

    term.open(terminalElement);
    installNativeFocusAdapter();
    installLigatures();
    disableWebTextInput();
    installFocusBridge();
    fitAddon.fit();
    syncApplicationCursor();
    scheduleScrollSync();

    // ── Resize handling ──────────────────────────────────────────────────────
    function fitTerminal() {
        if (resizeFrame !== null)
            return;
        resizeFrame = requestAnimationFrame(() => {
            resizeFrame = null;
            fitAddon.fit();
            // The glyph atlas is built for the pixel density seen when the
            // terminal opened (1x while the web view was still offscreen);
            // WKWebView sends no DPR change, so rebuild it when the density
            // differs from the one the atlas was drawn at.
            if (window.devicePixelRatio !== fitTerminal.atlasRatio) {
                fitTerminal.atlasRatio = window.devicePixelRatio;
                term.clearTextureAtlas?.();
                term.refresh(0, term.rows - 1);
            }
            native.resize();
            scheduleScrollSync();
        });
    }

    const ro = new ResizeObserver(() => fitTerminal());
    ro.observe(terminalElement);

    // ── Exports (native → JS) ────────────────────────────────────────────────
    function latin1StringToBytes(str) {
        const bytes = new Uint8Array(str.length);
        for (let i = 0; i < str.length; i++) {
            bytes[i] = str.charCodeAt(i) & 0xff;
        }
        return bytes;
    }

    window.exports = {
        write(data) {
            const bytes = typeof data === 'string' ? latin1StringToBytes(data) : new Uint8Array(data);
            term.write(bytes, scheduleScrollSync);
            if (bytes.includes(0x1b))
                syncApplicationCursor();
        },
        getSize() {
            return [term.cols, term.rows];
        },
        copy() {
            return term.getSelection();
        },
        beginSelection(x, y) {
            if (touchGesture)
                touchGesture.selecting = true;
            selectionAnchor = selectionCell(x, y);
            if (selectionAnchor)
                term.select(selectionAnchor.col, selectionAnchor.row, 1);
        },
        extendSelection(x, y) {
            const end = selectionCell(x, y);
            if (!selectionAnchor || !end)
                return;
            const a = selectionAnchor.row * term.cols + selectionAnchor.col;
            const b = end.row * term.cols + end.col;
            const start = Math.min(a, b);
            term.select(start % term.cols, Math.floor(start / term.cols), Math.abs(a - b) + 1);
        },
        selectAll() { term.selectAll(); },
        clearSelection() { selectionAnchor = null; term.clearSelection(); },
        setFocused(focused) {
            terminalElement.classList.toggle('terminal-focused', !!focused);
            setXtermAppActive(!!focused);
        },
        scrollToBottom() {
            term.scrollToBottom();
            scheduleScrollSync();
        },
        newScrollTop(top) {
            if (!Number.isFinite(top))
                return;
            const cellHeight = getCellSize().height;
            if (!cellHeight)
                return;
            const buffer = term.buffer.active;
            const line = Math.max(0, Math.min(buffer.baseY, Math.round(top / cellHeight)));
            // UIKit owns fractional offsets and momentum. Do not snap its
            // offset back to the rounded row when acknowledging this request.
            nativeScrollRequest = {buffer, line, cellHeight};
            term.scrollToLine(line);
            // xterm.js scrolls by whole rows. Shift the picture by the rest, so
            // it follows the finger, and settle on the row when scrolling ends.
            shiftScreen(line * cellHeight - Math.min(top, buffer.baseY * cellHeight));
            clearTimeout(settleTimer);
            settleTimer = setTimeout(() => shiftScreen(0, true), 150);
            scheduleScrollSync();
        },
        async updateStyle(newStyle) {
            styleState = {...styleState, ...normalizeStyleUpdate(newStyle)};
            applyDocumentStyle(styleState);
            await loadConfiguredFont(styleState);

            if (term.options.fontSize !== styleState.fontSize)
                term.options.fontSize = styleState.fontSize;
            if (term.options.fontFamily !== styleState.fontFamily)
                term.options.fontFamily = styleState.fontFamily;
            term.options.cursorBlink = !!styleState.blinkCursor;
            term.options.cursorStyle = cursorStyleForXterm(styleState.cursorShape);
            term.options.theme = themeForXterm(styleState);

            fitTerminal();
            term.refresh(0, term.rows - 1);
            scheduleScrollSync();
        },
        getCharacterSize() {
            const size = getCellSize();
            return [size.width || 0, size.height || 0];
        },
        clearScrollback() {
            term.clear();
            term.scrollToBottom();
            scheduleScrollSync();
        },
        setUserGesture() {},
        setAccessibilityEnabled() {},
    };

    // ── Signal ready ─────────────────────────────────────────────────────────
    setXtermAppActive(true);
    fitTerminal();
    native.load();
    native.syncFocus();

    function disableWebTextInput() {
        if (!term.textarea)
            return;
        term.textarea.readOnly = true;
        term.textarea.tabIndex = -1;
        term.textarea.autocapitalize = 'off';
        term.textarea.autocomplete = 'off';
        term.textarea.autocorrect = 'off';
        term.textarea.spellcheck = false;
    }

    function selectionCell(x, y) {
        const screen = terminalElement.querySelector('.xterm-screen');
        const cell = getCellSize();
        if (!screen || !cell.width || !cell.height || !Number.isFinite(x) || !Number.isFinite(y))
            return null;
        const rect = screen.getBoundingClientRect();
        return {
            col: Math.max(0, Math.min(term.cols - 1, Math.floor((x - rect.left) / cell.width))),
            row: term.buffer.active.viewportY + Math.max(0, Math.min(term.rows - 1, Math.floor((y - rect.top) / cell.height))),
        };
    }

    function installFocusBridge() {
        // Do not cancel touchstart: WebKit then also cancels the native gestures
        // above this view, UIKit's scrolling and the long press that selects.
        terminalElement.addEventListener('touchstart', (event) => {
            const touch = event.touches.length === 1 ? event.touches[0] : null;
            cancelAnimationFrame(glideFrame);
            touchGesture = touch && {x: touch.clientX, y: touch.clientY, lastY: touch.clientY, lastTime: event.timeStamp,
                                     velocity: 0, moved: false, selecting: false, rows: 0};
        }, {capture: true, passive: true});
        terminalElement.addEventListener('touchmove', (event) => {
            const touch = event.touches[0];
            if (!touchGesture || touchGesture.selecting || event.touches.length !== 1)
                return;
            if (Math.hypot(touch.clientX - touchGesture.x, touch.clientY - touchGesture.y) > 10)
                touchGesture.moved = true;
            const distance = touchGesture.lastY - touch.clientY;
            const elapsed = Math.max(1, event.timeStamp - touchGesture.lastTime);
            touchGesture.velocity = 0.6 * distance / elapsed + 0.4 * touchGesture.velocity;
            touchGesture.lastY = touch.clientY;
            touchGesture.lastTime = event.timeStamp;
            if (touchGesture.moved)
                scrollApplication(touchGesture, distance, touch.clientX, touch.clientY);
        }, {capture: true, passive: true});
        terminalElement.addEventListener('touchcancel', () => { touchGesture = null; }, {capture: true, passive: true});
        terminalElement.addEventListener('touchend', (event) => {
            const tap = touchGesture && !touchGesture.moved && !touchGesture.selecting;
            if (touchGesture?.moved && !touchGesture.selecting && event.timeStamp - touchGesture.lastTime < 60)
                glideApplication(touchGesture);
            touchGesture = null;
            event.preventDefault();
            event.stopImmediatePropagation();
            // Only a tap clears the selection and shows the keyboard, not the
            // end of a scroll or of the long press that made the selection.
            if (!tap)
                return;
            if (term.hasSelection())
                term.clearSelection();
            native.focus();
        }, {capture: true});
        terminalElement.addEventListener('mousedown', (event) => {
            event.preventDefault();
            if (!term.hasSelection())
                native.focus();
        }, {capture: true});
        terminalElement.addEventListener('focus', () => native.syncFocus());
        terminalElement.addEventListener('blur', () => native.syncFocus());
    }

    // Full-screen programs (less, vim, Claude Code) have no scrollback for UIKit
    // to scroll. Give them what a mouse wheel would: xterm.js turns wheel events
    // into mouse reports, or into arrow keys if the program does not use the mouse.
    function scrollApplication(gesture, distance, clientX, clientY) {
        const {height} = getCellSize();
        if (!height || (term.buffer.active.type !== 'alternate' && term.modes.mouseTrackingMode === 'none'))
            return false;
        gesture.rows += distance / height;
        const rows = Math.trunc(gesture.rows);
        gesture.rows -= rows;
        if (!rows)
            return true;
        const target = terminalElement.querySelector('.xterm-screen');
        // disableStdin also drops mouse reports; allow them for these events only.
        term.options.disableStdin = false;
        try {
            for (let i = 0; i < Math.abs(rows); i++) {
                target?.dispatchEvent(new WheelEvent('wheel', {
                    deltaY: Math.sign(rows), deltaMode: WheelEvent.DOM_DELTA_LINE,
                    clientX, clientY, bubbles: true, cancelable: true,
                }));
            }
        } finally {
            term.options.disableStdin = true;
        }
        return true;
    }

    // Lets a full-screen program scroll on after a flick, slowing down as UIKit does.
    function glideApplication(gesture) {
        const limit = 1.2;   // px/ms; a slow program must not fall far behind
        let velocity = Math.max(-limit, Math.min(limit, gesture.velocity));
        let last = performance.now();
        const step = (now) => {
            const elapsed = Math.min(50, now - last);
            last = now;
            if (Math.abs(velocity) < 0.03 || !scrollApplication(gesture, velocity * elapsed, gesture.x, gesture.y))
                return;
            velocity *= Math.pow(0.996, elapsed);
            glideFrame = requestAnimationFrame(step);
        };
        glideFrame = requestAnimationFrame(step);
    }

    function shiftScreen(offset, animated = false) {
        const screen = terminalElement.querySelector('.xterm-screen');
        if (!screen)
            return;
        const ratio = window.devicePixelRatio || 1;
        const pixels = Math.round(offset * ratio) / ratio;
        screen.style.transition = animated ? 'transform 120ms ease-out' : 'none';
        screen.style.transform = pixels ? `translateY(${pixels}px)` : '';
    }

    // The selection layer lies over the text. Blending keeps the text readable:
    // on dark themes it only brightens (screen), on light ones it only darkens
    // (multiply). The color is picked for each theme so that the highlight
    // stands out from the background and the text from the highlight.
    function applySelectionStyle(style) {
        const {color, blend} = selectionStyle(style.foregroundColor, style.backgroundColor);
        document.documentElement.style.setProperty('--terminal-selection-blend', blend);
        // xterm.js replaces the alpha of an opaque selection color, so stay just below.
        return `rgba(${color.join(', ')}, 0.99)`;
    }

    function selectionStyle(foreground, background) {
        const fg = parseColor(foreground) || [255, 255, 255];
        const bg = parseColor(background) || [0, 0, 0];
        const dark = luminance(bg) < luminance(fg);
        const blended = (below, over) => below.map((v, i) => dark ? 255 - (255 - v) * (255 - over[i]) / 255 : v * over[i] / 255);
        let best = null;
        for (const hue of [[60, 130, 255], [255, 150, 40], [40, 200, 120]]) {
            for (let strength = 0.1; strength <= 1.001; strength += 0.05) {
                const color = hue.map((v) => Math.round(dark ? v * strength : 255 - (255 - v) * strength));
                const highlight = blended(bg, color);
                const score = Math.min(1, contrast(highlight, bg) / 1.9, contrast(blended(fg, color), highlight) / 4.5);
                if (!best || score > best.score + 0.001)
                    best = {color, score};
            }
        }
        return {color: best.color, blend: dark ? 'screen' : 'multiply'};
    }

    function parseColor(value) {
        let hex = /^#([0-9a-f]{6}|[0-9a-f]{3})/i.exec(value || '')?.[1];
        if (hex?.length === 3)
            hex = [...hex].map((c) => c + c).join('');
        return hex ? [0, 2, 4].map((i) => parseInt(hex.slice(i, i + 2), 16)) : null;
    }

    function luminance(color) {
        const [r, g, b] = color.map((v) => v / 255 <= 0.03928 ? v / 255 / 12.92 : ((v / 255 + 0.055) / 1.055) ** 2.4);
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }

    function contrast(a, b) {
        const [high, low] = [luminance(a), luminance(b)].sort((x, y) => y - x);
        return (high + 0.05) / (low + 0.05);
    }

    function installLigatures() {
        try {
            term.loadAddon(new LigaturesAddon());
        } catch (error) {
            native.log(`terminal ligatures addon failed: ${error?.stack || error}`);
        }
    }

    function installNativeFocusAdapter() {
        const browserService = term._core?._coreBrowserService;
        if (!browserService)
            return;
        try {
            Object.defineProperty(browserService, 'isFocused', {
                configurable: true,
                get: () => !!xtermAppActive,
            });
        } catch (error) {
            native.log(`terminal focus adapter failed: ${error?.stack || error}`);
        }
    }

    function setXtermAppActive(active) {
        if (xtermAppActive === active) {
            if (active)
                ensureCursorVisible();
            return;
        }
        xtermAppActive = active;

        const core = term._core;
        try {
            if (core?.element)
                core.element.classList.toggle('focus', active);
            if (active) {
                core?._renderService?.handleFocus?.();
                ensureCursorVisible();
            } else {
                core?._renderService?.handleBlur?.();
            }
        } catch (error) {
            native.log(`terminal focus sync failed: ${error?.stack || error}`);
        }
    }

    function ensureCursorVisible() {
        const coreService = term._core?.coreService;
        if (coreService)
            coreService.isCursorInitialized = true;
        term.refresh(term.buffer.active.cursorY, term.buffer.active.cursorY);
    }

    function scheduleScrollSync() {
        if (pendingScrollSync)
            return;
        pendingScrollSync = true;
        requestAnimationFrame(() => {
            pendingScrollSync = false;
            syncScroll();
        });
    }

    function syncScroll() {
        const cellHeight = getCellSize().height;
        if (!cellHeight)
            return;
        const buffer = term.buffer.active;
        // Fit rounds rows down; the unused fraction still belongs to UIKit's
        // viewport. Its maximum offset must equal baseY * cellHeight exactly.
        const scrollHeight = buffer.baseY * cellHeight + terminalElement.clientHeight;
        const scrollTop = buffer.viewportY * cellHeight;

        if (scrollHeight !== lastNativeScrollHeight) {
            native.newScrollHeight(scrollHeight);
            lastNativeScrollHeight = scrollHeight;
        }
        const acknowledgesNativeScroll = nativeScrollRequest?.buffer === buffer &&
            nativeScrollRequest.line === buffer.viewportY &&
            nativeScrollRequest.cellHeight === cellHeight;
        nativeScrollRequest = null;
        if (!acknowledgesNativeScroll && scrollTop !== lastNativeScrollTop) {
            native.newScrollTop(scrollTop);
            shiftScreen(0);
        }
        lastNativeScrollTop = scrollTop;
    }

    function syncApplicationCursor() {
        syncProp('applicationCursor', !!term.modes?.applicationCursorKeysMode);
    }

    function syncProp(name, value) {
        if (oldProps[name] !== value)
            native.propUpdate(name, value);
        oldProps[name] = value;
    }

    function getCellSize() {
        const dims = term._core?._renderService?.dimensions;
        return {
            width: dims?.css?.cell?.width || 0,
            height: dims?.css?.cell?.height || 0,
        };
    }

    function normalizeStyleUpdate(nextStyle) {
        const style = {...(nextStyle || {})};
        if (!Array.isArray(style.colorPaletteOverrides))
            style.colorPaletteOverrides = undefined;
        return style;
    }

    function applyDocumentStyle(style) {
        if (style.backgroundColor)
            document.documentElement.style.setProperty('--terminal-background', style.backgroundColor);
        if (style.foregroundColor)
            document.documentElement.style.setProperty('--terminal-foreground', style.foregroundColor);
    }

    async function loadConfiguredFont(style) {
        if (!document.fonts?.load)
            return;
        const family = firstFontFamily(style.fontFamily);
        if (!family)
            return;
        try {
            await Promise.all([
                document.fonts.load(`${style.fontSize}px ${quoteCssFontFamily(family)}`),
                document.fonts.load(`700 ${style.fontSize}px ${quoteCssFontFamily(family)}`),
            ]);
            await document.fonts.ready;
        } catch (error) {
            native.log(`terminal font load failed: ${error}`);
        }
    }

    function firstFontFamily(familyList) {
        const trimmed = String(familyList || '').trim();
        if (!trimmed)
            return '';
        const match = trimmed.match(/^(['"])(.*?)\1/);
        if (match)
            return match[2];
        return trimmed.split(',')[0].trim();
    }

    function quoteCssFontFamily(family) {
        const trimmed = String(family || '').trim();
        if (!trimmed || trimmed.startsWith('"') || trimmed.startsWith("'"))
            return trimmed;
        if (/^[a-zA-Z_-][a-zA-Z0-9_-]*$/.test(trimmed))
            return trimmed;
        return `"${trimmed.replace(/\\/g, '\\\\').replace(/"/g, '\\"')}"`;
    }

    function cursorStyleForXterm(cursorShape) {
        switch (cursorShape) {
            case 'BEAM':
            case 'bar':
                return 'bar';
            case 'UNDERLINE':
            case 'underline':
                return 'underline';
            case 'BLOCK':
            case 'block':
            default:
                return 'block';
        }
    }

    function themeForXterm(style) {
        const theme = {
            foreground: style.foregroundColor,
            background: style.backgroundColor,
            cursor: style.cursorColor || style.foregroundColor,
            cursorAccent: style.backgroundColor,
            selectionBackground: applySelectionStyle(style),
        };
        if (Array.isArray(style.colorPaletteOverrides)) {
            for (let i = 0; i < Math.min(ansiColorNames.length, style.colorPaletteOverrides.length); i++)
                theme[ansiColorNames[i]] = style.colorPaletteOverrides[i];
        }
        return theme;
    }

})();
