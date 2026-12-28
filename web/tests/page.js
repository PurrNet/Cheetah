// The web packages' test, in headless Chrome (web/tests/run.mjs): the runners game (web/tests/runners), built by
// purr web into tests/.out/game, loaded with @purrnet/three. It checks what a page sees: the refusals and what they
// say, a runner's model made when its player joins, placed where the match has it, moved by the page's keyboard (and
// not by what's typed into the page's own fields), its values read in plain code, commands sent, what PWB0005 says of
// the game's code failing (Crash), and the models gone when the simulation closes. Each step is a line; the first
// that fails ends it.
import { Group, Mesh, Scene } from 'three';
import { PurrError, Session, Simulation } from '@purrnet/three';
import { Simulated } from '@purrnet/cheetah';
import { bindSimulated } from '@purrnet/cheetah/binding';
import { Bump, Crash, game, Mark, Reword, Runner, Tally, Words } from '/tests/.out/game/game.js';

const say = line => fetch('/log', { method: 'POST', body: line });
const done = code => fetch('/result', { method: 'POST', body: String(code) });
const frameTime = () => new Promise(next => setTimeout(next, 16));

class Failed extends Error {}
function check(what, ok, detail = '') {
    if (!ok) throw new Failed(`${what}${detail ? `: ${detail}` : ''}`);
}

// A call that must be refused with `code`, its message saying each of `words`
async function refused(what, call, code, words) {
    try {
        await call();
    } catch (error) {
        check(`${what} is a PurrError`, error instanceof PurrError, String(error));
        check(`${what} is ${code}`, error.code === code, error.message);
        for (const word of words) check(`${what} says "${word}"`, error.message.includes(word), error.message);
        await say(`refused as it should be: ${error.message}`);
        return;
    }
    throw new Failed(`${what} wasn't refused`);
}

// Runs frames until `ready()` or `seconds` pass
async function until(sim, what, ready, seconds = 20) {
    const end = performance.now() + seconds * 1000;
    while (performance.now() < end) {
        sim.frame();
        if (ready()) return;
        await frameTime();
    }
    throw new Failed(`${what} didn't happen in ${seconds} s`);
}

