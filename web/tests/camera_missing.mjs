// A page that never says which camera it draws with is told once, two seconds in, with what that leaves empty and the
// line that says it: by a game whose input reads `devices.camera`, and by one that doesn't, whose inputs carry the
// camera all the same. A page that says it, and a build whose inputs carry none, hear nothing.
//
//   node web/tests/camera_missing.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { ensureMockWindow, MockEmbed, pageOver, TRANSFORM_TYPE } from './mock_embed.mjs';

ensureMockWindow();
const { Simulation } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);

const game = { name: 'camera', typesHash: 'camera', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
const lanes = (name, dim, offset) => ({ name, type: `float${dim}`, kind: 'float', dim, ref: -1, offset, size: dim * 4, element: 0 });
const NOW = { name: 'PurrCameraNow', kind: 'command', size: 4, fields: [lanes('fov', 1, 0)] };
const READ = { name: 'PurrPageCamera', kind: 'command', size: 76, fields: [
    ...[0, 1, 2, 3].map(i => lanes(`toWorld${i}`, 4, i * 16)), lanes('position', 3, 64)] };
const m = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 2, 3, 1];
const camera = { matrixWorld: { elements: m }, projectionMatrixInverse: { elements: m } };

/** What the console is told in 600 frames of a page of these types, and whether the match was told of a camera. */
function played(types, named) {
    const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE, ...types], enums: [] };
    const embed = new MockEmbed({ schema, writeScene: w => w.writeEntities(0, () => {}) });
    const page = embed.page();
    let sent = null;
    const sim = Simulation.create(game, pageOver({ ...page.exports(), purr_page_player_camera(...said) { sent = said; } }, page.frame), schema, {});
    const said = [], warn = console.warn;
    console.warn = text => said.push(text);
    try {
        if (named) sim.camera(camera);
        for (let i = 0; i < 600; i++) sim.frame();
    } finally {
        console.warn = warn;
        sim.close();
    }
    return { said, sent };
}

const fix = /sim\.camera\(camera\)/;
let { said, sent } = played([NOW], false);
assert.equal(said.length, 1, `a page with no camera is told once, not ${said.length} times`);
assert.match(said[0], /^The page hasn't said which camera.*PlayerCamera\.of gives zeros.*a replay can't show the match through their eyes/);
assert.match(said[0], fix);
assert.equal(sent, null);

({ said, sent } = played([NOW, READ], false));
assert.equal(said.length, 1, `a game that reads devices.camera is told once, not ${said.length} times`);
assert.match(said[0], /^The game's input reads devices\.camera.*zero.*a replay can't show the match through their eyes/);
assert.match(said[0], fix);

({ said, sent } = played([NOW, READ], true));
assert.deepEqual(said, [], 'a page that names its camera is told nothing');
assert.deepEqual(sent.slice(0, 3), [1, 2, 3], 'and the match hears where it is');

({ said } = played([], false));
assert.deepEqual(said, [], 'a build whose inputs carry no camera is told nothing');

console.log("camera_missing: a page that never says its camera is told once, whether or not the game's input reads it");
