// Who joins, checked by the game's own class: web/tests/auth names it in its vite.config. A
// page of the built game hosts and another joins with words that aren't let in, then twice with the one that is; then
// the same page joins the project's dedicated server, which asks the same class in Node beside it. And what is said
// where the option, the module or what it answers is wrong.
//
//   node web/tests/auth.mjs --purr <an installed purr> [--browser <chrome or edge>]

import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { build, createServer, preview } from 'vite';
import { createPurrLay } from '../../platform/tests/purrlay_local.mjs';
import purr from '../packages/vite/dist/index.js';
import { buildDedicatedServer, serverArgs, spawnDedicatedServer } from '../packages/vite/dist/server.js';
import { askOnLinux, noLinux } from '../../tools/on_linux.mjs';
import { posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';

const args = process.argv.slice(2);
const option = name => args.includes(name) ? args[args.indexOf(name) + 1] : undefined;
const exe = resolve(option('--purr') ?? '');
const browser = resolveBrowser(option('--browser') ?? '');
if (!existsSync(exe)) throw new Error('--purr names an installed purr');
process.env.PURR_COMMAND = exe;
process.env.PURR_HIDDEN = '1';

const project = join(import.meta.dirname, 'auth');
mkdirSync(join(import.meta.dirname, '.out'), { recursive: true });
const work = mkdtempSync(join(import.meta.dirname, '.out', 'auth-'));
const pages = [], said = {};
const sites = [];
let site, relay;

function collect(server) {
    server.middlewares.use('/said', async (request, response) => {
        said[request.url.slice(1)] = JSON.parse(await posted(request));
        response.end();
    });
}

const page = (name, query) => pages.push(showPage(browser, join(work, name), `${site.resolvedUrls.local[0]}?${new URLSearchParams({ relay: relay.url, ...query })}`));
const closed = () => Promise.all(pages.splice(0).map(one => one.stop()));

/** What a page said as `word`. */
async function until(word, more = () => '') {
    await eventually(`a page says ${word}`, () => word in said, { seconds: 120, sees: more, wrong: () => said.error && `${said.error}\n${more()}` });
    return said[word];
}

let child; // The dedicated server

const refused = broke => [
    ['denied: Not with “sesame”.'], [`denied: ${broke}`], ["denied: The store isn't running: start it, then join."], ['left: '], ['left: '],
];

try {
    // What's wrong is said before anything is built
    const plugin = purr({ authenticator: './src/nobody.ts' });
    await assert.rejects(async () => plugin.configResolved({ root: project, command: 'build', server: {}, logger: console }),
        /purr\(\{ authenticator \}\) names \.\/src\/nobody\.ts, and there's no .*nobody\.ts\. Create it and export a class/);
    assert.throws(() => purr({ authenticator: 3 }), /authenticator/);
    await assert.rejects(buildDedicatedServer({ root: project, dryRun: true, authenticator: './nobody.ts', outDir: join(work, 'dry') }),
        /buildDedicatedServer\(\{ authenticator \}\) names \.\/nobody\.ts/);
    const dry = await buildDedicatedServer({ root: project, dryRun: true, outDir: join(work, 'dry') });
    assert.equal(dry.authenticator, join(project, 'src', 'auth.ts'), "the server's is the one vite.config names");
    assert.equal((await buildDedicatedServer({ root: project, dryRun: true, outDir: join(work, 'dry'), authenticator: false })).authenticator, '');

    if (browser) {
        relay = await createPurrLay();
        await build({ logLevel: 'warn', configFile: join(project, 'vite.config.ts'), root: project, build: { outDir: join(work, 'dist'), emptyOutDir: true } });
        const collects = { name: 'said', configureServer: collect, configurePreviewServer: collect };
        const headers = { 'cross-origin-opener-policy': 'same-origin', 'cross-origin-embedder-policy': 'require-corp' };
        const dev = await createServer({ cacheDir: join(work, 'vite-cache'), logLevel: 'error', configFile: join(project, 'vite.config.ts'), root: project,
            server: { host: '127.0.0.1', port: 0, headers }, plugins: [collects] });
        await dev.listen();
        const built = await preview({ configFile: false, root: project, logLevel: 'error', build: { outDir: join(work, 'dist') },
            preview: { host: '127.0.0.1', port: 0, headers }, plugins: [collects] });
        sites.push(dev, built);
        for (const [name, served] of [['vite dev', dev], ['a built page', built]]) {
            site = served;
            for (const word of Object.keys(said)) delete said[word];
            page(`${sites.indexOf(served)}-host`, {});
            const room = await until('room');
            page(`${sites.indexOf(served)}-guest`, { room });
            const guest = await until('guest');
            // Exactly these: the page's own match, which its first join ends, says nothing
            assert.deepEqual(guest.heard, refused("The host couldn't check this player. Try again."));
            assert.equal(guest.players[0], guest.players[1], 'one account is one player');
            const host = await until('host');
            const denied = ['denied: Not with “closed”.'];
            assert.deepEqual(host.denied, { heard: denied, state: 'connected', room: '' });
            assert.deepEqual(host.gone, denied, 'retry left solo intact without another disconnect');
            assert.ok(host.samePlayer, 'opening retained the solo player');
            assert.deepEqual(host.asked, ['closed', 'open', 'sesame', 'crash', 'open', 'open'], "host refusal and retry, then each guest proof once");
            assert.equal(host.joined, 3, 'no one was a player of the match before its check');
            console.log(`ok - the match of a page (${name}) lets in whom the game's class accepts`);
            await closed();
        }
    } else console.log('note - no Chrome or Edge: the pages that join are not run (PURR_BROWSER)');

    const server = await buildDedicatedServer({ root: project, outDir: join(work, 'server'), title: 'door', maxPlayers: 4, release: true, purr: exe });
    assert.deepEqual(serverArgs({ executable: server.executable }), [], 'a server with an authenticator is not told to let anyone in');
    const stem = server.executable.replace(/\.exe$/, '');
    assert.match(readFileSync(`${stem}.authenticator`, 'utf8'), /^\.\/door-server\.auth\/node(\.exe)?\ndoor-server\.auth\/authenticator\.mjs\n$/);
    if (browser) {
        delete said.guest;
        child = spawnDedicatedServer({ executable: server.executable, port: 22000 + process.pid % 20000, frames: 60 * 300, relay: relay.url });
        let output = '';
        for (const stream of [child.stdout, child.stderr]) stream.on('data', chunk => { output += chunk; });
        const room = await eventually('the server opens a room', () => /server room (\w+);/.exec(output)?.[1],
            { seconds: 30, sees: () => output, wrong: () => child.exitCode !== null && `it ended:\n${output}` });
        page('server-guest', { room: `${room}/0` });
        const guest = await until('guest', () => output);
        assert.deepEqual(guest.heard, refused("The server couldn't check this player. Try again."));
        assert.match(output, /asked about open/, "what the game's class prints is in the server's output");
        assert.match(output, /the store is down/, 'and so is what it threw');
        const ended = new Promise(done => child.on('close', done));
        child.kill();
        await ended; // With its helper, which ends as its input does: a file a program runs from can't be built again
        console.log('ok - the dedicated server asks the same class, in Node beside it');
    }

    // One for Linux has Linux' own Node beside it, whatever system builds it
    const linux = await buildDedicatedServer({ root: project, outDir: join(work, 'linux'), title: 'door', maxPlayers: 4, release: true, purr: exe, system: 'linux' });
    assert.equal(readFileSync(`${linux.executable}.auth/node`).toString('latin1', 0, 4), '\x7fELF');
    const why = noLinux();
    if (!why) {
        const ran = askOnLinux(linux.executable, 'no proof of theirs');
        assert.match(ran.server, /ended with 0/, ran.server);
        assert.doesNotMatch(ran.server, /authenticator/, ran.server);
        assert.match(ran.answer, /^deny The server couldn't read/, `${ran.answer}\n${ran.server}`);
    }
    console.log(`ok - a Linux server built here has its check beside it${why ? `, and wasn't run: ${why}` : ', which answers there'}`);

    // One that doesn't start here is a warning that says why: it may only need what the server's own machine has. The
    // server has it, and lets no one in while it doesn't start
    const warned = async (name, source) => {
        writeFileSync(join(work, name), source);
        const heard = [], { warn } = console;
        console.warn = (...words) => heard.push(words.join(' '));
        try {
            const made = await buildDedicatedServer({ root: project, outDir: join(work, 'server'), title: 'door', maxPlayers: 4, release: true, purr: exe, authenticator: join(work, name) });
            assert.match(readFileSync(`${made.executable.replace(/\.exe$/, '')}.authenticator`, 'utf8'), /authenticator\.mjs/);
        } finally { console.warn = warn; }
        assert.equal(heard.length, 1, heard.join('\n'));
        return heard[0];
    };
    assert.match(await warned('page.ts', 'import { MatchAuthenticator } from "@purrnet/cheetah";\nwindow.focus();\nexport class A extends MatchAuthenticator {}\n'),
        /page\.ts doesn't start here[^]*window is not defined/);
    assert.match(await warned('none.ts', 'export const x = 1;\n'), /has no authenticator\. Export a class that extends MatchAuthenticator/);
    const shut = spawnSync(server.executable, ['--udp-only', '--frames', '60', '--port', String(22000 + process.pid % 20000)], { encoding: 'utf8', timeout: 60000 });
    assert.match(shut.stdout + shut.stderr, /has no authenticator/, 'a server whose check does not start says why');
    console.log('ok - what is wrong with an authenticator is said as its server is built');
} finally {
    child?.kill();
    await closed();
    for (const served of sites) await served.close();
    relay?.close();
    try { rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }); } catch { /* a browser still lets go of its profile */ }
}
process.exit(0);
