// What each engine calls a key, a mouse button and a pad's button: the one table of it, in the order of
// engine/include/purr/devices.h, whose bits purr_embed_input has. tools/embed_api.mjs writes each engine's part from it.
//
// A key's row: purr's name; the Input Manager's KeyCode (the Input System's Key is purr's name); Godot's physical
// keycode, with the side for the keys there are two of; KeyboardEvent.code; EKeys. "-" where an engine has none, and why
// is said in LACKS. What Unity's Input Manager and Input.GetKey call a key is in NAMED, and Godot's constant of it in
// CONSTANTS, for those that aren't purr's name in the engine's spelling.

import { readFileSync } from "node:fs";
import { join } from "node:path";

const HEADER = "engine/include/purr/devices.h";
const NUMBERS = ["Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"];
const FUNCTION_KEYS = Array.from({ length: 12 }, (_, i) => i + 1);

const KEYS = [
    ..."ABCDEFGHIJKLMNOPQRSTUVWXYZ".split("").map((c) => [c.toLowerCase(), c, c.charCodeAt(0), `Key${c}`, c]),
    ...NUMBERS.map((n, i) => [`digit${i}`, `Alpha${i}`, 48 + i, `Digit${i}`, n]),
    ["space", "Space", 32, "Space", "SpaceBar"],
    ["enter", "Return", 4194309, "Enter", "Enter"],
    ["escape", "Escape", 4194305, "Escape", "Escape"],
    ["tab", "Tab", 4194306, "Tab", "Tab"],
    ["backspace", "Backspace", 4194308, "Backspace", "BackSpace"],
    ["insert", "Insert", 4194311, "Insert", "Insert"],
    ["delete", "Delete", 4194312, "Delete", "Delete"],
    ["home", "Home", 4194317, "Home", "Home"],
    ["end", "End", 4194318, "End", "End"],
    ["pageUp", "PageUp", 4194323, "PageUp", "PageUp"],
    ["pageDown", "PageDown", 4194324, "PageDown", "PageDown"],
    ["upArrow", "UpArrow", 4194320, "ArrowUp", "Up"],
    ["downArrow", "DownArrow", 4194322, "ArrowDown", "Down"],
    ["leftArrow", "LeftArrow", 4194319, "ArrowLeft", "Left"],
    ["rightArrow", "RightArrow", 4194321, "ArrowRight", "Right"],
    ["leftShift", "LeftShift", "4194325 left", "ShiftLeft", "LeftShift"],
    ["rightShift", "RightShift", "4194325 right", "ShiftRight", "RightShift"],
    ["leftCtrl", "LeftControl", "4194326 left", "ControlLeft", "LeftControl"],
    ["rightCtrl", "RightControl", "4194326 right", "ControlRight", "RightControl"],
    ["leftAlt", "LeftAlt", "4194328 left", "AltLeft", "LeftAlt"],
    ["rightAlt", "RightAlt", "4194328 right", "AltRight", "RightAlt"],
    ["capsLock", "CapsLock", 4194329, "CapsLock", "CapsLock"],
    ...FUNCTION_KEYS.map((n) => [`f${n}`, `F${n}`, 4194331 + n, `F${n}`, `F${n}`]),
    ["minus", "Minus", 45, "Minus", "Hyphen"],
    ["equals", "Equals", 61, "Equal", "Equals"],
    ["leftBracket", "LeftBracket", 91, "BracketLeft", "LeftBracket"],
    ["rightBracket", "RightBracket", 93, "BracketRight", "RightBracket"],
    ["backslash", "Backslash", 92, "Backslash", "Backslash"],
    ["semicolon", "Semicolon", 59, "Semicolon", "Semicolon"],
    ["quote", "Quote", 39, "Quote", "Apostrophe"],
    ["comma", "Comma", 44, "Comma", "Comma"],
    ["period", "Period", 46, "Period", "Period"],
    ["slash", "Slash", 47, "Slash", "Slash"],
    ["backquote", "BackQuote", 96, "Backquote", "Tilde"],
    ...NUMBERS.map((n, i) => [`numpad${i}`, `Keypad${i}`, 4194438 + i, `Numpad${i}`, `NumPad${n}`]),
    ["numpadEnter", "KeypadEnter", 4194310, "NumpadEnter", "-"],
    ["numpadPlus", "KeypadPlus", 4194437, "NumpadAdd", "Add"],
    ["numpadMinus", "KeypadMinus", 4194435, "NumpadSubtract", "Subtract"],
    ["numpadMultiply", "KeypadMultiply", 4194433, "NumpadMultiply", "Multiply"],
    ["numpadDivide", "KeypadDivide", 4194434, "NumpadDivide", "Divide"],
    ["numpadPeriod", "KeypadPeriod", 4194436, "NumpadDecimal", "Decimal"],
].map(([purr, unity, godot, web, unreal]) => ({ purr, unity, godot, web, unreal }));

