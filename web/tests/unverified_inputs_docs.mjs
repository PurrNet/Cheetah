// The Consensus page's own example of others' inputs over WebRTC (docs/pages/consensus.md), as it's written there: four
// pages in frames of one page. Ana and Ben pass each other their inputs. Cy, who isn't in the room, says to be Ben, and Ana
// closes the connection. Cy comes into the room and says to have Ben's certificate, and both ends refuse a connection that
// Ana makes for Cy and that ends at Ben. Ben, whose page closes no connection of its own, leaves and takes his seat again
// with the same certificate while Ana's page stands still, and only a new connection counts. Ana goes straight to Cy's room,
// with no leave: the channel and an offer of the last room are over, and the connection to Cy that she makes as she hears
// she's in is used, until he opens a second channel on it. Last, Cy and Dee, in another room, say to have the certificates
// of Ben and Ana, and both ends refuse a connection between the two rooms. The pages pass on the offers and answers here, as
// the example leaves that to the game.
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
if (!who) for (const name of ["ana", "ben", "cy", "dee"]) document.body.append(Object.assign(document.createElement("iframe"), { src: "/?who=" + name }));
else {
    // The channel the example makes for each connection, which it keeps to itself
    const channels = new WeakMap<RTCPeerConnection, RTCDataChannel>(), makes = RTCPeerConnection.prototype.createDataChannel;
    RTCPeerConnection.prototype.createDataChannel = function (...how) {
        const channel = makes.apply(this, how);
        channels.set(this, channel);
        return channel;
    };
    // What a page closes is noted. Ben's closes nothing, so that the others' have to, and neither end of a held one goes, so
    // that each has to refuse it by itself
    const closed = new Set<RTCPeerConnection>(), held = new Set<RTCPeerConnection>(), closes = RTCPeerConnection.prototype.close;
    RTCPeerConnection.prototype.close = function () {
        closed.add(this);
        if (who !== "ben" && !held.has(this)) closes.call(this);
    };
    const { connectTo, sim } = await import("./example");
    const { Peer } = await import("./peer");
    // Its connections to the other pages, each by a name of its own, and the room each was made in
    const connections = new Map<string, { peer: RTCPeerConnection; channel: RTCDataChannel; room: string }>();
    const says = { room: "", player: 0, players: 0, left: 0, went: 0, kept: 0, paused: false, taken: 0,
        calls: {} as Record<number, number>, claims: {} as Record<number, string>, named: {} as Record<string, string>,
        got: {} as Record<string, number>, state: {} as Record<string, string>, over: {} as Record<string, boolean> };
    Session.onDisconnected(() => { says.left++; });
    Session.onPlayerLeft(() => { says.went++; });
    const add = sim.addUnverifiedInput.bind(sim);
    sim.addUnverifiedInput = unverified => {
        says.calls[unverified.player] = (says.calls[unverified.player] ?? 0) + 1; // Used or not
        const taken = add(unverified);
        if (taken) says.taken++;
        return taken;
    };
    const signal = new BroadcastChannel("signal");
    const send = (to: string, id: string, what: object) => signal.postMessage({ to, from: who, id, ...what });
    const settled = (peer: RTCPeerConnection) => new Promise<void>(done => {
        const look = () => { if (peer.iceGatheringState === "complete" || peer.signalingState === "closed") done(); };
        peer.addEventListener("icegatheringstatechange", look);
        look();
    });
    // To the page of player \`as\`, by the example, or as one that isn't in the room makes its own for 0, by the right name
    function make(id: string, as: number, name = "") {
        const peer = as ? connectTo(as as PlayerID) : new RTCPeerConnection();
        if (!peer) throw new Error("no connection to player " + as);
        const channel = as ? channels.get(peer)! : peer.createDataChannel(name);
        connections.set(id, { peer, channel, room: sim.status.room });
        if (id === "copied" || id === "rooms") held.add(peer);
        says.got[id] = 0;
        peer.addEventListener("datachannel", ({ channel: theirs }) => {
            says.named[id] = theirs.label;
            theirs.addEventListener("message", () => { says.got[id]!++; });
        });
        return peer;
    }
    async function offer(other: string, id: string, as: number, here: number) {
        const peer = make(id, as);
        await peer.setLocalDescription();
        await settled(peer);
        if (other !== "nobody") send(other, id, { offer: peer.localDescription!.toJSON(), as: here, name: channels.get(peer)!.label.split(" ").reverse().join(" ") });
    }
    // Whom to connect to as soon as the page is in the next room, and by which id
    let greet: [string, string] | null = null;
    Session.onConnected(() => {
        const [other, id] = greet ?? [], as = Session.players.find(player => player !== sim.status.player);
        greet = null;
        if (other && id) void offer(other, id, as!, sim.status.player);
    });
    signal.onmessage = async ({ data }) => {
        if (data.to !== who) return;
        if (data.offer) {
            while (data.as && !Session.players.includes(data.as)) await new Promise(done => setTimeout(done, 20));
            const peer = make(data.id, data.as, data.name);
            await peer.setRemoteDescription(data.offer);
            await peer.setLocalDescription();
            await settled(peer);
            send(data.from, data.id, { answer: peer.localDescription!.toJSON() });
        } else await connections.get(data.id)!.peer.setRemoteDescription(data.answer);
    };
    const steer = new Steer();
    let count = 0;
    setInterval(async () => {
        if (!says.paused) {
            steer.turn = Math.floor(performance.now() / 100) % 100;
            sim.setInput(steer);
            sim.frame();
            // Whatever the frame said, none is left of a room the page isn't in any more
            for (const { peer, room } of connections.values()) if (room !== sim.status.room && !closed.has(peer)) says.kept++;
        }
        if (++count % 6) return;
        for (const [id, { peer, channel }] of connections) {
            says.state[id] = channel.readyState;
            says.over[id] = closed.has(peer);
        }
        says.room = sim.status.room;
        says.player = sim.status.player;
        says.players = Session.players.length;
        says.claims = Object.fromEntries(sim.entities(Peer).map(peer => [peer.owner, peer.fingerprint]));
        const order = await fetch("/result?who=" + who, { method: "POST", body: JSON.stringify(says) }).then(r => r.text());
        const [what, ...rest] = order.split(" ");
        if (what === "open") Session.open();
        else if (what === "join") {
            greet = rest[1] ? [rest[1], rest[2]!] : null;
            Session.join(rest[0]!);
        }
        else if (what === "leave") Session.leave();
        else if (what === "claim") sim.entities(Peer).find(peer => peer.isOwner)!.connectsWith(decodeURIComponent(rest[0]!));
        else if (what === "twice") connections.get(rest[0]!)!.peer.createDataChannel(connections.get(rest[0]!)!.channel.label);
        else if (what === "pause") says.paused = !says.paused;
        else if (what === "connect") { // To whom, by which id, as which player they are here, and as which this one is there
            const [other, id, as, here] = rest as [string, string, string, string];
            await offer(other, id, Number(as), Number(here));
        }
    }, 16);
}
`);
writeFileSync(join(root, 'index.html'), '<html><head><script>onerror = e => fetch("/result?who=error", { method: "POST", body: JSON.stringify(String(e)) });' +
    'onunhandledrejection = e => onerror(e.reason && e.reason.stack || e.reason);</script></head><body><script type="module" src="/src/main.ts"></script></body></html>');

const pages = { ana: { now: null, orders: [] }, ben: { now: null, orders: [] }, cy: { now: null, orders: [] }, dee: { now: null, orders: [] } }, failures = [];
async function receive(request, response) {
    const data = await posted(request), one = pages[new URL(request.url, lay.url).searchParams.get('who')];
    if (one) one.now = JSON.parse(data);
    else failures.push(data);
    response.end(one?.orders.shift() ?? '');
}
const dev = await createServer({ configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent',
    server: { host: '127.0.0.1', port: 0, watch: null }, // A file written just before may be told of late, and load the pages again
    plugins: [{ name: 'results', enforce: 'pre', configureServer(server) { server.middlewares.use('/result', receive); } }, purr({ title: 'Inputs', purr: exe, maxPlayers: 3 })] });
await dev.listen();
const shown = showPage(browser, join(folder, 'profile'), dev.resolvedUrls.local[0]);
const { ana, ben, cy, dee } = pages;
const sees = () => JSON.stringify({ failures, ana: ana.now, ben: ben.now, cy: cy.now, dee: dee.now }, null, 1);
const until = (what, test) => eventually(what, test, { every: 20, sees, wrong: () => failures.length && sees() });

try {
    await until('all loaded', () => ana.now && ben.now && cy.now && dee.now);
    ana.orders.push('open');
    await until('ana in a room', () => ana.now.room);
    ben.orders.push('join ' + ana.now.room);
    await until('ben in it', () => [ana, ben].every(p => p.now.players === 2));
    ana.orders.push(`connect ben ben ${ben.now.player} ${ana.now.player}`);
    await until("each has the other's inputs", () => [ana, ben].every(p => p.now.taken > 60));
    step('two players predict with what they send each other');

    ana.orders.push(`connect cy forged ${ben.now.player} 0`);
    await until('ana closed the one to cy', () => ana.now.over.forged);
    const { taken } = ana.now;
    await until("and still has ben's", () => ana.now.taken > taken + 60);
    assert.equal(cy.now.got.forged, 0, sees());
    step("another's connection in a player's name is closed");

    // Ana's connection for Cy ends at Ben, as when Cy passes her offer on to him and his answer back
    cy.orders.push('join ' + ana.now.room);
    await until('cy in the room as well', () => [ana, ben, cy].every(p => p.now.players === 3) && ana.now.claims[cy.now.player]);
    cy.orders.push('claim ' + encodeURIComponent(ana.now.claims[ben.now.player]));
    await until("cy says to have ben's certificate", () => [ana, ben].every(p => p.now.claims[cy.now.player] === p.now.claims[ben.now.player]));
    ana.orders.push(`connect ben copied ${cy.now.player} ${ana.now.player}`);
    await until('it is connected, and both refuse it', () => [ana, ben].every(p => p.now.named.copied && p.now.over.copied));
    const used = { ana: ana.now.taken, ben: ben.now.taken };
    await until('the one between them is still used', () => ana.now.taken > used.ana + 60 && ben.now.taken > used.ben + 60);
    assert.deepEqual([ana.now.calls[cy.now.player], ana.now.got.copied, ben.now.got.copied], [undefined, 0, 0], sees());
    step("a player who says to have another's certificate isn't taken for them");
    cy.orders.push('leave');
    await until('cy gone', () => !cy.now.room && [ana, ben].every(p => p.now.players === 2));

    // Ben's page has one certificate throughout, so only his Peer says that he left
    const { room } = ana.now, went = ana.now.went;
    ana.orders.push('pause');
    await until('ana stands still', () => ana.now.paused);
    ben.orders.push('leave');
    await until('ben gone', () => !ben.now.room);
    ben.orders.push('join ' + room);
    await until('ben back', () => ben.now.room === room && ben.now.players === 2);
    ana.orders.push('pause');
    await until("the channel of ben's last stay is over", () => ana.now.over.ben && ben.now.state.ben === 'closed');
    ana.orders.push(`connect ben again ${ben.now.player} ${ana.now.player}`);
    const since = { ana: ana.now.taken, ben: ben.now.taken };
    await until('and a new one is used', () => ana.now.taken > since.ana + 60 && ben.now.taken > since.ben + 60);
    step(`a seat taken again needs another connection (${ana.now.went - went} times ana was told that ben left)`);

    ana.orders.push(`connect nobody late ${ben.now.player} 0`);
    await until('ana with an offer nobody answered', () => ana.now.over.late === false);
    cy.orders.push('open');
    await until('cy in a room', () => cy.now.room && cy.now.room !== ana.now.room);
    const before = { ana: ana.now.taken, cy: cy.now.taken };
    ana.orders.push(`join ${cy.now.room} cy cy`);
    await until("ana in cy's room", () => ana.now.room === cy.now.room && ana.now.players === 2 && cy.now.players === 2);
    await until("ben's channel is closed", () => ben.now.state.again === 'closed' && ana.now.over.again && ana.now.over.late);
    const last = ben.now.got.again;
    assert.deepEqual([ana.now.left, ana.now.kept], [0, 0], 'she left the first by joining the other, and no connection stayed');
    await until("each has the other's inputs in it", () => ana.now.got.cy > 60 && ana.now.taken > before.ana + 60 && cy.now.taken > before.cy + 60);
    assert.equal(ana.now.over.cy, false, 'and the room told after it left the connection made as she came in');
    assert.equal(ben.now.got.again, last, sees());
    assert.ok(lay.apart === undefined, `the worlds differ for ${lay.apart}`);
    step('a room joined from another starts with no connection of the last');

    cy.orders.push('twice cy');
    await until('ana closed a connection with a second channel', () => ana.now.over.cy);
    step('a page gets one channel from another');

    // The two rooms have the same seats
    ben.orders.push('leave');
    await until('ben gone again', () => !ben.now.room);
    ben.orders.push('open');
    await until('ben in a room of his own', () => ben.now.room);
    dee.orders.push('join ' + ben.now.room);
    await until('dee in it', () => [ben, dee].every(p => p.now.players === 2) && ben.now.claims[ben.now.player]);
    assert.deepEqual([ben.now.player, dee.now.player], [cy.now.player, ana.now.player], sees());
    const [anas, bens] = [ana, ben].map(p => p.now.claims[p.now.player]);
    cy.orders.push('claim ' + encodeURIComponent(bens));
    dee.orders.push('claim ' + encodeURIComponent(anas));
    await until("cy and dee say to have the others' certificates", () => ana.now.claims[cy.now.player] === bens && ben.now.claims[dee.now.player] === anas);
    const calls = [ana.now.calls[cy.now.player], ben.now.calls[dee.now.player]];
    ana.orders.push(`connect ben rooms ${cy.now.player} ${dee.now.player}`);
    await until('the rooms are connected, and both refuse it', () => [ana, ben].every(p => p.now.named.rooms && p.now.over.rooms));
    await new Promise(done => setTimeout(done, 500));
    assert.deepEqual([ana.now.calls[cy.now.player], ben.now.calls[dee.now.player], ana.now.got.rooms, ben.now.got.rooms], [...calls, 0, 0], sees());
    step('a connection between two rooms is not used');
} finally {
    await shown.stop();
    await dev.close();
    lay.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
step('passed');
process.exit(0);
