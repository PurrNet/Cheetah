// Consensus rooms of a page: Simulation.load's region, a dev server that signs in by a
// link and registers the build a room waits for, a second page in the room, which plays on when the one that opened it
// leaves, a save that waits until its page left, a match with a pass for each, rooms of the dev server's pages with no project (by code and by link), and `vite build`
// registering what it made or warning that it has no project. The balancer, the relay and purrnet.dev are this machine's.
//
//   node web/tests/consensus.mjs <an installed purr> <chrome or edge>   (after `npm --prefix web run build`)
import { build, createServer } from 'vite';
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer as createHttp, get } from 'node:http';
import { join, resolve } from 'node:path';
import { createConsensus } from '../../platform/tests/consensus_local.mjs';
import { consensusBuilds } from '../../platform/tests/consensus_replays.mjs';
import { posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';
import purr from '../packages/vite/dist/index.js';

const exe = resolve(process.argv[2]), browser = resolveBrowser(process.argv[3]);
const base = join(import.meta.dirname, '.out');
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'consensus-')), root = join(folder, 'game'), config = join(folder, 'config');
const project = 'pk_pub_' + randomBytes(32).toString('hex');
const account = 'pk_' + randomBytes(32).toString('hex'), publisher = 'pcp_' + randomBytes(32).toString('hex');
const lay = await createConsensus({ projects: [project], registered: [], regions: ['far', 'local'], hosts: { far: 'far.invalid' } });
const site = await consensusBuilds({ tokens: { [account]: 'account', [publisher]: 'publisher' }, registered: lay.registered });
const { asked, at } = site;
// The pages' counts (telemetry.mjs), which a browser with no window sends only as another, below
const counted = [], counts = createHttp(async (request, response) => {
    if (request.method === 'POST') counted.push(JSON.parse(await posted(request)));
    response.writeHead(204, { 'access-control-allow-origin': '*', 'access-control-allow-headers': 'content-type' }).end();
});
await new Promise(done => counts.listen(0, '127.0.0.1', done));
Object.assign(process.env, { PURRNET_API: `${at}/api`, PURRNET_CONFIG: config });
delete process.env.PURR_CONSENSUS_PUBLISHER_TOKEN;
const signedIn = join(config, 'web-account.json');
const step = text => console.log(`web consensus: ${text}`);

const probe = speed => 'import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";\n' +
    'export class Probe extends Simulated {\n  ticks: i32 = 0;\n  speed: i32 = 0;\n  static here: i32 = 0;\n' +
    '  @on(Events.Started) static start() { Probe.spawn({}); }\n' +
    '  @on(Events.PlayerJoined) static joined() { Probe.here += 1; }\n' +
    '  @on(Events.PlayerLeft) static left() { Probe.here -= 1; }\n' +
    `  @simulate step() { this.speed = ${speed}; this.ticks += 1; }\n}\n`;
// What each page sends the others beside the match: a wave to everyone, and a whisper to those who came before it
const wave = 'import { MatchPacket, type i32 } from "@purrnet/cheetah";\nimport type { Probe } from "./probe";\n' +
    'export class Wave extends MatchPacket {\n  count: i32 = 0;\n  who = "";\n  sound = new Uint8Array();\n  of: Probe | null = null;\n}\n' +
    'export class Whisper extends MatchPacket { }\n';
