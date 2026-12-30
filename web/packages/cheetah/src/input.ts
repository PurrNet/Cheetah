// The page's devices as the game's `Devices` sees them: what purr_embed_input (purr/embed.h) says a window read this
// frame, which the program turns into presses and movement until a tick samples them. Keys by physical position
// (KeyboardEvent.code), so WASD is WASD on any layout, as in purr's own windows.
//
// With a canvas (LoadOptions.canvas), the game is that element: the mouse and touches are where they are on it, a
// press or the wheel counts when it's over it, and its size is the game's screen. Keys are the page's, but those typed
// into the page's own fields (an input, a text area, something editable), which are the page's UI's.

import { INPUT_AT, INPUT_ROOM, INPUT_SIZE, TOUCH_AT, TOUCH_SIZE, TouchPhase } from "./embed.g.js";

// The keys as KeyboardEvent.code names them, in purr/devices.h's order; purr_mouse's button for each of the DOM's (0 left,
// 1 middle, 2 right, 3 back, 4 forward); the standard gamepad's button for each of purr_gamepad's
// <embed_api web>
export const KEYS = [
    "KeyA", "KeyB", "KeyC", "KeyD", "KeyE", "KeyF", "KeyG", "KeyH", "KeyI", "KeyJ", "KeyK", "KeyL", "KeyM", "KeyN",
    "KeyO", "KeyP", "KeyQ", "KeyR", "KeyS", "KeyT", "KeyU", "KeyV", "KeyW", "KeyX", "KeyY", "KeyZ", "Digit0",
    "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Space", "Enter",
    "Escape", "Tab", "Backspace", "Insert", "Delete", "Home", "End", "PageUp", "PageDown", "ArrowUp", "ArrowDown",
    "ArrowLeft", "ArrowRight", "ShiftLeft", "ShiftRight", "ControlLeft", "ControlRight", "AltLeft", "AltRight",
    "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Minus", "Equal",
    "BracketLeft", "BracketRight", "Backslash", "Semicolon", "Quote", "Comma", "Period", "Slash", "Backquote",
    "Numpad0", "Numpad1", "Numpad2", "Numpad3", "Numpad4", "Numpad5", "Numpad6", "Numpad7", "Numpad8", "Numpad9",
    "NumpadEnter", "NumpadAdd", "NumpadSubtract", "NumpadMultiply", "NumpadDivide", "NumpadDecimal",
] as const;
const MOUSE_BUTTON = [0, 2, 1, 3, 4];
const PAD_BUTTONS = [0, 1, 2, 3, 4, 5, 10, 11, 9, 8, 12, 13, 14, 15];
// </embed_api>
const KEY_INDEX = new Map<string, number>(KEYS.map((code, i) => [code, i]));


/** A key typed into the page's own field: the page's UI's, not the game's. */
function typing(event: KeyboardEvent): boolean {
    const element = event.target as HTMLElement | null;
    if (!element || typeof element.tagName !== "string") return false;
    return element.isContentEditable || element.tagName === "INPUT" || element.tagName === "TEXTAREA" || element.tagName === "SELECT";
}

/** What the page's devices did since the last frame, read once a frame as the program's input. */
export class PageDevices {
    private readonly input = new Uint8Array(INPUT_SIZE);
    private readonly view = new DataView(this.input.buffer);
    private captured = false;
    private readonly keys = new Uint8Array(16);
    // What went down since the last write, let go again by now or not
    private readonly keyPresses = new Uint8Array(16);
    private mousePresses = 0;
    private padHeld = 0; // The pad's buttons as last read, and those let go of until they're pressed again
    private padLetGo = 0;
    private mouseX = 0;
    private mouseY = 0;
    private wheelX = 0;
    private wheelY = 0;
    private movedX = 0;
    private movedY = 0;
    private mouseButtons = 0;
    private text: number[] = [];
    private touches: { phase: number; source: number; x: number; y: number }[] = [];
    private readonly touchscreen = typeof navigator !== "undefined" && navigator.maxTouchPoints > 0;
    private readonly listening: [EventTarget, string, EventListener][] = [];