// "left shift", "page up", "f1"; "[7]" of the numpad
const NAMED = {
    enter: "return", numpadEnter: "enter", upArrow: "up", downArrow: "down", leftArrow: "left", rightArrow: "right",
    minus: "-", equals: "=", leftBracket: "[", rightBracket: "]", backslash: "\\", semicolon: ";", quote: "'", comma: ",", period: ".",
    slash: "/", backquote: "`", numpadPlus: "[+]", numpadMinus: "[-]", numpadMultiply: "[*]", numpadDivide: "[/]", numpadPeriod: "[.]",
};
const named = (key) => NAMED[key] ?? key.replace(/^digit(\d)$/, "$1").replace(/^numpad(\d)$/, "[$1]").replace(/[A-Z]/g, (c) => ` ${c.toLowerCase()}`);

// KEY_PAGEUP, KEY_KP_7
const CONSTANTS = {
    upArrow: "UP", downArrow: "DOWN", leftArrow: "LEFT", rightArrow: "RIGHT", leftShift: "SHIFT", leftCtrl: "CTRL", leftAlt: "ALT",
    equals: "EQUAL", leftBracket: "BRACKETLEFT", rightBracket: "BRACKETRIGHT", quote: "APOSTROPHE", backquote: "QUOTELEFT",
    numpadPlus: "KP_ADD", numpadMinus: "KP_SUBTRACT",
};
const constant = (key) => `KEY_${CONSTANTS[key] ?? key.replace(/^digit/, "").replace(/^numpad/, "KP_").toUpperCase()}`;

const LACKS = {
    unreal: { numpadEnter: "Unreal hears it as Enter, which is keyboard.enter" },
};

// purr's name; the Input System's control; Godot's MouseButton, and its constant; MouseEvent.button; EKeys. The Input
// Manager's number is purr's place
const MOUSE = [
    ["left", "leftButton", 1, "LEFT", 0, "LeftMouseButton"],
    ["right", "rightButton", 2, "RIGHT", 2, "RightMouseButton"],
    ["middle", "middleButton", 3, "MIDDLE", 1, "MiddleMouseButton"],
    ["back", "backButton", 8, "XBUTTON1", 3, "ThumbMouseButton"],
    ["forward", "forwardButton", 9, "XBUTTON2", 4, "ThumbMouseButton2"],
].map(([purr, unity, godot, constant, web, unreal]) => ({ purr, unity, godot, constant, web, unreal }));

// purr's name; the Input System's control; the Input Manager's JoystickButton, as Unity numbers an Xbox pad's on Windows
// (-1: it's an axis there); Godot's JoyButton, and its constant; the browser's standard gamepad's; EKeys
const PAD = [
    ["buttonSouth", "buttonSouth", 0, 0, "A", 0, "Gamepad_FaceButton_Bottom"],
    ["buttonEast", "buttonEast", 1, 1, "B", 1, "Gamepad_FaceButton_Right"],
    ["buttonWest", "buttonWest", 2, 2, "X", 2, "Gamepad_FaceButton_Left"],
    ["buttonNorth", "buttonNorth", 3, 3, "Y", 3, "Gamepad_FaceButton_Top"],
    ["leftShoulder", "leftShoulder", 4, 9, "LEFT_SHOULDER", 4, "Gamepad_LeftShoulder"],
    ["rightShoulder", "rightShoulder", 5, 10, "RIGHT_SHOULDER", 5, "Gamepad_RightShoulder"],
    ["leftStickButton", "leftStickButton", 8, 7, "LEFT_STICK", 10, "Gamepad_LeftThumbstick"],
    ["rightStickButton", "rightStickButton", 9, 8, "RIGHT_STICK", 11, "Gamepad_RightThumbstick"],
    ["start", "startButton", 7, 6, "START", 9, "Gamepad_Special_Right"],
    ["select", "selectButton", 6, 4, "BACK", 8, "Gamepad_Special_Left"],
    ["dpad.up", "dpad.up", -1, 11, "DPAD_UP", 12, "Gamepad_DPad_Up"],
    ["dpad.down", "dpad.down", -1, 12, "DPAD_DOWN", 13, "Gamepad_DPad_Down"],
    ["dpad.left", "dpad.left", -1, 13, "DPAD_LEFT", 14, "Gamepad_DPad_Left"],
    ["dpad.right", "dpad.right", -1, 14, "DPAD_RIGHT", 15, "Gamepad_DPad_Right"],
].map(([purr, unity, joystick, godot, constant, web, unreal]) => ({ purr, unity, joystick, godot, constant, web, unreal }));

