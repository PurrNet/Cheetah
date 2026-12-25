// The page's devices as `@purrnet/cheetah` writes them into the program's input (packages/cheetah/src/input.ts): a key
// or a mouse button that went down and up again between two frames is down in the next frame's input, once, so the
// game's `pressed` hears a tap shorter than a frame; one held stays down; one up stays up.
//
//   node web/tests/input.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';

const { PageDevices } = await import(new URL('../packages/cheetah/dist/input.js', import.meta.url).href);

const page = Object.assign(new EventTarget(), { innerWidth: 800, innerHeight: 600, document: { pointerLockElement: null } });
const devices = new PageDevices(page, null);
const fire = (name, fields) => page.dispatchEvent(Object.assign(new Event(name), fields));
const key = (name, code) => fire(name, { code, key: code === 'Space' ? ' ' : 'x' });
const mouse = (name, button) => fire(name, { button, clientX: 0, clientY: 0, movementX: 0, movementY: 0 });

const { INPUT_AT: at } = await import(new URL('../packages/cheetah/dist/embed.g.js', import.meta.url).href);
const bits = (bytes, from) => [...bytes].flatMap((byte, i) => [0, 1, 2, 3, 4, 5, 6, 7].filter(b => byte & (1 << b)).map(b => from + i * 8 + b));
// The keys held and pressed, then the mouse's (from 128 here)
const frame = () => {
    const bytes = devices.read().slice(), view = new DataView(bytes.buffer);
    return { presses: [...bits(bytes.subarray(at.keysPressed, at.keysPressed + 16), 0), ...bits(bytes.subarray(at.mousePressed, at.mousePressed + 4), 128)],
             keys: bytes.slice(at.keys, at.keys + 16), buttons: view.getUint32(at.mouseButtons, true),
             pad: view.getUint32(at.gamepadButtons, true), padPresses: view.getUint32(at.gamepadPressed, true) };
};
// purr/devices.h's order: A is key 0, Space key 36
const down = (keys, index) => (keys[index >> 3] & (1 << (index & 7))) !== 0;

// The first guest chord after joining. No frame runs during the press, repeat or release.
// The first poll must carry every edge exactly once, including keys in different bytes.
for (const name of ['keydown', 'keydown', 'keyup']) {
    for (const code of ['KeyA', 'KeyD', 'KeyK']) key(name, code);
}
const chord = frame();
assert.deepEqual(chord.presses, [0, 3, 10]);
assert.ok(chord.presses.every(index => down(chord.keys, index)));
assert.deepEqual(frame().presses, []);

// A tap of Space between two frames
key('keydown', 'Space');
key('keyup', 'Space');
assert.ok(down(frame().keys, 36), 'a key tapped between two frames is down in the next frame');
assert.ok(!down(frame().keys, 36), 'and up in the one after');

// A key held over frames, then let go
key('keydown', 'KeyA');
assert.ok(down(frame().keys, 0) && down(frame().keys, 0), 'a key held is down in each frame');
key('keyup', 'KeyA');
assert.ok(!down(frame().keys, 0), 'a key let go is up in the next frame');

// A left click between two frames (the DOM's button 0, purr_mouse's bit 0); a right one held (DOM 2, bit 1)
mouse('mousedown', 0);
mouse('mouseup', 0);
assert.equal(frame().buttons & 1, 1, 'a click between two frames is down in the next frame');
assert.equal(frame().buttons & 1, 0, 'and up in the one after');
mouse('mousedown', 2);
assert.equal(frame().buttons & 2, 2, 'a button held is down');
assert.equal(frame().buttons & 2, 2, 'and still down');
mouse('mouseup', 2);
assert.equal(frame().buttons, 0, 'a button let go is up');

// One write per sample. The held bits alone cannot distinguish adjacent taps from a hold.
const push = () => { key('keydown', 'Space'); mouse('mousedown', 0); };
const lift = () => { key('keyup', 'Space'); mouse('mouseup', 0); };
const tap = () => { push(); lift(); };
const sample = (pressed, fresh) => {
    const input = frame();
    assert.equal(down(input.keys, 36), pressed);
    assert.equal(Boolean(input.buttons & 1), pressed);
    assert.deepEqual(input.presses, fresh ? [36, 128] : []);
};
tap(); sample(true, true);
tap(); sample(true, true);
sample(false, false);
tap(); sample(true, true);
sample(false, false);
push(); sample(true, true);
key('keydown', 'Space'); // auto-repeat
sample(true, false);
sample(true, false);
lift(); sample(false, false);
tap(); tap(); sample(true, true);
sample(false, false);

// A page that loses the focus lets go of what's held, on the keyboard, the mouse and the gamepad (which a browser goes on
// answering for); a tap before that was one all the same
const gamepad = { connected: true, mapping: 'standard', axes: [0, 0, 0, 0], buttons: Array.from({ length: 17 }, () => ({ pressed: false, value: 0 })) };
Object.defineProperty(globalThis, 'navigator', { configurable: true, value: { getGamepads: () => [gamepad] } });
gamepad.buttons[0].pressed = true; // South, purr_gamepad's bit 0
let pad = frame();
assert.deepEqual([pad.pad, pad.padPresses], [1, 1], 'a pad button that went down is held, and pressed once');
pad = frame();
assert.deepEqual([pad.pad, pad.padPresses], [1, 0], 'and held after');
key('keydown', 'KeyD');
mouse('mousedown', 2);
frame();
key('keydown', 'KeyA');
key('keyup', 'KeyA');
fire('blur', {});
let away = frame();
assert.ok(down(away.keys, 0) && away.presses.includes(0), 'a tap before the page lost the focus still counts');
assert.ok(!down(away.keys, 3) && !away.buttons && !away.pad, 'a key, a mouse button and a pad button held are let go');
away = frame();
assert.ok(!down(away.keys, 0) && !away.pad && !away.padPresses, 'and stay so while the pad button is still down');
gamepad.buttons[0].pressed = false;
frame();
gamepad.buttons[0].pressed = true;
away = frame();
assert.deepEqual([away.pad, away.padPresses], [1, 1], 'until it is pressed again');
gamepad.buttons[0].pressed = false;
frame();

// A console can open, accept keys and close all between two frames.
key('keydown', 'Space');
mouse('mousedown', 0);
devices.capturing = true;
assert.ok(!down(frame().keys, 36) && !frame().buttons, 'the console releases game input');
key('keydown', 'KeyA');
mouse('mousedown', 2);
devices.capturing = false;
const returned = frame();
assert.ok(!down(returned.keys, 0) && !returned.buttons, 'the last console input stays out of the game');
key('keydown', 'Space');
assert.ok(down(frame().keys, 36), 'input works again after closing the console');

devices.close();
console.log('input: taps shorter than a frame reach the next frame, held keys and buttons stay down');