    constructor(private readonly target: Window, private readonly canvas: HTMLElement | null) {
        const area: EventTarget = canvas ?? target;
        const on = <E extends Event>(where: EventTarget, name: string, handler: (event: E) => void) => {
            const listener = handler as unknown as EventListener;
            where.addEventListener(name, listener, { passive: true });
            this.listening.push([where, name, listener]);
        };
        on<KeyboardEvent>(target, "keydown", event => {
            if (typing(event)) return;
            this.key(event.code, true);
            // A character typed: the game's text input (one code point at a time, as the browser gives them)
            if (event.key.length && [...event.key].length === 1 && !event.ctrlKey && !event.metaKey) {
                const point = event.key.codePointAt(0);
                if (point !== undefined && this.text.length < INPUT_ROOM.text) this.text.push(point);
            }
        });
        on<KeyboardEvent>(target, "keyup", event => this.key(event.code, false));
        // A page that loses the focus hears nothing go up: every key and button is let go until it's pressed again
        on(target, "blur", () => {
            this.keys.fill(0);
            this.mouseButtons = 0;
            this.padLetGo = this.padHeld;
        });
        on<MouseEvent>(target, "mousemove", event => {
            [this.mouseX, this.mouseY] = this.place(event.clientX, event.clientY);
            this.movedX += event.movementX;
            this.movedY += event.movementY;
        });
        on<MouseEvent>(area, "mousedown", event => {
            const bit = MOUSE_BUTTON[event.button];
            if (bit !== undefined) {
                if (!(this.mouseButtons & (1 << bit))) this.mousePresses |= 1 << bit;
                this.mouseButtons |= 1 << bit;
            }
        });
        on<MouseEvent>(target, "mouseup", event => {
            const bit = MOUSE_BUTTON[event.button];
            if (bit !== undefined) this.mouseButtons &= ~(1 << bit);
        });
        on<WheelEvent>(area, "wheel", event => {
            // In lines, as a window's wheel says them; y positive away from the user
            const scale = event.deltaMode === 1 ? 1 : event.deltaMode === 2 ? 3 : 1 / 100;
            this.wheelX += event.deltaX * scale;
            this.wheelY -= event.deltaY * scale;
        });
        const touch = (phase: number) => (event: TouchEvent) => {
            for (const t of Array.from(event.changedTouches)) {
                const [x, y] = this.place(t.clientX, t.clientY);
                if (this.touches.length < INPUT_ROOM.touches) this.touches.push({ phase, source: t.identifier, x, y });
            }
        };
        // A touch that began on the canvas is followed wherever it goes: its events go to where it began
        on(area, "touchstart", touch(TouchPhase.Began));
        on(area, "touchmove", touch(TouchPhase.Moved));
        on(area, "touchend", touch(TouchPhase.Ended));
        on(area, "touchcancel", touch(TouchPhase.Canceled));
    }

    // Clear on both edges. A key typed just before closing can otherwise reach the next game frame.
    set capturing(open: boolean) {
        this.captured = open;
        this.keys.fill(0);
        this.keyPresses.fill(0);
        this.mouseButtons = this.mousePresses = 0;
        this.wheelX = this.wheelY = this.movedX = this.movedY = 0;
        this.text.length = this.touches.length = 0;
    }

    /** The game's screen: the canvas's size, or the window's. */
    size(): [number, number] {
        return this.canvas ? [this.canvas.clientWidth, this.canvas.clientHeight] : [this.target.innerWidth, this.target.innerHeight];
    }

    /** A point of the page's (client coordinates) on the game's screen. */
    private place(x: number, y: number): [number, number] {
        if (!this.canvas) return [x, y];
        const box = this.canvas.getBoundingClientRect();
        return [x - box.left, y - box.top];
    }

