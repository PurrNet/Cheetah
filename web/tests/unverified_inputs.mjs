// Others' inputs before the Consensus room has closed their ticks (sim.onInput, sim.addUnverifiedInput): two games in
// frames of one page, which pass each other their inputs over a BroadcastChannel beside the room, some of them changed on
// the way. Each input is given once, in order; what can't be one is refused; and the players' worlds stay the same, by the
// hashes the relay gets of them. The balancer and the relay are this machine's.
//
//   node web/tests/unverified_inputs.mjs <an installed purr> <chrome or edge>   (after `npm --prefix web run build`)
import { createServer } from 'vite';
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { createConsensus } from '../../platform/tests/consensus_local.mjs';
import { posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';
import purr from '../packages/vite/dist/index.js';

const exe = resolve(process.argv[2]), browser = resolveBrowser(process.argv[3]);
const base = join(import.meta.dirname, '.out');
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'unverified-')), root = join(folder, 'game');
const project = 'pk_pub_' + randomBytes(32).toString('hex');
const lay = await createConsensus({ projects: [project] });
const step = text => console.log(`web unverified inputs: ${text}`);

mkdirSync(join(root, 'src'), { recursive: true });
writeFileSync(join(root, 'tsconfig.json'), readFileSync(join(import.meta.dirname, 'arena/tsconfig.json')));
writeFileSync(join(root, 'src/runner.ts'), `
import { Events, Input, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";
export class Steer extends Input { turn: i32 = 0; }
export class Runner extends Simulated {
    turn: i32 = 0;
    turns: i32 = 0;
    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) { Runner.spawn({ owner: e.player }); }
    @simulate step(steer: Steer) {
        if (steer.turn !== this.turn) this.turns += 1;
        this.turn = steer.turn;
    }
}
`);
writeFileSync(join(root, 'src/main.ts'), `
import { Session, Simulation, type PlayerID, type UnverifiedInput } from "@purrnet/cheetah";
import { Runner, Steer } from "./runner";
import { game } from "./game/game.js";
const who = new URLSearchParams(location.search).get("who");
if (!who) for (const name of ["ana", "ben"]) document.body.append(Object.assign(document.createElement("iframe"), { src: "/?who=" + name }));
else {
    const sim = await Simulation.load(game, { relay: ${JSON.stringify(lay.url)}, region: "local", projectKey: ${JSON.stringify(project)} });
    const says = { room: "", players: 0, turns: [] as number[], sent: 0, disorder: 0, alone: 0, given: 0, taken: 0, twice: 0, own: 0, stopped: -1, refused: [] as unknown[], reached: -1, error: "" };
    const others = new BroadcastChannel("inputs");
    let last = -1, count = 0, first: UnverifiedInput | null = null;
    const tried = (what: () => unknown) => { try { return what(); } catch (error) { return (error as { code?: string }).code; } };
    const none = sim.onInput(() => { says.alone++; });
    none();
    const stop = sim.onInput(({ tick, input }) => {
        if (tick <= last) says.disorder++;
        last = tick;
        says.sent++;
        const player = sim.status.player as PlayerID;
        if (sim.addUnverifiedInput({ player, tick, input })) says.own++;
        first ??= { player, tick, input };
        const passed = input.slice();
        if (says.sent % 12 === 0) passed[Math.floor(Math.random() * passed.length)] = Math.floor(Math.random() * 256);
        others.postMessage({ player, tick, input: passed });
    });
    others.onmessage = ({ data }) => {
        says.given++;
        if (!sim.addUnverifiedInput(data)) return;
        says.taken++;
        if (sim.addUnverifiedInput(data)) says.twice++;
    };
    const steer = new Steer();
    let order = "";
    setInterval(async () => {
        steer.turn = Math.floor(performance.now() / 150) % 100;
        sim.setInput(steer);
        sim.frame();
        if (++count % 6) return;
        says.room = sim.status.room;
        says.players = Session.players.length;
        says.turns = sim.entities(Runner).map(runner => sim.get(runner, Runner, "turns") ?? 0);
        order = await fetch("/result?who=" + who, { method: "POST", body: JSON.stringify(says) }).then(r => r.text());
        if (order === "open") Session.open();
        else if (order === "stop") { stop(); says.stopped = says.sent; }
        else if (order === "refuse") {
            const player = (3 - sim.status.player) as PlayerID, { tick, input } = first!, ahead = last + 1000;
            // Bytes no input can have don't get as far as the program
            const { host } = (sim as unknown as { page: { host: { ask(...call: unknown[]): unknown } } }).page, { ask } = host;
            says.reached = 0;
            host.ask = (...call) => { says.reached++; return ask.apply(host, call); };
            const sizes = [0, 255, 1000, 2 ** 26].map(size => sim.addUnverifiedInput({ player, tick: last + 1, input: new Uint8Array(size) }));
            const { reached } = says;
            sim.addUnverifiedInput({ player, tick: last + 1, input: new Uint8Array(254).fill(255) });
            says.reached = says.reached === reached + 1 ? reached : -2; // What counts them does count
            host.ask = ask;
            says.refused = [...sizes, ...[{ player, tick, input }, { player, tick: ahead, input }, { player, tick: -1, input }, { player, tick: NaN, input }, { player: 0, tick: last, input },
                { player: 9, tick: last, input },
                { player, tick, input: input.buffer }, undefined].map(value => tried(() => sim.addUnverifiedInput(value as UnverifiedInput)))];
            says.refused.push(tried(() => sim.onInput(null as never)));
        } else if (order) Session.join(order);
    }, 16);
}
`);
writeFileSync(join(root, 'index.html'), '<html><head><script>onerror = e => fetch("/result?who=error", { method: "POST", body: JSON.stringify(String(e)) });' +
    'onunhandledrejection = e => onerror(e.reason && e.reason.stack || e.reason);</script></head><body><script type="module" src="/src/main.ts"></script></body></html>');

