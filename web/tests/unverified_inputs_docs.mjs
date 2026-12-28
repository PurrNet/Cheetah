// The Consensus page's own example of others' inputs over WebRTC (docs/pages/consensus.md), as it's written there: three
// pages in frames of one page. Ana and Ben pass each other their inputs; Cy, who isn't in the room, says to be Ben and
// neither gets Ana's inputs nor is heard; and Ana goes straight to Cy's room, with no leave, where Ben's channel is over
// and Cy's is used. Ana, Ben and Cy make their connections here, as the example leaves that to the game.
//
//   node web/tests/unverified_inputs_docs.mjs <an installed purr> <chrome or edge>   (after `npm --prefix web run build`)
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
const folder = mkdtempSync(join(base, 'unverified-docs-')), root = join(folder, 'game');
const project = 'pk_pub_' + randomBytes(32).toString('hex');
const lay = await createConsensus({ projects: [project] });
const step = text => console.log(`web unverified inputs of the docs: ${text}`);

const page = readFileSync(join(import.meta.dirname, '../../docs/pages/consensus.md'), 'utf8');
const example = file => {
    const code = new RegExp('^```ts web file=' + file + ' project=unverified\\n([^]*?)^```', 'm').exec(page)?.[1];
    assert.ok(code, `the page has ${file}`);
    return code;
};
mkdirSync(join(root, 'src'), { recursive: true });
writeFileSync(join(root, 'tsconfig.json'), readFileSync(join(import.meta.dirname, 'arena/tsconfig.json')));
writeFileSync(join(root, 'src/peer.ts'), example('peer.ts'));
writeFileSync(join(root, 'src/steer.ts'), `
import { Input, simulate, Simulated, type i32 } from "@purrnet/cheetah";
export class Steer extends Input { turn: i32 = 0; }
export class Runner extends Simulated { turn: i32 = 0; @simulate step(steer: Steer) { this.turn = steer.turn; } }
`);
const load = 'await Simulation.load(game)';
assert.ok(example('main.ts').includes(load));
writeFileSync(join(root, 'src/example.ts'), example('main.ts').replace(load,
    `await Simulation.load(game, { relay: ${JSON.stringify(lay.url)}, region: "local", projectKey: ${JSON.stringify(project)} })`) + '\nexport { sim };\n');
writeFileSync(join(root, 'src/main.ts'), `
import { Session, type PlayerID } from "@purrnet/cheetah";
import { Steer } from "./steer";
const who = new URLSearchParams(location.search).get("who");
if (!who) for (const name of ["ana", "ben", "cy"]) document.body.append(Object.assign(document.createElement("iframe"), { src: "/?who=" + name }));
else {
    const { certificate, connected, sim } = await import("./example");
    // Its connections to the other pages, each by a name of its own
    const connections = new Map<string, { peer: RTCPeerConnection; channel: RTCDataChannel }>();
    const says = { room: "", player: 0, players: 0, left: 0, kept: 0, taken: 0, forged: 0, got: {} as Record<string, number>, state: {} as Record<string, string> };
    Session.onDisconnected(() => { says.left++; });
    // What the example's own listener, which came first, left open as a room begins
    Session.onConnected(() => { for (const { channel } of connections.values()) if (channel.readyState === "open") says.kept++; });
    // One that says it's of this tick is of the test's own making, and no input
    const FORGED = 0x7fffffff, add = sim.addUnverifiedInput.bind(sim);
    sim.addUnverifiedInput = unverified => {
        if (unverified.tick === FORGED) says.forged++;
        const taken = add(unverified);
        if (taken) says.taken++;
        return taken;
    };
    const signal = new BroadcastChannel("signal");
    const send = (to: string, id: string, what: object) => signal.postMessage({ to, from: who, id, ...what });
    const settled = (peer: RTCPeerConnection) => new Promise<void>(done => {
        const look = () => { if (peer.iceGatheringState === "complete") done(); };
        peer.onicegatheringstatechange = look;
        look();
    });
    function make(other: string, id: string, as: number) {
        const peer = new RTCPeerConnection({ certificates: [certificate] });
        const channel = peer.createDataChannel("inputs", { negotiated: true, id: 0, ordered: false, maxRetransmits: 0 });
        connections.set(id, { peer, channel });
        says.got[id] = 0;
        channel.addEventListener("message", () => { says.got[id]!++; });
        channel.addEventListener("open", () => { if (as) connected(as as PlayerID, peer, channel); });
        return peer;
    }
    signal.onmessage = async ({ data }) => {
        if (data.to !== who) return;
        if (data.offer) {
            const peer = make(data.from, data.id, data.as);
            await peer.setRemoteDescription(data.offer);
            await peer.setLocalDescription();
            await settled(peer);
            send(data.from, data.id, { answer: peer.localDescription!.toJSON() });
        } else await connections.get(data.id)!.peer.setRemoteDescription(data.answer);
    };
    const steer = new Steer();
    let count = 0;
    setInterval(async () => {
        steer.turn = Math.floor(performance.now() / 100) % 100;
        sim.setInput(steer);
        sim.frame();
        if (++count % 6) return;
        for (const [id, { channel }] of connections) {
            says.state[id] = channel.readyState;
            if (!id.includes("forged") || channel.readyState !== "open" || who !== "cy") continue;
            const message = new Uint8Array(8);
            new DataView(message.buffer).setUint32(0, FORGED);
            channel.send(message);
        }
        says.room = sim.status.room;
        says.player = sim.status.player;
        says.players = Session.players.length;
        const order = await fetch("/result?who=" + who, { method: "POST", body: JSON.stringify(says) }).then(r => r.text());
        const [what, ...rest] = order.split(" ");
        if (what === "open") Session.open();
        else if (what === "join") Session.join(rest[0]!);
        else if (what === "connect") { // To whom, by which id, as which player they are here, and as which this one is there
            const [other, id, as, here] = rest as [string, string, string, string];
            const peer = make(other, id, Number(as));
            await peer.setLocalDescription();
            await settled(peer);
            send(other, id, { offer: peer.localDescription!.toJSON(), as: Number(here) });
        }
    }, 16);
}
`);
writeFileSync(join(root, 'index.html'), '<html><head><script>onerror = e => fetch("/result?who=error", { method: "POST", body: JSON.stringify(String(e)) });' +
    'onunhandledrejection = e => onerror(e.reason && e.reason.stack || e.reason);</script></head><body><script type="module" src="/src/main.ts"></script></body></html>');

