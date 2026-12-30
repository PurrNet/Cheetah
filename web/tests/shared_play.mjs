// The host's edits in every page of its match: three Vite servers with a page each in a headless
// browser, in a room of the local PurrLay fixture. Nothing is asked until the host saves; then each player is, in the
// page; "This match" takes it in with the world, the room and every player as they were, "No" holds it.
import { createServer } from 'vite';
import { mkdirSync, mkdtempSync, writeFileSync, readFileSync, rmSync, existsSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { startRelay } from './relay.mjs';
import { posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';
import purr from '../packages/vite/dist/index.js';
import assert from 'node:assert/strict';

const exe = resolve(process.argv[2]);
const browser = resolveBrowser(process.argv[3]);
const base = join(import.meta.dirname, '.out');
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'play-'));
const relay = await startRelay();
const pages = {}, failures = [];
const source = 'import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";\n' +
    'export class Probe extends Simulated {\n' +
    '  ticks: i32 = 0;\n  speed: i32 = 0;\n  static came: i32 = 0;\n  static went: i32 = 0;\n' +
    '  @on(Events.Started) static start() { Probe.spawn({}); }\n' +
    '  @on(Events.PlayerJoined) static joined() { Probe.came += 1; }\n' +
    '  @on(Events.PlayerLeft) static left() { Probe.went += 1; }\n' +
    '  @simulate step() { this.speed = 1; this.ticks += 1; }\n}\n';

async function launch(name, room) {
    const root = join(folder, name);
    mkdirSync(join(root, 'src'), { recursive: true });
    writeFileSync(join(root, 'tsconfig.json'), readFileSync(join(import.meta.dirname, 'arena/tsconfig.json')));
    writeFileSync(join(root, 'src/probe.ts'), source);
    writeFileSync(join(root, 'src/wave.ts'), 'import { MatchPacket, type i32 } from "@purrnet/cheetah";\nexport class Wave extends MatchPacket { load: i32 = 0; }\n');
    // Who joins is checked, before an edit and as everyone comes back after one
    writeFileSync(join(root, 'src/auth.ts'), 'import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";\n' +
        'export class Named extends MatchAuthenticator<string> {\n' +
        `  getClientPayload() { return "${name}"; }\n` +
        '  validateClientPayload(who: string) { return /^(host|ana|ben|cat)$/.test(who) ? AuthenticationResult.accept(who) : AuthenticationResult.deny("not a name"); }\n}\n');
    // The page says how it goes and takes its orders (a button to press, the match to leave) in the answer
    writeFileSync(join(root, 'index.html'), '<html><head><script>window.loads = Number(sessionStorage.loads = Number(sessionStorage.loads || 0) + 1);' +
        'window.reloads = 0; addEventListener("purr:reloaded", () => { reloads++; });' +
        'window.report = body => fetch("/result", {method:"POST",body:JSON.stringify(body)}).then(r => r.text());' +
        'onerror = e => report({error:String(e)});onunhandledrejection = e => report({error:String(e.reason && e.reason.stack || e.reason)});</script></head>' +
        '<body><script type="module" src="/src/main.ts"></script></body></html>');
    writeFileSync(join(root, 'src/main.ts'), [
        'import { Simulation, Session } from "@purrnet/cheetah";',
        'import { Probe } from "./probe";',
        'import { game } from "./game/game.js";',
        'import { Wave } from "./wave";',
        'const sim = await Simulation.load(game, { relay: ' + JSON.stringify(relay.url) + ', hosting: "player-hosted" });',
        room ? 'Session.join(' + JSON.stringify(room) + ');' : 'Session.open();',
        'let count = 0; const w = window as any, waves: Record<number, number> = {}, wave = new Wave();',
        'Session.onPacket(Wave, (sender, packet) => { waves[sender] = packet.load; });',
        'setInterval(async () => { sim.frame(); if (++count % 12) return;',
        '  const p = sim.entities(Probe)[0] as any, root = document.querySelector("purr-edits")?.shadowRoot;',
        '  wave.load = w.reloads; if (sim.status.state === "connected") Session.sendPacket(wave);',
        '  const order = await w.report({ ...sim.status, waves, ticks: p?.ticks, speed: p?.speed, came: Probe.came, went: Probe.went,',
        '    loads: w.loads, reloads: w.reloads, asks: !!root?.querySelector("[role=dialog]"), says: root?.querySelector("[role=status]")?.textContent ?? "" });',
        '  if (order === "leave") Session.leave();',
        '  else if (order === "start") Session.start();',
        '  else if (order) [...root!.querySelectorAll("button")].find(b => b.textContent === order)!.click();',
        '}, 16);',
    ].join('\n'));
    const page = pages[name] = { root, now: null, went: [], said: [], order: '' };
    const dev = page.dev = await createServer({ configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent', server: { host: '127.0.0.1', port: 0 },
        plugins: [{ name: 'results', enforce: 'pre', configureServer(dev) { dev.middlewares.use('/result', receive); slow(dev.ws); } },
            purr({ title: 'Probe', purr: exe, authenticator: './src/auth.ts' })] });
    const { warn, error } = dev.config.logger;
    dev.config.logger.error = (text, options) => { failures.push(`${name}: ${text}`); error(text, options); };
    dev.config.logger.warn = (text, options) => { page.said.push(text); warn(text, options); };
    async function receive(req, res) {
        const result = JSON.parse(await posted(req));
        if (result.error) failures.push(`${name}: ${result.error}`);
        else {
            const is = `${result.state} speed ${result.speed} came ${result.came} went ${result.went} reloads ${result.reloads}${result.asks ? ' asks' : ''} ${result.message}${result.says}`;
            if (is !== page.went.at(-1)?.[1]) page.went.push([Math.round(performance.now()), is]);
            page.now = result;
        }
        res.end(page.order);
        page.order = '';
    }
    // Its builds of the host's edits take `page.slow` milliseconds more
    function slow(ws) {
        const on = ws.on.bind(ws);
        ws.on = (event, heard) => on(event, event !== 'purr:edits' ? heard
            : async (asked, client) => { if (asked.line?.startsWith('build\t') && page.slow) await delay(page.slow); heard(asked, client); });
    }
    await dev.listen();
    page.browser = showPage(browser, join(folder, name + '-profile'), dev.resolvedUrls.local[0], process.env.PURR_TEST_LOG ? ['--enable-logging=stderr'] : []);
    if (process.env.PURR_TEST_LOG) page.browser.child.stderr.pipe(process.stderr);
    return page;
}