const pages = { ana: { now: null, order: '' }, ben: { now: null, order: '' } }, failures = [];
async function receive(request, response) {
    const data = await posted(request), page = pages[new URL(request.url, lay.url).searchParams.get('who')];
    if (page) page.now = JSON.parse(data);
    else failures.push(data);
    response.end(page?.order ?? '');
    if (page) page.order = '';
}
const dev = await createServer({ configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent',
    server: { host: '127.0.0.1', port: 0, watch: null }, // A file written just before may be told of late, and load the pages again
    plugins: [{ name: 'results', enforce: 'pre', configureServer(server) { server.middlewares.use('/result', receive); } }, purr({ title: 'Inputs', purr: exe, maxPlayers: 2 })] });
await dev.listen();
const shown = showPage(browser, join(folder, 'profile'), dev.resolvedUrls.local[0]);
const { ana, ben } = pages;
const sees = () => JSON.stringify({ failures, ana: ana.now, ben: ben.now }, null, 1);
const until = (what, test) => eventually(what, test, { every: 20, sees, wrong: () => failures.length && sees() });

try {
    await until('both loaded', () => ana.now && ben.now);
    assert.equal(ana.now.sent, 0, 'in no match, there are none');
    ana.order = 'open';
    await until('ana in a room', () => ana.now.room);
    ben.order = ana.now.room;
    await until('both in it', () => [ana, ben].every(p => p.now.players === 2));
    await until("each was given the other's", () => [ana, ben].every(p => p.now.taken > 200 && p.now.turns.length === 2 && p.now.turns.every(n => n > 10)));
    for (const { now } of [ana, ben]) {
        assert.deepEqual([now.disorder, now.twice, now.own, now.alone], [0, 0, 0, 0], sees());
        assert.ok(now.taken < now.given, 'the changed ones that are no input of the game are refused');
    }
    step(`each page predicted with ${ana.now.taken} and ${ben.now.taken} inputs of the other's, some of them wrong`);

    ben.order = 'refuse';
    await until('what was refused', () => ben.now.refused.length);
    assert.deepEqual(ben.now.refused, [...Array(10).fill(false), ...Array(3).fill('PWB0010')]);
    assert.equal(ben.now.reached, 0, 'sizes no input has never reach the program');
    step("what can't be an input is refused");

    ana.order = 'stop';
    await until('ana stopped listening', () => ana.now.stopped >= 0);
    const { reports } = lay;
    await until('and plays on', () => lay.reports > reports + 200);
    assert.equal(ana.now.sent, ana.now.stopped);
    assert.ok(lay.reports > 400 && lay.apart === undefined, `the worlds differ for ${lay.apart}`);
    step(`${lay.reports} worlds came out the same`);
} finally {
    await shown.stop();
    await dev.close();
    lay.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
step('passed');
process.exit(0);