const main = key => [
    'import { Simulation, Session } from "@purrnet/cheetah";',
    'import { Probe } from "./probe";',
    'import { Wave, Whisper } from "./wave";',
    'import { game } from "./game/game.js";',
    'import { addInvite } from "./invite";',
    `const sim = await Simulation.load(game, { relay: ${JSON.stringify(lay.url)}, region: "local", projectKey: ${key}, start: true });`,
    'const who = new URLSearchParams(location.search).get("who") ?? "";',
    'let gone = "", count = 0, reloads = 0; addEventListener("purr:reloaded", () => { reloads++; }); Session.onDisconnected(d => { gone = d.reason + ": " + d.message; });',
    'const heard = []; Session.onConnected(() => heard.push("in with " + Session.players)); Session.onRoomChanged(r => heard.push("room " + r)); Session.onPlayerJoined(p => heard.push("joined " + p));',
    'Session.onPlayerLeft(p => heard.push("left " + p)); Session.onHostChanged(h => heard.push("host " + h));',
    'let result = null; const tell = call => { result = null; call.then(r => { result = r; }); };',
    'const waves = {}, whispers = {};',
    'Session.onPacket(Wave, (sender, w) => { waves[sender] = { count: w.count, who: w.who, sound: w.sound.length + w.sound[199], of: w.of instanceof Probe && w.of.alive }; });',
    'Session.onPacket(Whisper, sender => { whispers[sender] = true; });',
    'if (new URLSearchParams(location.search).get("invite")) addInvite(sim);',
    // Awaited before the page runs a frame of its own
    'const early = new URLSearchParams(location.search).get("early"), first = early && await Session.join(early);',
    'setInterval(async () => { sim.frame(); if (++count % 6) return;',
    '  const p = sim.entities(Probe)[0] as any;',
    '  if (sim.status.state === "connected") {',
    '    const w = new Wave(); w.count = count; w.who = who; w.sound = new Uint8Array(200).fill(7); w.of = p ?? null; Session.sendPacket(w);',
    '    Session.sendPacket(new Whisper(), Session.players.filter(other => other < sim.status.player));',
    '  }',
    '  const says = document.querySelector("purr-edits")?.shadowRoot?.querySelector("[role=status]")?.textContent ?? "";',
    '  const order = await fetch("/result?who=" + who, { method: "POST", body: JSON.stringify({ ...sim.status, hostless: sim.hostless, sessionRegion: Session.region,',
    '    ticks: p?.ticks, speed: p?.speed, here: Probe.here, waves, whispers, gone, says, reloads, count, heard, result, first, players: Session.players,',
    '    invite: document.querySelector("#invite output")?.textContent }) }).then(r => r.text());',
    '  if (order === "open") { gone = ""; tell(Session.open()); }',
    '  else if (order.startsWith("open ")) tell(Session.open({ code: order.slice(5) }));',
    '  else if (order === "leave") Session.leave();',
    '  else if (order === "invite") document.querySelector("#invite button").click();',
    '  else if (order === "go") location.href = "about:blank";',
    '  else if (order) tell(Session.join(order));',
    '}, 16);',
].join('\n');
mkdirSync(join(root, 'src'), { recursive: true });
writeFileSync(join(root, 'tsconfig.json'), readFileSync(join(import.meta.dirname, 'arena/tsconfig.json')));
writeFileSync(join(root, 'src/probe.ts'), probe(1));
writeFileSync(join(root, 'src/wave.ts'), wave);
writeFileSync(join(root, 'src/main.ts'), main(JSON.stringify(project)));
writeFileSync(join(root, 'src/invite.ts'), readFileSync(join(import.meta.dirname, '../packages/create-purr/template-common/src/invite.ts')));
writeFileSync(join(root, 'index.html'), '<html><head><script>Object.defineProperty(navigator, "userAgent", { value: "A browser with a window" });' +
    'onerror = e => fetch("/result?who=error", { method: "POST", body: JSON.stringify(String(e)) });' +
    'onunhandledrejection = e => onerror(e.reason && e.reason.stack || e.reason);</script></head><body><script type="module" src="/src/main.ts"></script></body></html>');

const pages = {}, failures = [], said = [];
async function receive(request, response) {
    const data = await posted(request), page = pages[new URL(request.url, at).searchParams.get('who')];
    if (page) page.now = JSON.parse(data);
    else failures.push(data);
    response.end(page?.order ?? '');
    if (page) page.order = '';
}
const plugin = (maxPlayers = 4) => {
    const made = purr({ title: 'Rooms', purr: exe, maxPlayers }), its = made.config;
    made.config = function (...given) {
        const set = its.apply(this, given);
        if (set.define.__PURR_TELEMETRY__) set.define.__PURR_TELEMETRY__.to = `http://127.0.0.1:${counts.address().port}/`;
        return set;
    };
    return made;
};
const dev = await createServer({ configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent',
    server: { host: '127.0.0.1', port: 0 },
    plugins: [{ name: 'results', enforce: 'pre', configureServer(server) { server.middlewares.use('/result', receive); } }, plugin()] });
await dev.listen();

function open(who, address = '') {
    const page = pages[who] = { now: null, order: '' };
    page.browser = showPage(browser, join(folder, who + '-profile'), `${dev.resolvedUrls.local[0]}?who=${who}${address}`);
    return page;
}
const sees = () => JSON.stringify({ failures, asked, pages: Object.entries(pages).map(([name, p]) => [name, p.now]) }, null, 1);
const until = (what, test) => eventually(what, test, { every: 20, sees, wrong: () => failures.length && sees() });
const ask = (url, origin) => new Promise((done, refuse) => get(url, { headers: { origin } }, response => {
    response.resume();
    done(response.statusCode);
}).on('error', refuse));

const closePages = () => Promise.all(Object.values(pages).map(p => p.browser?.stop()));