const pages = { ana: { now: null, orders: [] }, ben: { now: null, orders: [] }, cy: { now: null, orders: [] } }, failures = [];
async function receive(request, response) {
    const data = await posted(request), one = pages[new URL(request.url, lay.url).searchParams.get('who')];
    if (one) one.now = JSON.parse(data);
    else failures.push(data);
    response.end(one?.orders.shift() ?? '');
}
const dev = await createServer({ configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent',
    server: { host: '127.0.0.1', port: 0 },
    plugins: [{ name: 'results', enforce: 'pre', configureServer(server) { server.middlewares.use('/result', receive); } }, purr({ title: 'Inputs', purr: exe, maxPlayers: 2 })] });
await dev.listen();
const shown = showPage(browser, join(folder, 'profile'), dev.resolvedUrls.local[0]);
const { ana, ben, cy } = pages;
const sees = () => JSON.stringify({ failures, ana: ana.now, ben: ben.now, cy: cy.now }, null, 1);
const until = (what, test) => eventually(what, test, { every: 20, sees, wrong: () => failures.length && sees() });

try {
    await until('all loaded', () => ana.now && ben.now && cy.now);
    ana.orders.push('open');
    await until('ana in a room', () => ana.now.room);
    ben.orders.push('join ' + ana.now.room);
    await until('ben in it', () => [ana, ben].every(p => p.now.players === 2));
    ana.orders.push(`connect ben ben ${ben.now.player} ${ana.now.player}`);
    await until("each has the other's inputs", () => [ana, ben].every(p => p.now.taken > 60));
    step('two players predict with what they send each other');

    ana.orders.push(`connect cy forged ${ben.now.player} 0`);
    await until('cy connected to ana', () => cy.now.state.forged === 'open' && ana.now.got.forged > 20);
    const { taken } = ana.now;
    await until("and ana still has ben's", () => ana.now.taken > taken + 60);
    assert.deepEqual([ana.now.forged, cy.now.got.forged], [0, 0], sees());
    step("another's connection in a player's name is neither heard nor told");

    cy.orders.push('open');
    await until('cy in a room', () => cy.now.room && cy.now.room !== ana.now.room);
    ana.orders.push('join ' + cy.now.room);
    await until("ana in cy's room", () => ana.now.room === cy.now.room && ana.now.players === 2 && cy.now.players === 2);
    assert.deepEqual([ana.now.left, ana.now.kept], [0, 0], 'she left the first by joining the other, and no channel stayed open');
    await until("ben's channel is closed", () => ben.now.state.ben === 'closed' && ana.now.state.ben === 'closed');
    cy.orders.push(`connect ana cy ${ana.now.player} ${cy.now.player}`);
    const before = { ana: ana.now.taken, cy: cy.now.taken, ben: ben.now.got.ben };
    await until("each has the other's inputs in it", () => ana.now.taken > before.ana + 60 && cy.now.taken > before.cy + 60);
    assert.equal(ben.now.got.ben, before.ben, sees());
    assert.equal(ana.now.forged, 0, sees());
    assert.ok(lay.apart === undefined, `the worlds differ for ${lay.apart}`);
    step('a room joined from another starts with no channel of the last');
} finally {
    await shown.stop();
    await dev.close();
    lay.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
step('passed');
process.exit(0);