// Godot's axes of a pad, by their numbers: the constant, and what purr has past 0 and below it. Godot's stick's y is down
// and purr's up, and a trigger is pulled one way
const GODOT_AXES = [
    ["LEFT_X", "leftStick.x", "-leftStick.x"], ["LEFT_Y", "-leftStick.y", "leftStick.y"],
    ["RIGHT_X", "rightStick.x", "-rightStick.x"], ["RIGHT_Y", "-rightStick.y", "rightStick.y"],
    ["TRIGGER_LEFT", "leftTrigger"], ["TRIGGER_RIGHT", "rightTrigger"],
];

// `text`, purr/devices.h, against the table: its names in its order, or what to do about it
export function check(text) {
    const list = (name) => {
        const m = new RegExp(`^#define ${name}\\(X\\)((?:.*\\\\\\r?\\n)*.*)$`, "m").exec(text);
        if (!m) throw new Error(`${HEADER}: no ${name}(X)`);
        return [...m[1].matchAll(/X\((\w+)\)/g)].map((x) => x[1]);
    };
    const same = (what, header, table) => {
        const at = Array.from({ length: Math.max(header.length, table.length) }).findIndex((_, i) => header[i] !== table[i]);
        if (at >= 0) throw new Error(`${HEADER}'s ${what} ${at} is ${header[at] ?? "nothing"}, and tools/keys.mjs's is ${table[at] ?? "nothing"}: give its table a row for each, in the header's order.`);
    };
    same("key", list("PURR_KEYBOARD_KEYS"), KEYS.map((k) => k.purr));
    same("mouse button", list("PURR_MOUSE_BUTTONS"), MOUSE.map((b) => b.purr));
    same("pad button", [...list("PURR_GAMEPAD_BUTTONS"), ...list("PURR_DPAD_BUTTONS").map((n) => `dpad.${n}`)], PAD.map((b) => b.purr));
    for (const key of KEYS) for (const [engine, name] of Object.entries(key)) {
        if (name === "-" && !LACKS[engine]?.[key.purr]) throw new Error(`tools/keys.mjs: ${engine} has no ${key.purr}: say why in LACKS`);
    }
}
check(readFileSync(join(import.meta.dirname, "..", HEADER), "utf8"));

// `items` in lines of at most `width`, each indented
function lines(items, indent, width = 116) {
    const out = [""];
    for (const item of items) {
        if (out.at(-1) && indent.length + out.at(-1).length + 1 + item.length > width) out.push(item);
        else out[out.length - 1] += (out.at(-1) ? " " : "") + item;
    }
    return out.map((l) => indent + l).join("\n");
}
const side = (key) => String(key.godot).split(" "); // Its keycode, and its side
const bits = (names) => names.map((n, i) => [i, n]).filter(([, n]) => n >= 0);
const buttons = (rows, indent = "    ") => lines(rows.map((b) => `readonly ${b.purr}: Button;`), indent);
const pascal = (name) => name[0].toUpperCase() + name.slice(1);