    private key(code: string, down: boolean): void {
        const i = KEY_INDEX.get(code);
        if (i === undefined) return;
        if (down) {
            if (!(this.keys[i >> 3]! & (1 << (i & 7)))) this.keyPresses[i >> 3]! |= 1 << (i & 7);
            this.keys[i >> 3]! |= 1 << (i & 7);
        } else this.keys[i >> 3]! &= ~(1 << (i & 7));
    }

    /** This frame's input, a purr_embed_input good until the next: what's counted per frame starts again. */
    read(): Uint8Array {
        const bytes = this.input.fill(0), view = this.view, at = INPUT_AT;
        if (this.captured) return bytes;
        // A tap between two frames is held for this one, and said to be a press, as one of a key that's held is
        for (let i = 0; i < 16; i++) {
            bytes[at.keys + i] = this.keys[i]! | this.keyPresses[i]!;
            bytes[at.keysPressed + i] = this.keyPresses[i]!;
        }
        view.setFloat32(at.mouseX, this.mouseX, true);
        view.setFloat32(at.mouseY, this.mouseY, true);
        view.setFloat32(at.wheelX, this.wheelX, true);
        view.setFloat32(at.wheelY, this.wheelY, true);
        view.setFloat32(at.movedX, this.movedX, true);
        view.setFloat32(at.movedY, this.movedY, true);
        view.setUint32(at.mouseButtons, this.mouseButtons | this.mousePresses, true);
        view.setUint32(at.mousePressed, this.mousePresses, true);
        view.setUint8(at.mouseLocked, this.target.document.pointerLockElement ? 1 : 0);
        view.setUint8(at.touchscreen, this.touchscreen ? 1 : 0);
        // The first gamepad that's connected, by the standard mapping
        const pads = typeof navigator !== "undefined" && navigator.getGamepads ? navigator.getGamepads() : [];
        const pad = Array.from(pads).find(p => p && p.connected && p.mapping === "standard") ?? null;
        if (pad) {
            view.setUint8(at.gamepad, 1);
            view.setFloat32(at.leftX, pad.axes[0] ?? 0, true);
            view.setFloat32(at.leftY, pad.axes[1] ?? 0, true);
            view.setFloat32(at.rightX, pad.axes[2] ?? 0, true);
            view.setFloat32(at.rightY, pad.axes[3] ?? 0, true);
            view.setFloat32(at.leftTrigger, pad.buttons[6]?.value ?? 0, true);
            view.setFloat32(at.rightTrigger, pad.buttons[7]?.value ?? 0, true);
            let buttons = 0;
            for (let bit = 0; bit < PAD_BUTTONS.length; bit++) {
                if (pad.buttons[PAD_BUTTONS[bit]!]?.pressed) buttons |= 1 << bit;
            }
            // The browser says what is held as it's asked, and no press between two frames
            view.setUint32(at.gamepadPressed, buttons & ~this.padHeld, true);
            this.padHeld = buttons;
            this.padLetGo &= buttons;
            view.setUint32(at.gamepadButtons, buttons & ~this.padLetGo, true);
        } else this.padHeld = this.padLetGo = 0;
        view.setUint32(at.textCount, this.text.length, true);
        this.text.forEach((point, i) => view.setUint32(at.text + i * 4, point, true));
        view.setUint32(at.touchCount, this.touches.length, true);
        this.touches.forEach((t, i) => {
            const place = at.touches + i * TOUCH_SIZE;
            view.setUint32(place + TOUCH_AT.phase, t.phase, true);
            view.setUint32(place + TOUCH_AT.source, t.source, true);
            view.setFloat32(place + TOUCH_AT.x, t.x, true);
            view.setFloat32(place + TOUCH_AT.y, t.y, true);
        });
        this.wheelX = this.wheelY = this.movedX = this.movedY = 0;
        this.keyPresses.fill(0);
        this.mousePresses = 0;
        this.text.length = 0;
        this.touches.length = 0;
        return bytes;
    }

    /** Stops listening to the page. */
    close(): void {
        for (const [where, name, listener] of this.listening) where.removeEventListener(name, listener);
        this.listening.length = 0;
    }
}
