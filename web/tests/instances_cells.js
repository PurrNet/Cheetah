// What a canvas shows of `sim.instances` as the match makes more than there was room for, moves some, takes some and the page
// colors them, for a renderer (instances_draw.js, instances_draw_babylon.js). Each cell of the canvas has one entity's square
// or nothing: every cell is looked at after every draw. The match is one in memory (mock_embed.mjs), and what's written for
// the renderers is checked in Node (instances.mjs, instances_babylon.mjs).
import { MockEmbed, TRANSFORM_TYPE } from '/tests/mock_embed.mjs';

export const say = line => fetch('/log', { method: 'POST', body: line });
export const done = code => fetch('/result', { method: 'POST', body: String(code) });

export const COLUMNS = 20, ROWS = 12, CELL = 8; // Pixels
const WHITE = [255, 255, 255], RED = [255, 0, 0], NOTHING = [0, 0, 0];

/**
 * Plays it on `canvas`: COLUMNS by ROWS cells one wide, the first one's middle at the match's 0, 0, where a crate left behind
 * would be, and black where nothing is. The camera sees x from -0.5 and y down from 0.5. `make(game, page, schema)` gives the simulation, `crates(sim, component)` a unit square facing z for each, white
 * or red. `draw()` draws a frame and gives how many calls it took, `color(i, red)` colors one and `colored()` ends that. `ready()`
 * waits for what a renderer compiles aside. `lose()`, for one that has it, takes the GPU away and gives it back. `shadows`:
 * what the canvas shows is the crates' shadows, black on white, in however many calls, and `color` isn't needed.
 */
export async function drawn(name, canvas, { make, crates, draw, color, colored, ready = () => {}, lose, shadows }) {
    const game = { name, typesHash: name, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const schema = { typesHash: name, enums: [], types: [TRANSFORM_TYPE, { name: 'Crate', kind: 'component', size: 4, fields: [] }] };
    let cells = []; // The cell each entity is in
    MockEmbed.stamps = true;
    const embed = new MockEmbed({ schema, writeScene(w) {
        const all = cells.map((_, i) => i);
        w.writeEntities(all.length);
        w.writeComponent(0, 40, all, (v, at, i) => {
            const place = [cells[i] % COLUMNS, -(cells[i] / COLUMNS | 0), 0, 0, 0, 0, 1, 1, 1, 1];
            place.forEach((x, k) => v.setFloat32(at + 4 * k, x, true));
        });
        w.writeComponent(1, 4, all, () => {});
    } });
    const sim = make(game, embed.page(), schema);
    crates(sim, { kind: 'component', name: 'Crate', game });
    const red = new Set();
    const read = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    read.canvas.width = canvas.width;
    read.canvas.height = canvas.height;
    const check = async what => {
        sim.frame();
        if (cells.length || shadows) await ready();
        const calls = draw();
        if (cells.length && !shadows && calls !== 1) throw new Error(`${name}, ${what}: drawn in ${calls} calls`);
        read.fillRect(0, 0, canvas.width, canvas.height);
        read.drawImage(canvas, 0, 0);
        const { data } = read.getImageData(0, 0, canvas.width, canvas.height), wrong = [];
        for (let cell = 0; cell < COLUMNS * ROWS; cell++) {
            const i = cells.indexOf(cell), crate = shadows ? NOTHING : red.has(i) ? RED : WHITE;
            const want = i >= 0 ? crate : shadows ? WHITE : NOTHING;
            const at = ((cell / COLUMNS | 0) * CELL + CELL / 2) * canvas.width * 4 + (cell % COLUMNS * CELL + CELL / 2) * 4;
            if (want.some((x, k) => Math.abs(data[at + k] - x) > 2)) wrong.push(`cell ${cell} is ${data.slice(at, at + 3)}, not ${want}`);
        }
        if (wrong.length) throw new Error(`${name}, ${what}: ${wrong.length} cells are wrong: ${wrong.slice(0, 4).join('; ')}`);
    };
    const count = n => Array.from({ length: n }, (_, i) => i);
    await check('nothing yet');
    cells = count(10);
    await check('ten');
    cells[3] = 200;
    await check('one moved');
    cells = count(40);
    await check('more, with room for them');
    cells = count(70);
    await check('more than the first room');
    cells = count(200);
    await check('more again');
    cells[0] = 230;
    cells[150] = 231;
    await check('two moved, far apart');
    if (lose) {
        cells = cells.slice(0, 180);
        await check('some gone');
        await lose();
        await check('the GPU taken and given back');
        cells = [...cells, ...count(200).slice(180)];
        await check('back where they were');
    }
    if (!shadows) {
        for (let i = 0; i < 200; i++) color(i, i % 3 === 0);
        for (let i = 0; i < 200; i += 3) red.add(i);
        colored();
        await check('colored');
    }
    cells = count(COLUMNS * ROWS);
    await check('more, once colored');
    cells = [];
    await check('none');
    cells = count(5).map(i => i + 60);
    await check('a few');
    cells = count(COLUMNS * ROWS).reverse();
    await check('all, in other places');
    sim.close();
    draw();
    await say(`${name}: drawn as the match has them, ${cells.length}${shadows ? '' : ' in one call'}`);
}