// `vite build`, and what it warned of
async function built(more = {}, players) {
    said.length = 0;
    const heard = text => said.push(text);
    const logger = { info() {}, warn: heard, warnOnce: heard, error: heard, clearScreen() {}, hasErrorLogged: () => false, hasWarned: false };
    Object.assign(process.env, more);
    await build({ configFile: false, root, customLogger: logger, plugins: [plugin(players)], build: { outDir: join(folder, 'dist'), emptyOutDir: true, target: 'es2022' } });
    for (const name of Object.keys(more)) delete process.env[name];
    return said.filter(text => /registered|no PurrNet project/.test(text)).join('\n');
}

try {
    // Signed out: refused with a link, and the match goes on
    const ana = open('ana');
    await until('ana plays', () => ana.now?.ticks > 10);
    ana.order = 'open';
    await until('refused', () => ana.now.gone);
    const link = /^denied: Sign in to PurrNet as a member of this project, then open the room again: (http\S+)$/.exec(ana.now.gone)?.[1];
    assert.ok(link?.startsWith(`${at}/auth/unity?port=`), ana.now.gone);
    assert.ok(ana.now.server && !ana.now.hostless && ana.now.region === '' && ana.now.sessionRegion === '' && asked.length === 0);
    await until('its open says so too', () => ana.now.result);
    assert.deepEqual(ana.now.result, { ok: false, reason: 'denied', message: ana.now.gone.slice('denied: '.length), room: '' });
    assert.deepEqual(ana.now.heard, ['in with 1']);
    const played = ana.now.ticks;
    await until('the match goes on', () => ana.now.ticks > played + 20);
    assert.deepEqual(counted, [], "one played alone isn't counted");

    // The page behind the link hands the key over; no other page can
    const listener = `http://127.0.0.1:${new URL(link).searchParams.get('port')}/?key=`;
    assert.equal(await ask(listener + account, 'https://example.com'), 403);
    assert.equal(await ask(listener + 'pk_short', at), 400);
    assert.ok(!existsSync(signedIn));
    assert.equal(await ask(listener + account, at), 200);
    assert.equal(JSON.parse(readFileSync(signedIn, 'utf8')).apiKey, account);
    step('signed out, the room is refused with a link that signs in');

    // With a code of the page's own, once it's one
    ana.order = 'open FRIDAY';
    await until('no code', () => ana.now.result?.message.startsWith('PWB0014: Session.open: "FRIDAY" can\'t be a room\'s code.'));
    assert.ok(!ana.now.result.ok && asked.length === 0);
    ana.order = 'open frxday';
    await until('ana in the room', () => ana.now.hostless && !ana.now.server && ana.now.here === 1 && ana.now.room); // Its code comes a frame later
    assert.equal(ana.now.room, 'FRXDAY');
    assert.deepEqual([ana.now.region, ana.now.sessionRegion], ['local', 'local']);
    assert.deepEqual(asked, [{ by: 'account', platform: 'web', projectKey: project, build: asked[0]?.build, maxPlayers: 4 }]);
    assert.match(asked[0].build, /^[0-9a-f]{64}$/);
    await until('its open says how it went', () => ana.now.result);
    assert.deepEqual(ana.now.result, { ok: true, reason: 'left', message: '', room: ana.now.room });
    assert.deepEqual(ana.now.heard, ['in with 1', 'in with 1', 'room ' + ana.now.room]);
    const ben = open('ben');
    await until('ben plays', () => ben.now?.ticks > 10);
    ben.order = 'open FRXDAY';
    await until('the code is taken', () => ben.now.result?.message.startsWith('Another room already has the code FRXDAY.'));
    assert.ok(!ben.now.result.ok && ben.now.server && !ben.now.hostless && ben.now.region === '', 'the match goes on');
    ben.order = ana.now.room;
    await until('both in the room', () => ben.now.here === 2 && ana.now.here === 2 && ben.now.room === ana.now.room);
    assert.equal(asked.length, 1);
    step('the dev server registered the build, and a second page is in the room');
    await until('who joined by the code sees its region too', () => ben.now.region === 'local' && ben.now.sessionRegion === 'local');
    await until('both hear of it', () => ben.now.result && ana.now.players.length === 2);
    assert.deepEqual(ben.now.result, { ok: true, reason: 'left', message: '', room: ana.now.room });
    assert.deepEqual(ben.now.heard, ['in with 1', 'in with 1,2', 'room ' + ana.now.room]);
    assert.deepEqual([ana.now.heard.slice(3), ana.now.players, ben.now.players], [['joined 2'], [1, 2], [1, 2]]);
    step('Session says how each call went, and who comes');
    const sums = () => counted.map(c => [c.event_type, c.source, c.metadata.transport, c.metadata.player_count]);
    await until('each page counted the match', () => counted.length >= 2);
    assert.deepEqual(sums(), [['cheetah_connection', 'editor', 'Consensus', 1], ['cheetah_connection', 'editor', 'Consensus', 2]]);
    const waved = (to, from, sender) => to.now.waves[sender]?.who === from && to.now.waves[sender].count > (to.waved ?? 0);
    await until("each hears the other's packets", () => waved(ana, 'ben', 2) && waved(ben, 'ana', 1) && ana.now.whispers[2]);
    assert.deepEqual([{ ...ana.now.waves[2], count: 0 }, ana.now.whispers, ben.now.whispers], [{ count: 0, who: 'ben', sound: 207, of: true }, { 2: true }, {}]);
    assert.ok(lay.passed > 0, 'by the relay');
    step('packets go between the pages, and only to whom they are for');

    // Everyone in it runs the same code: a save goes in where the page left
    writeFileSync(join(root, 'src/probe.ts'), probe(7));
    await until('both are told that it waits', () => [ana, ben].every(p => p.now.says.includes('waits until this page leaves the Consensus room')));
    const then = ben.now.ticks;
    await until('the match goes on', () => ben.now.ticks > then + 60);
    assert.ok([ana, ben].every(p => p.now.here === 2 && p.now.speed === 1), JSON.stringify([ana.now, ben.now]));
    ana.order = 'leave';
    await until('ben alone in the room', () => ben.now.here === 1);
    const alone = ben.now.ticks;
    await until("it goes on without the page that opened it", () => ben.now.ticks > alone + 60);
    assert.ok(ben.now.hostless && ben.now.speed === 1);
    assert.deepEqual([ben.now.heard.slice(3), ben.now.players], [['left 1'], [2]]);
    await until('the save goes in', () => ana.now.reloads === 1);
    const ticked = ana.now.count;
    await until('and frames with it', () => ana.now.count > ticked + 30);
    assert.deepEqual([ana.now.heard.slice(4), ana.now.players, ana.now.region, ana.now.sessionRegion], [['room '], [], '', ''], 'the next build tells nothing of the match it left');
    ana.order = 'open';
    await until("ana's next room runs the save", () => ana.now.hostless && ana.now.speed === 7);
    assert.ok(asked.length === 2 && asked[1].build !== asked[0].build);
    await until("ana's next room is counted, and the save put in none", () => counted.length >= 3);
    assert.deepEqual(sums().slice(2), [['cheetah_connection', 'editor', 'Consensus', 1]]);
    step('a save waits until its page left the room, which goes on without the one who opened it');

    // A pass to a match a studio's server made is joined with as a code is, and the page is told the match's name
    ben.order = 'leave';
    await until('ben has the save too', () => ben.now.reloads === 1);
    const match = '0f'.repeat(16), pass = seat => `m_${match}_0${seat}_${'aB3-_xYz9kQ'.repeat(2)}`;
    lay.matches[match] = { players: 2 };
    ana.order = pass(1);
    await until('ana opened the match', () => ana.now.hostless && ana.now.here === 1 && ana.now.room === 'm_' + match);
    ben.order = pass(0);
    await until('both in the match', () => [ana, ben].every(p => p.now.hostless && p.now.here === 2 && p.now.room === 'm_' + match));
    assert.equal(asked.length, 2);
    for (const page of [ana, ben]) page.waved = Math.max(0, ...Object.values(page.now.waves).map(w => w.count));
    await until("each hears the other's packets in the next match, of the next build", () => waved(ana, 'ben', 1) && waved(ben, 'ana', 2));
    step('two pages meet in a match with a pass each');

    // With no project, the dev server's pages have rooms of their own and nothing is registered. The save reloads both
    writeFileSync(join(root, 'src/main.ts'), main('""'));
    await until('both play the page with no project', () => [ana, ben].every(p => p.now.server && !p.now.hostless && p.now.ticks > 10));
    ana.order = 'open';
    await until('ana in a room with no project', () => ana.now.hostless && ana.now.here === 1 && ana.now.room);
    ben.order = ana.now.room;
    await until('both in the room', () => ben.now.here === 2 && ana.now.here === 2 && ben.now.room === ana.now.room);
    assert.equal(asked.length, 2);
    step('with no project linked, two pages of the dev server meet in a room');
    // An invite's page joins as its program starts, before the page has said that a dev server serves it
    const cat = open('cat', '&join=' + ana.now.room);
    await until('cat in it by its link', () => {
        assert.ok(!cat.now?.gone, cat.now?.gone);
        return cat.now?.here === 3 && cat.now.room === ana.now.room;
    });
    step('...and a third joins by its link, `?join=`');
    // A page closed or loaded again can't come back to its seat: it leaves, and isn't waited for as a lost one is
    cat.order = 'go';
    const went = Date.now();
    await until('the others see cat leave', () => [ana, ben].every(p => p.now.here === 2));
    assert.ok(Date.now() - went < 20000, `it took ${Date.now() - went} ms`);
    step('...and is gone from the match when its page is');
    const dan = open('dan', '&early=' + ana.now.room), eve = open('eve', '&early=ZZZZZZ'), fay = open('fay', '&early=no%20code!');
    await until('each says how it went', () => [dan, eve, fay].every(p => p.now?.first));
    assert.deepEqual([dan.now.first, dan.now.heard], [{ ok: true, reason: 'left', message: '', room: ana.now.room }, [`in with ${dan.now.players}`, 'room ' + ana.now.room]]);
    assert.equal(dan.now.players.length, 3);
    assert.deepEqual({ ...eve.now.first, message: eve.now.gone }, { ok: false, reason: 'failed', message: 'failed: ' + eve.now.first.message, room: '' });
    assert.match(eve.now.first.message, /No room with the code ZZZZZZ/);
    assert.deepEqual(fay.now.first, { ok: false, reason: 'failed', message: '"no code!" isn\'t a match\'s code. A code is letters and numbers, like K7QF2M.', room: '' });
    step('a page that awaits its join before it runs a frame hears how it went');
    const gil = open('gil', '&invite=1');
    await until('gil plays', () => gil.now?.ticks > 10);
    gil.order = 'invite';
    await until('the starter\'s Invite button gives a link to its room', () => gil.now.invite?.includes('?join='));
    assert.ok(gil.now.invite.includes(`: ${dev.resolvedUrls.local[0]}?join=${gil.now.room} `) && gil.now.room.length === 6, JSON.stringify(gil.now));
    step("the starter's Invite button opens a room, and gives a link to it");

    // vite build registers the same simulation's build, by who can. The dev server goes first, as its restart over .env
    // would write the game's files under the builds
    await closePages();
    await dev.close();
    assert.match(await built(), /src\/main\.ts:6:19: this build has no PurrNet project\. Its rooms work on a temporary link/);
    assert.equal(asked.length, 2);
    assert.deepEqual(site.stored(), [], 'the dev server sends no replay file');
    writeFileSync(join(root, 'src/main.ts'), main(JSON.stringify(project)));
    assert.equal(await built(), '');
    assert.deepEqual(asked[2], asked[1]);
    assert.deepEqual(site.stored(), [{ build: asked[1].build, platform: 'web', projectKey: project }], 'vite build does');
    site.refuse();
    assert.match(await built(), /its matches can't be watched on purrnet\.dev yet\. purrnet\.dev didn't take the file for it \(HTTP 503\)\. Build again/);
    asked.pop();
    // An offer that says no limit is none: no file is made for it
    site.answer(200, { body: { build: asked[1].build, maxPlayers: 4, uploadToken: 'a'.repeat(64), platform: 'web', format: 'wasm-v1',
        independentReplay: true, uploadsAvailable: true } });
    assert.equal(await built(), '');
    // A room takes 64 players: purrnet.dev needn't be asked to say so, and the option is Vite's own
    assert.match(await built({}, 65), /this build isn't registered for Consensus, so Session\.open\(\) will be refused in it\. Consensus takes 2 to 64 players\. Set purr\(\{ maxPlayers \}\)/);
    writeFileSync(join(root, '.env'), `VITE_PROJECT=${project}\n`);
    writeFileSync(join(root, 'src/main.ts'), main('import.meta.env.VITE_PROJECT ?? ""'));
    assert.equal(await built({ PURR_CONSENSUS_PUBLISHER_TOKEN: publisher }), '');
    assert.deepEqual(asked[3], { ...asked[1], by: 'publisher' });
    rmSync(signedIn);
    assert.match(await built(), /this build isn't registered for Consensus, so Session\.open\(\) will be refused in it\. Nobody is signed in to PurrNet/);
    writeFileSync(join(root, 'src/main.ts'), main('location.hash.slice(1)'));
    assert.match(await built(), /src\/main\.ts:6:19: Simulation\.load's projectKey is only known once the page runs/);
    assert.equal(asked.length, 4);
    step("vite build registers what it made, and says when it can't");
} finally {
    await closePages();
    await dev.close();
    lay.close();
    await site.close();
    counts.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
step('passed');
process.exit(0);
