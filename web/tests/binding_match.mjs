// The matches in memory that each renderer's binding is held to (models.mjs, phaser.mjs, babylon.mjs, pixi3d.mjs,
// instances.mjs, instances_babylon.mjs), and what they check with.
import assert from 'node:assert/strict';
import { MockEmbed, TRANSFORM_TYPE } from './mock_embed.mjs';

const { Simulated } = await import('@purrnet/cheetah');
const { bindSimulated } = await import('@purrnet/cheetah/binding');

export const near = (got, want, what) => want.forEach((x, i) =>
    assert.ok(Math.abs(got[i] - x) < 1e-4, `${what}: ${JSON.stringify(got)} where ${JSON.stringify(want)} was expected`));

let passed = 0;
/** Runs a test, says how it went, and fails the process if it did. */
export async function test(name, body) {
    try {
        await body();
        passed++;
        console.log(`ok - ${name}`);
    } catch (error) {
        console.log(`FAILED - ${name}\n${error.stack ?? error}`);
        process.exitCode = 1;
    }
}
export const passes = () => passed;

const BODY_TYPE = { name: 'Box2D.Body', kind: 'component', size: 12, fields: [
    { name: 'position', type: 'float2', kind: 'float', dim: 2, ref: -1, offset: 0, size: 8, element: 0 },
    { name: 'angle', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 8, size: 4, element: 0 },
] };
export const QUARTER = [0, 0, Math.SQRT1_2, Math.SQRT1_2];

/**
 * A match of a Rider on a Rig (10 right, turned a quarter, twice as large), and a Crate that is only a 2D body. `state`
 * takes the Rider off the Rig, puts the Rig on the Rider, and takes the Crate or the Rig away. `rig` and `rider` are their
 * Transforms: position, rotation, scale. With `pixels` the match counts in them, y down (`purr({ pixels: true })`).
 */
export function match(name, { rig = [10, 0, 0, ...QUARTER, 2, 2, 1], rider = [3, 0, 0, 0, 0, 0, 1, 1, 1, 1], pixels } = {}) {
    const game = { name, typesHash: name, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' }, ...(pixels && { pixels }) };
    const component = type => ({ kind: 'component', name: type, game });
    const schema = { typesHash: name, enums: [], types: [TRANSFORM_TYPE,
        ...['Rider', 'Rig', 'Crate'].map(type => ({ name: type, kind: 'component', size: 4, fields: [] })), BODY_TYPE] };
    const state = { riding: true, reversed: false, crate: true };
    const embed = new MockEmbed({ schema, writeScene(w) {
        w.writeEntities(state.crate ? 3 : 2, row => ({
            parent: row === 0 && state.riding ? 1 : row === 1 && state.reversed ? 0 : undefined }));
        w.writeComponent(0, 40, [0, 1], (v, at, row) =>
            (row ? rig : rider).forEach((value, i) => v.setFloat32(at + 4 * i, value, true)));
        w.writeComponent(1, 4, [0], () => {});
        w.writeComponent(2, 4, [1], () => {});
        if (!state.crate) return;
        w.writeComponent(3, 4, [2], () => {});
        w.writeComponent(4, 12, [2], (v, at) => [-4, 5, Math.PI / 2].forEach((x, i) => v.setFloat32(at + 4 * i, x, true)));
    } });
    return { game, schema, state, component, page: embed.page() };
}

/** The Rider as a simulated class whose @view adds the model it's called with to `seen`. */
export function riderClass(game, component, seen) {
    class Rider extends Simulated { show(model) { seen.push(model); } }
    bindSimulated(Rider, { name: 'Rider', game, component, fields: {}, staticFields: {}, commands: {},
        views: ['show'], heard: [], shown: [] });
    return Rider;
}

/**
 * A match of entities the test lists in `state.all`: `{ id, kinds, place, parent }` (`crate`), a place being ten numbers
 * (`at`), a parent another of them. The kinds are components with nothing in them. `state.heard` are the frame's events, each
 * [its type's name, the entity it's sent to]: an `Ended` has nothing in it.
 */
export function matchOf(name, kinds = ['Crate', 'Barrel']) {
    const game = { name, typesHash: name, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const component = type => ({ kind: 'component', name: type, game });
    const schema = { typesHash: name, enums: [], types: [TRANSFORM_TYPE, ...kinds.map(kind => ({ name: kind, kind: 'component', size: 4, fields: [] })),
        { name: 'Ended', kind: 'event', size: 0, fields: [] }] };
    const state = { all: [], heard: [] };
    const embed = new MockEmbed({ schema, writeScene(w) {
        const { all } = state, { types } = embed.schema, rows = has => all.flatMap((e, row) => (has(e) ? [row] : []));
        w.writeEntities(all.length, row => ({ id: all[row].id, parent: all[row].parent ? all.indexOf(all[row].parent) : undefined }));
        types.forEach((type, i) => {
            if (type.name === 'Transform') {
                w.writeComponent(i, 40, rows(e => e.place), (v, at, row) => all[row].place.forEach((x, k) => v.setFloat32(at + 4 * k, x, true)));
            } else if (type.kind === 'component') w.writeComponent(i, 4, rows(e => e.kinds.includes(type.name)), () => {});
        });
        w.writeEvents(state.heard.map(([event, to]) => ({ type: types.findIndex(type => type.name === event), size: 0, predicted: true, target: [1, 0, to.id, 0] })));
    } });
    return { game, component, schema, state, embed, page: embed.page() };
}
let ids = 0;
export const at = (x, y = 0, z = 0, ...rest) => [x, y, z, ...(rest.length ? rest : [0, 0, 0, 1, 1, 1, 1])];
export const crate = (place = at(0), kinds = ['Crate'], parent = null) => ({ id: ++ids, kinds, place, parent });

/**
 * What changes such a match by one frame, at random and the same for a seed: some come, go, move and change parents. More come
 * than go for the first 200 frames.
 */
export function wander(seed) {
    const random = (n = 1) => { seed = Math.imul(seed ^ (seed >>> 15), 0x2c1b3c6d) + 0x9e3779b9 | 0; return ((seed ^ (seed >>> 13)) >>> 0) / 2 ** 32 * n; };
    const some = () => {
        const q = [random(2) - 1, random(2) - 1, random(2) - 1, random(2) - 1], length = Math.hypot(...q);
        return [random(20) - 10, random(20) - 10, random(20) - 10, ...q.map(x => x / length), 0.5 + random(2), 0.5 + random(2), 0.5 + random(2)];
    };
    const under = (e, parent) => { for (let up = parent; up; up = up.parent) if (up === e) return true; return false; };
    return (all, frame) => {
        for (let n = random(frame < 200 ? 4 : 2); n > 1; n--) all.splice(random(all.length + 1) | 0, 0, crate(random() < 0.95 ? some() : null, random() < 0.8 ? ['Crate'] : []));
        if (all.length && random() < (frame < 200 ? 0.2 : 0.6)) {
            const [gone] = all.splice(random(all.length) | 0, 1);
            for (const e of all) if (e.parent === gone) e.parent = null;
        }
        for (const e of all) {
            if (e.place && random() < 0.1) e.place = some();
            if (random() < 0.02) {
                const parent = all[random(all.length) | 0];
                e.parent = random() < 0.3 || under(e, parent) ? null : parent;
            }
        }
    };
}

/** `ask` is refused, with each of `said` in what the page is told. */
export const refusal = (ask, ...said) => assert.throws(ask, error => {
    assert.equal(error.code, 'PWB0011', String(error));
    for (const s of said) assert.ok(error.message.includes(s), `"${s}" was expected in: ${error.message}`);
    return true;
});
