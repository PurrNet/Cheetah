// What someone new does, against the internet: `npm create purr`, `npm install`, `npm run share`, then two browsers play
// at the link it printed. The first presses Invite, the second opens the link that was copied, and each must see both
// runners. The first leaves and the second plays on. Then an old invite says why it failed and leaves its player a match.
// It publishes a temporary game to purrnet.dev and uses its relay, so CTest doesn't run it. A network may have five of
// them, so every run updates the one <work>/link.json remembers, a renderer after the other.
//
//   node web/tests/share_live.mjs --work <folder> [--release <version, latest>] [--renderer three,r3f,babylon,pixi3d,pixi,phaser]
//       [--create <a create-purr folder of a checkout, in place of npm's>] [--dev] [--browser <chrome or edge>]
//
//   --dev      no publishing: the page of `npm run dev`, which has rooms too
//   --create   its projects take the packages of --release from npm, which must then be a version
import { spawn, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { resolveBrowser } from './browser.mjs';
import { openPage } from './live_page.mjs';

const { values } = parseArgs({ options: { work: { type: 'string' }, release: { type: 'string', default: 'latest' }, create: { type: 'string' },
    renderer: { type: 'string', default: 'three,r3f,babylon,pixi3d,pixi,phaser' }, dev: { type: 'boolean' }, browser: { type: 'string' } } });
if (!values.work) throw new Error('--work names the folder to make the projects in');
const work = resolve(values.work), exe = resolveBrowser(values.browser);
const npm = join(dirname(process.execPath), 'node_modules', 'npm', 'bin', 'npm-cli.js');
mkdirSync(work, { recursive: true });

function run(what, cwd, args) {
    const from = performance.now();
    const ran = spawnSync(process.execPath, args, { cwd, encoding: 'utf8', timeout: 600_000 });
    if (ran.status !== 0) throw new Error(`${what} failed:\n${ran.stdout}\n${ran.stderr}`);
    console.log(`   ${what}: ${((performance.now() - from) / 1000).toFixed(1)} s`);
    return ran.stdout;
}

const alone = `(text => /alone/.test(text) ? text : '')(document.querySelector('#invite output')?.textContent)`;
const playing = count => `document.querySelector('#hud')?.textContent.startsWith('${count} playing') && document.querySelector('#hud').textContent`;
async function rehearse(renderer) {
    const folder = join(work, `my ${renderer} game`);
    rmSync(folder, { recursive: true, force: true });
    const wanted = ['--renderer', renderer];
    if (values.create) {
        // As the release stamps it: its projects ask npm for the packages of its own version
        const stamped = join(work, 'create-purr');
        cpSync(values.create, stamped, { recursive: true });
        const manifest = JSON.parse(readFileSync(join(stamped, 'package.json'), 'utf8'));
        writeFileSync(join(stamped, 'package.json'), JSON.stringify({ ...manifest, version: values.release }));
        run('create-purr', work, [join(stamped, 'index.mjs'), folder, ...wanted]);
    } else run('npm create purr', work, [npm, 'create', '--yes', `purr@${values.release}`, folder, '--', ...wanted]);
    run('npm install', folder, [npm, 'install', '--prefer-online', '--no-audit', '--no-fund']);

    await sameScript(folder);
    let link, server;
    if (values.dev) {
        server = spawn(process.execPath, [join(folder, 'node_modules', 'vite', 'bin', 'vite.js'), '--host', '127.0.0.1'], { cwd: folder });
        link = await new Promise((done, no) => {
            let text = '';
            server.stdout.on('data', part => { text += part; const at = /http:\/\/127\.0\.0\.1:\d+\//.exec(text.replace(/\x1b\[\d+m/g, '')); if (at) done(at[0]); });
            server.on('exit', () => no(new Error(`npm run dev stopped: ${text}`)));
        });
    } else {
        const kept = join(work, 'link.json'), note = join(folder, '.purrnet-web-game-dist.json');
        if (existsSync(kept)) cpSync(kept, note);
        link = /https:\/\/[a-z0-9]+\.purrgames\.dev\//.exec(run('npm run share', folder, [npm, 'run', 'share']))[0];
        cpSync(note, kept);
    }
    console.log(`   ${link}`);

    const pages = [];
    try {
        const [host, guest] = pages[0] = await Promise.all(['host', 'guest'].map(who => openPage(exe, work, `${renderer}-${who}`)));
        await host.play(link);
        await host.until('the game runs', playing(1), 120);
        await host.click('#invite button');
        const invite = await host.until('the invite is copied', 'window.copied');
        if (!invite.startsWith(`${link}?join=`)) throw new Error(`the invite is ${invite}`);
        await guest.play(invite);
        const from = performance.now();
        await guest.until('the guest sees both', playing(2), 60, alone);
        await host.until('the host sees both', playing(2));
        console.log(`   both play, ${((performance.now() - from) / 1000).toFixed(1)} s after the invite was opened: ${await guest.read(playing(2))}`);
        await guest.shot(join(work, `${renderer}.png`));
        await host.go('about:blank');
        await guest.until('the guest plays on alone', playing(1), 60);
        await guest.play(`${link}?join=ZZZZZZ`);
        const why = await guest.until('an old invite says why', `/alone/.test(document.querySelector('#invite output')?.textContent) && document.querySelector('#invite output').textContent`, 60);
        await guest.until('and its player has a match', playing(1));
        if (/PurrNet|project|Rebuild/.test(why)) throw new Error(`an old invite speaks to a developer: ${why}`);
        console.log(`   an old invite says: ${why}`);
    } finally {
        await Promise.all(pages.flat().map(page => page.close()));
        server?.kill();
    }
}

// The projects' publish script is a copy of purrnet.dev's, and a fix there has to reach it
const read = text => text.replaceAll('\r\n', '\n');
async function sameScript(folder) {
    const site = await (await fetch('https://purrnet.dev/publish-game.mjs')).text();
    if (read(site) !== read(readFileSync(join(folder, 'publish-game.mjs'), 'utf8'))) {
        throw new Error("publish-game.mjs isn't purrnet.dev's. Copy it to web/packages/create-purr/template-common again");
    }
}

const failed = [];
for (const renderer of values.renderer.split(',')) {
    console.log(renderer);
    try { await rehearse(renderer); console.log(`ok: ${renderer}`); }
    catch (error) { failed.push(renderer); console.log(`FAILED: ${renderer}: ${error.message}`); }
}
console.log(failed.length ? `FAILED: ${failed.join(', ')}` : 'passed');
process.exit(failed.length ? 1 : 0);