const sees = () => JSON.stringify({ failures, pages: Object.entries(pages).map(([name, p]) => [name, p.now, p.went.map(w => w.join(' ')), p.said]) }, null, 1);
const until = (what, test) => eventually(what, test, { seconds: 180, sees, wrong: () => failures.length && sees() });
const save = (page, speed) => writeFileSync(join(page.root, 'src/probe.ts'), source.replace('speed = 1', `speed = ${speed}`));
const at = (speed, ...of) => of.every(p => p.now?.state === 'connected' && p.now.speed === speed);

try {
    const host = await launch('host');
    await until('the host opens a room', () => host.now?.room && host.now.speed === 1);
    const room = host.now.room;
    const ana = await launch('ana', room), ben = await launch('ben', room);
    const all = [host, ana, ben];
    await until('both join', () => at(1, ...all) && ana.now.ticks > 30 && ben.now.ticks > 30 && host.now.came >= 2);
    // Packets beside the match, from each to the others, by the relay and the host
    const wave = reloads => all.every(p => Object.keys(p.now.waves).length === 2 && !p.now.waves[p.now.player] && Object.values(p.now.waves).every(load => load === reloads));
    await until("each hears the others' packets", () => wave(0));
    await delay(1000);
    assert.ok(!ana.now.asks && !ben.now.asks, 'nobody is asked before there is an edit');
    const { came, went } = host.now, players = all.map(p => p.now.player);

    save(host, 3);
    await until('both are asked', () => ana.now.asks && ben.now.asks);
    assert.ok(at(1, ...all), 'nothing changes before they answer');
    const tick = host.now.ticks;
    ana.order = 'This match';
    ben.order = 'Always in this project';
    await until('the edit is in everywhere', () => at(3, ...all));
    await until("...and each hears the others' packets still", () => wave(1));
    for (const speed of [5, 1]) { // ...asked once, and an edit undone is one too
        // The others stand ready longer than a match waits for anyone who went quiet
        ben.slow = speed === 5 ? 22000 : 0;
        save(host, speed);
        await until(`the speed is ${speed} everywhere`, () => at(speed, ...all));
    }
    // A player's page goes on as soon as it is in the match again, not once it has waited all it would (5 s)
    for (const p of [ana, ben]) {
        const from = p.went.find(w => w[1].includes('reloads 3'))[0], to = p.went.find(w => w[1].includes('reloads 3') && w[1].includes(' speed 1 '))[0];
        assert.ok(to - from < 4000, `the page stood still for ${to - from} ms`);
    }
    await delay(1000);
    assert.ok(all.every(p => !p.now.asks), 'asked once');
    assert.ok(all.every(p => p.now.ticks > tick), 'the world went on');
    assert.ok(all.every(p => p.now.room === room), `the room is the one it was: ${JSON.stringify(all.map(p => p.now))}`);
    assert.deepEqual(all.map(p => p.now.player), players, 'everyone is the player they were');
    assert.deepEqual([host.now.came, host.now.went], [came, went], 'nobody left or joined');
    assert.ok(all.every(p => p.now.loads === 1 && p.now.reloads === 3), `each edit went in once, and no page loaded again: ${JSON.stringify(all.map(p => p.now))}`);
    assert.equal(readFileSync(join(ana.root, 'src/probe.ts'), 'utf8'), source, "a player's files stay as they are");
    assert.ok(existsSync(join(ben.root, 'node_modules/.purr/take-host-edits')) && !existsSync(join(ana.root, 'node_modules/.purr/take-host-edits')));
    console.log('Shared Play: asked once, and edits go in with the room, the world and its players as they were.');

    // A field is the world's layout: the match plays on without it, and the host is told
    writeFileSync(join(host.root, 'src/probe.ts'), source.replace('  static went:', '  extra: i32 = 0;\n  static went:').replace('speed = 1', 'speed = 7'));
    await until('the host is told why', () => host.said.some(s => s.includes("the game's data changed")));
    save(host, 1);
    await delay(1500);
    assert.ok(at(1, ...all));

    // A player's own edit waits for the match's end, and the next match asks again
    save(ana, 9);
    await delay(3000);
    assert.equal(ana.now.speed, 1, "a player's own edit waits");
    ana.order = 'leave';
    await until("ana's own edit, once out of the match", () => ana.now.reloads === 4);
    await delay(500);
    assert.deepEqual([ana.now.state, ana.now.loads], ['offline', 1], 'out of the match, the page stays out of it');
    ana.order = 'start';
    await until("ana's own match, of their own edit", () => at(9, ana));

    // One who says no holds the host's edits until they leave
    const cat = await launch('cat', room);
    await until('cat joins', () => at(1, cat) && cat.now.room === room);
    save(host, 4);
    await until('cat is asked', () => cat.now.asks);
    assert.ok(!ben.now.asks, 'ben said always');
    cat.order = 'No';
    await until('the host is told who said no', () => host.said.some(s => s.includes('said no to your edits')));
    assert.ok(at(1, host, ben, cat), `a no holds the edit: ${JSON.stringify([host, ben, cat].map(p => p.now))}`);
    cat.order = 'leave';
    await until('the edit goes in once cat left', () => at(4, host, ben));
    console.log('Shared Play: a new field, a player who says no and one with an edit of their own hold nobody up but the edit.');
} finally {
    await Promise.all(Object.values(pages).map(p => p.browser?.stop()));
    await Promise.all(Object.values(pages).map(p => p.dev?.close()));
    relay.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