// Each engine's part, by the name between its `<embed_api name>` lines
export const parts = {
    // Unity: the Input System's and the Input Manager's, by purr's place
    unityNames: () => lines(KEYS.map((k) => `"${k.purr}",`), "            "),
    unityKeyCodes: () => lines(KEYS.map((k) => `KeyCode.${k.unity},`), "            "),
    unityKeys: () => lines(KEYS.map((k) => `Key.${pascal(k.purr)},`), "            "),
    unityMouse: () => lines(MOUSE.map((b) => `mouse.${b.unity},`), "            "),
    unityPad: () => lines(PAD.map((b) => `pad.${b.unity},`), "            "),
    // ...purr's place of each JoystickButton, by Unity's number
    unityJoystick: () => {
        const of = bits(PAD.map((b) => b.joystick)).sort((a, b) => a[1] - b[1]);
        return `        internal static readonly int[] JoystickButtonBits = { ${of.map(([bit]) => bit).join(", ")} };`;
    },

    // ...and what Unity's lowering reads each as: its KeyCode, what Input.GetKey calls it, and purr's
    unityLower: () => lines([
        ...KEYS.map((k) => [k.unity, named(k.purr), `keyboard.${k.purr}`]),
        ...MOUSE.map((b, i) => [`Mouse${i}`, `mouse ${i}`, `mouse.${b.purr}`]),
        ...PAD.filter((b) => b.joystick >= 0).sort((a, b) => a.joystick - b.joystick)
            .map((b) => [`JoystickButton${b.joystick}`, `joystick button ${b.joystick}`, `gamepad.${b.purr}`]),
    ].map((row) => `(${row.map((s) => JSON.stringify(s)).join(", ")}),`), "            "),

    // Godot's extension: a switch over the keycode, then purr's buttons as Godot numbers them
    godotKeys: () => {
        const out = [];
        for (const [i, key] of KEYS.entries()) {
            const [code, which] = side(key);
            if (which === "right") continue;
            out.push(which ? `    case ${code}: return location == 2 ? ${i + 1} : ${i}; // ${key.purr}, ${KEYS[i + 1].purr}` : `    case ${code}: return ${i}; // ${key.purr}`);
        }
        return out.join("\n");
    },
    godotMouse: () => `static const uint8_t godot_mouse[] = {${MOUSE.map((b) => b.godot).join(", ")}};`,
    godotPad: () => `static const uint8_t godot_pad[] = {${PAD.map((b) => b.godot).join(", ")}};`,
    // ...and the same of a web export
    godotWeb: () => {
        const of = (which) => lines(KEYS.map((k, i) => [side(k), i]).filter(([[, s]]) => (which === "right") === (s === "right")).map(([[code], i]) => `${code}: ${i},`), "\t");
        return [`const _KEYS := {\n${of("")}\n}`, `const _KEYS_RIGHT := {\n${of("right")}\n}`,
            `const _MOUSE_BUTTONS: Array[int] = [${MOUSE.map((b) => b.godot).join(", ")}]`,
            `const _PAD_BUTTONS: Array[int] = [${PAD.map((b) => b.godot).join(", ")}]`].join("\n");
    },

    // ...and what both its lowerings read each as: a line each, with Godot's constant and number
    godotLower: () => [
        ...KEYS.filter((k) => side(k)[1] !== "right").map((k) => {
            const [code, which] = side(k);
            return `key ${constant(k.purr)} ${code} ${k.purr}${which ? ` ${KEYS[KEYS.indexOf(k) + 1].purr}` : ""}`;
        }),
        ...MOUSE.map((b) => `mouse MOUSE_BUTTON_${b.constant} ${b.godot} ${b.purr}`),
        ...[...PAD].sort((a, b) => a.godot - b.godot).map((b) => `button JOY_BUTTON_${b.constant} ${b.godot} ${b.purr}`),
        ...GODOT_AXES.map(([name, ...ways], i) => `axis JOY_AXIS_${name} ${i} ${ways.join(" ")}`),
    ].join("\n"),

    // The web: KeyboardEvent.code by purr's place, purr's mouse button by the DOM's number, the standard pad's by purr's
    web: () => {
        const mouse = MOUSE.map((_, dom) => MOUSE.findIndex((b) => b.web === dom));
        return [`export const KEYS = [\n${lines(KEYS.map((k) => `"${k.web}",`), "    ")}\n] as const;`, `const MOUSE_BUTTON = [${mouse.join(", ")}];`,
            `const PAD_BUTTONS = [${PAD.map((b) => b.web).join(", ")}];`].join("\n");
    },

    // ...and the types its simulated code reads them by
    webKeyboard: () => buttons(KEYS),
    webMouse: () => buttons(MOUSE),
    webPad: () => `${buttons(PAD.filter((b) => !b.purr.startsWith("dpad.")))}\n    readonly dpad: {\n${
        buttons(PAD.filter((b) => b.purr.startsWith("dpad.")).map((b) => ({ purr: b.purr.slice(5) })), "        ")}\n    };`,

    // Unreal: purr's place and its key, without those it has none of
    unrealKeys: () => {
        const none = KEYS.filter((k) => k.unreal === "-").map((k) => `// No ${k.purr}: ${LACKS.unreal[k.purr]}`);
        return lines(KEYS.map((k, i) => ({ ...k, i })).filter((k) => k.unreal !== "-").map((k) => `{ ${k.i}, EKeys::${k.unreal} },`), "\t\t\t")
            + none.map((l) => `\n\t\t\t${l}`).join("");
    },
    unrealMouse: () => lines(MOUSE.map((b) => `EKeys::${b.unreal},`), "\t\t"),
    unrealPad: () => lines(PAD.map((b) => `EKeys::${b.unreal},`), "\t\t"),
    // ...and what Unreal's lowering reads each as, whose code names them as C++ does
    unrealLower: () => lines([
        ...KEYS.filter((k) => k.unreal !== "-").map((k) => `{"${k.unreal}", "keyboard.${k.purr}"},`),
        ...MOUSE.map((b) => `{"${b.unreal}", "mouse.${b.purr}"},`), ...PAD.map((b) => `{"${b.unreal}", "gamepad.${b.purr}"},`),
    ], "        "),
};