try {
    const scene = new Scene();
    await refused('load(Runner)', () => Simulation.load(Runner, { scene }), 'PWB0003', ['import { game }', 'Pass `game` itself']);
    await refused('load without a scene', () => Simulation.load(game), 'PWB0011', ['scene', 'Simulation.load(game, { scene })']);
    await refused('load with removed host option', () => Simulation.load(game, { scene, host: true }), 'PWB0010', ['Session.open()']);
    await refused('load with removed join option', () => Simulation.load(game, { scene, join: 'K7QF2M' }), 'PWB0010', ['Session.join']);
    await refused('load with an unknown option', () => Simulation.load(game, { scene, canvs: true }), 'PWB0010', ['"canvs"', 'canvas']);
    await refused('load with a canvas that isn\'t an element', () => Simulation.load(game, { scene, canvas: '#game' }), 'PWB0010',
        ['renderer.domElement']);
    await refused('load with a hosting mode there is none of', () => Simulation.load(game, { scene, hosting: 'p2p' }), 'PWB0010',
        ['"single-player", "consensus", "player-hosted" or "dedicated-server"']);
    await refused('load with a start that isn\'t true or false', () => Simulation.load(game, { scene, start: 'now' }), 'PWB0010', ['true or false']);
    await refused('load with a region and no Consensus', () => Simulation.load(game, { scene, region: 'france', hosting: 'single-player' }), 'PWB0010',
        ['Consensus', 'single-player']);
    await refused('Session.join before load', () => Session.join('K7QF2M'), 'PWB0009', ['Simulation.load']);

    const canvas = document.createElement('canvas');
    document.body.append(canvas);
    const field = document.createElement('input');
    document.body.append(field);
    const alone = await Simulation.load(game, { scene, canvas, hosting: 'single-player' });
    for (let i = 0; i < 30; i++) {
        alone.frame();
        await frameTime();
    }
    check('a game that loads is in no match', alone.status.state === 'offline' && !alone.status.player && !alone.single(Tally)?.joined,
        `${alone.status.state}, player ${alone.status.player}`);
    const opens = await Session.open();
    check('a game for one player opens no match', !opens.ok && opens.message.includes('Single Player') && /Session\.start/i.test(opens.message), JSON.stringify(opens));
    Session.start();
    await until(alone, 'the match the page starts', () => alone.single(Tally)?.joined === 1);
    alone.close();

    const sim = await Simulation.load(game, { scene, canvas, start: true });
    await say('loaded');
    await refused('Session.join with no string', () => Session.join(7), 'PWB0010', ['K7QF2M']);
    const typed = await Session.join('not a code!');
    check('Session.join with a bad room code says so', !typed.ok && typed.message.includes('K7QF2M'), JSON.stringify(typed));
    await refused('a second load', () => Simulation.load(game, { scene }), 'PWB0002', ['close()']);
    await refused('models of a singleton', () => sim.models(Tally, () => new Group()), 'PWB0011', ['singleton']);
    await refused('models with no function', () => sim.models(Runner, 5), 'PWB0011', ['() => model.clone()']);
    await refused('models of a made-up component', () => sim.models({ kind: 'component', name: 'Nope', game }, () => new Group()),
        'PWB0006', ['no Nope', 'purr web']);
    await refused('models of another game\'s component',
        () => sim.models({ kind: 'component', name: 'Runner', game: { name: 'other', typesHash: '0' } }, () => new Group()),
        'PWB0008', ['"other"', 'same game.js']);

    await refused('models of a command', () => sim.models(Mark, () => new Group()), 'PWB0011', ['sim.send']);
    let made = 0;
    let runner = null;
    sim.models(Runner, entity => {
        made++;
        runner = entity;
        check('the model\'s entity is the match\'s', entity && entity.local === false && entity.alive === true);
        return new Mesh();
    });
    await refused('models of a component twice', () => sim.models(Runner, () => new Group()), 'PWB0011', ['twice']);

    // Main's match: this machine's player joins, and gets a runner at x = 2
    await until(sim, 'a runner\'s model', () => scene.children.length === 1);
    const model = scene.children[0];
    check('one model was made', made === 1, `${made}`);
    check('the model is where the runner spawned', Math.abs(model.position.x - 2) < 1e-5 && model.position.z === 0,
        `${model.position.x}, ${model.position.z}`);
    const status = sim.status;
    check('the session is connected', status.state === 'connected', JSON.stringify(status));
    check('this machine has a player', status.player >= 1, JSON.stringify(status));
    await say(`a runner's model at x = ${model.position.x}, status ${JSON.stringify(status)}`);

    // D held: the runner runs to +x (4 a second), and the model follows, blended between ticks
    window.dispatchEvent(new KeyboardEvent('keydown', { code: 'KeyD', key: 'd' }));
    const start = model.position.x;
    await until(sim, 'the runner running', () => model.position.x > start + 1, 10);
    window.dispatchEvent(new KeyboardEvent('keyup', { code: 'KeyD', key: 'd' }));
    check('it ran along x alone', Math.abs(model.position.z) < 1e-5, `${model.position.z}`);
    check('the same model all along', scene.children[0] === model && made === 1);
    await say(`the runner ran to x = ${model.position.x}`);

    // A key typed into the page's own field is the page's: the runner, once it has stopped, stays
    let last = NaN;
    await until(sim, 'the runner stopping', () => {
        const still = model.position.x === last;
        last = model.position.x;
        return still;
    });
    const typedAt = model.position.x;
    field.dispatchEvent(new KeyboardEvent('keydown', { code: 'KeyD', key: 'd', bubbles: true }));
    for (let i = 0; i < 20; i++) {
        sim.frame();
        await frameTime();
    }
    field.dispatchEvent(new KeyboardEvent('keyup', { code: 'KeyD', key: 'd', bubbles: true }));
    check('a key typed into a field moves nothing', Math.abs(model.position.x - typedAt) < 1e-5, `${typedAt} to ${model.position.x}`);

    // The match's values, in plain code
    const runners = sim.entities(Runner);
    check('entities(Runner) is the one runner', runners.length === 1 && runners[0] === runner, `${runners.length}`);
    const value = sim.get(runner, Runner);
    const expected = { speed: 4, laps: 0, team: 'Red', title: 'runner', ready: true, perks: 3, best: { number: 3, time: 1.5 },
                       splits: [], rival: null, aim: { x: 0, y: 0, z: 0 }, distance: 5000000000n };
    const json = v => JSON.stringify(v, (_, x) => typeof x === 'bigint' ? `${x}n` : x);
    check('get(runner, Runner) reads each kind of field', json(value) === json(expected), `${json(value)}`);
    const apart = Object.fromEntries(Object.keys(expected).map(field => [field, sim.get(runner, Runner, field)]));
    check('get(runner, Runner, field) reads each by its name', json(apart) === json(expected), `${json(apart)}`);
    const tally = sim.single(Tally);
    check('single(Tally) reads the singleton', tally && tally.joined === 1 && tally.last === 'joined' && tally.bumps === 0,
        json(tally));
    await say(`read ${json(value)} and ${json(tally)}`);
    await refused('get of something that isn\'t an entity', () => sim.get({ isOwner: true }, Runner), 'PWB0012', ['sim.entities']);
    await refused('get of a field it hasn\'t', () => sim.get(runner, Runner, 'pace'), 'PWB0006', ['"pace"', 'It has speed, laps,']);
    await refused('entities of a singleton', () => sim.entities(Tally), 'PWB0006', ['Tally, a singleton']);
    await refused('single of a component', () => sim.single(Runner), 'PWB0006', ['singletons']);

    // Texts in containers, read as a simulated class's fields, which the page keeps while the program says nothing of
    // them changed: one that takes another's number in the packet, as long as it, is the new one
    class Kept extends Simulated {}
    bindSimulated(Kept, { game, name: 'Words', component: Words, statics: null, staticFields: {}, commands: {}, views: [], heard: [], shown: [],
        fields: { tallies: 'tallies', groups: 'groups', tags: 'tags', lines: 'lines', slots: 'slots' } });
    await until(sim, 'the words', () => sim.entities(Words).length === 1);
    const [words] = sim.entities(Words), kept = sim.entities(Kept)[0];
    const said = [() => [...kept.tallies], () => [...kept.groups], () => [...kept.tags], () => kept.lines, () => kept.slots];
    const were = said.map(read => json(read()));
    check('texts in containers are read', json(were.map(JSON.parse)) === json([[['one', 1], ['two', 2]], [[1, ['one']], [2, ['two']]],
        ['one', 'two'], [['one'], ['two', 'three']], [{ name: 'one', count: 1 }]]), json(were));
    const now = [[['one', 1], ['six', 2]], [[1, ['one']], [2, ['six']]], ['one', 'six'], [['one'], ['two', 'seven']], [{ name: 'six', count: 1 }]];
    for (let which = 0; which < now.length; which++) {
        sim.send(Reword, { which }, words);
        await until(sim, `${were[which]} said otherwise (${json(now[which])})`, () => json(said[which]()) === json(now[which]), 10);
        said.forEach((read, i) => check(`text ${i} after ${which}`, json(read()) === (i > which ? were[i] : json(now[i])), json(read())));
    }
    await say(`texts in containers said otherwise: ${json(now)}`);

    // Commands, as this machine's player: for the runner, and for the match
    await refused('a command for an entity sent with none', () => sim.send(Mark, { at: { x: 1, y: 2, z: 3 } }), 'PWB0013',
        ['sim.send(Mark, { ... }, entity)']);
    await refused('a command for the match sent to an entity', () => sim.send(Bump, {}, runner), 'PWB0013', ['leave the entity out']);
    await refused('a command\'s value of the wrong kind', () => sim.send(Mark, { at: 5 }, runner), 'PWB0013',
        ['Mark takes', 'THREE.Vector3', '`at`, not 5']);
    await refused('a command\'s value it hasn\'t', () => sim.send(Mark, { at: { x: 0, y: 0, z: 0 }, nope: 1 }, runner), 'PWB0013',
        ['"nope"', 'at, note']);
    sim.send(Mark, { at: { x: 1, y: 2, z: 3 } }, runner);
    // Values are blended between ticks, as the models are placed: aim reaches what was sent at the tick's end
    await until(sim, 'Mark run by the match', () => sim.get(runner, Runner).aim.z === 3);
    const marked = sim.get(runner, Runner);
    const batch = sim.findAll(Runner);
    const directions = new Float32Array(3);
    check('batch copies the blended vector from the live game', batch.copyTo(directions, 'aim') === 1 &&
        directions[0] === marked.aim.x && directions[1] === marked.aim.y && directions[2] === marked.aim.z);
    batch.read(rows => check('batch reads the same speed', rows.count === 1 && rows.field('speed')(0) === marked.speed));
    check('Mark set what it was sent, its note its default', json(marked.aim) === json({ x: 1, y: 2, z: 3 })
        && marked.title === 'marked' && json(marked.splits) === '[1]', json(marked));
    sim.send(Mark, { at: { x: 0, y: 0, z: 1 }, note: 'héllo ✓' }, runner);
    await until(sim, 'a second Mark run', () => sim.get(runner, Runner).splits.length === 2);
    check('a text sent comes back the same', sim.get(runner, Runner).title === 'héllo ✓', sim.get(runner, Runner).title);
    sim.send(Bump);
    sim.send(Bump, { by: 2 });
    await until(sim, 'two Bumps run', () => sim.single(Tally).bumps === 3);
    check('Bump knows who sent it', sim.single(Tally).lastBy === sim.status.player, json(sim.single(Tally)));
    for (let i = 0; i < 300; i++) sim.send(Bump); // Past what the session holds at once: they wait their turn
    await until(sim, 'all 300 Bumps of a burst delivered', () => sim.single(Tally).bumps === 303);
    sim.send(Bump);
    await until(sim, 'the channel accepts another Bump', () => sim.single(Tally).bumps === 304);
    await say(`commands ran: ${json(sim.get(runner, Runner))}, ${json(sim.single(Tally))}`);

    // The game's code fails (Crash, its Debug.Assert in CheckBumps): PWB0005 says what the runtime said, the game's
    // line and the one that called it, from the build's line table, and what the program printed before
    const source = (await (await fetch('/tests/runners/game.purr')).text()).split(/\r?\n/);
    const lineOf = text => source.findIndex(line => line.includes(text)) + 1;
    const assertLine = lineOf('Debug.Assert(bumps'), callLine = lineOf('CheckBumps(tally');
    const heard = [];
    window.addEventListener('purr:failure', event => heard.push(event.detail));
    sim.send(Crash);
    let failure = null;
    try {
        await until(sim, 'Crash stopping the program', () => false);
    } catch (error) {
        failure = error;
    }
    check('the failure is a PurrError', failure instanceof PurrError, String(failure && failure.stack || failure));
    check('the failure is PWB0005', failure.code === 'PWB0005', failure.message);
    for (const words of ['bumps went past the limit', `game.purr:${assertLine}`, 'crashing past 0', `game.purr:${callLine}`,
                         'Fix game.purr:']) {
        check(`PWB0005 says "${words}"`, failure.message.includes(words), failure.message);
    }
    check('PWB0005 is at the Debug.Assert\'s line', failure.at && /runners[\\/]game\.purr$/.test(failure.at.file)
        && failure.at.line === assertLine, json(failure.at));
    check('PWB0005\'s trace goes on to the line that called it', failure.trace && failure.trace[1]
        && failure.trace[1].line === callLine, json(failure.trace));
    check('PWB0005 has what the runtime said', failure.reason.startsWith('assertion failed at '), failure.reason);
    check('PWB0005 has what the program printed', failure.output.includes('crashing past 0'), json(failure.output));
    check('the page heard it (purr:failure)', heard.length === 1 && heard[0] === failure, `${heard.length}`);
    await refused('a frame after the failure', () => sim.frame(), 'PWB0005', ['bumps went past the limit']);
    await say(`failed as it should: ${failure.message}`);

    sim.close();
    check('closing takes the models away', scene.children.length === 0, `${scene.children.length} left`);
    await refused('a frame after close', () => sim.frame(), 'PWB0009', ['Simulation.load']);
    check('closed runtime released its WASM instance', !window.Purr.exports() && !window.Purr.memory());

    // Load the shipped page script each time, including its real WASM threads.
    const live = await Simulation.load(game, { scene, canvas, start: true });
    await until(live, 'new match after close', () => live.single(Tally)?.joined === 1);
    live.send(Bump, { by: 2 });
    await until(live, 'Bump before reload', () => live.single(Tally)?.bumps === 2);
    for (let i = 0; i < 10; ++i) {
        const previous = window.Purr;
        check('checkpoint migrated on reload ' + i, await live.reload(game));
        check('retired WASM instance ' + i, previous !== window.Purr && !previous.memory() && !previous.exports());
        await until(live, 'game state after reload ' + i, () => live.single(Tally)?.bumps === 2);
    }
    for (let i = 0; i < 4096; i++) live.send(Bump);
    await refused('a full channel refuses the next Bump', () => live.send(Bump), 'PWB0014', ['send(Bump, ...)', 'too many commands are waiting']);
    live.close();
    check('last runtime released', !window.Purr.exports() && !window.Purr.memory());
    await say('10 live WASM replacements kept the match and released old instances');
    await say('passed');
    await done(0);
} catch (error) {
    await say(`FAILED: ${error instanceof Failed ? error.message : error && error.stack || error}`);
    await done(1);
}
