// The developer pages' whole web games, made as a reader makes them (web/tests/run.mjs runs it after the packages are
// built): a new `npm create purr` project, the starter's files the page says to delete deleted, and only what the page
// shows saved in it. A `support` block is what tools/docs.mjs compiles and no reader sees, so none is used here. The
// project then builds, type-checks, and its page shows one canvas inside the window with nothing said in the console.
//
//   node web/tests/docs_game.mjs --purr <an installed purr> [--browser <chrome or edge>] [--pages shooter,testing]

import { spawnSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { folder, isolated, serve, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const browser = resolveBrowser(args.includes('--browser') ? args[args.indexOf('--browser') + 1] : '');
process.env.PURR_COMMAND = resolve(args[args.indexOf('--purr') + 1]);
process.env.PURR_HIDDEN = '1';
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

function check(what, ok, detail = '') {
    if (!ok) {
        console.log(`FAILED: ${what}${detail ? `: ${detail}` : ''}`);
        process.exit(1);
    }
    console.log(`ok: ${what}`);
}

/** What a web reader of a page sees: its text, its shown scripts by file name, and what it shows of index.html. */
function shownOn(slug) {
    const lines = readFileSync(join(web, '..', 'docs', 'pages', `${slug}.md`), 'utf8').replace(/\r\n/g, '\n').split('\n');
    const shown = { text: '', files: new Map(), html: null };
    let only = null;
    for (let i = 0; i < lines.length; i++) {
        const part = /^:::\s*(.*)$/.exec(lines[i]);
        if (part) { only = part[1] ? part[1].split(/\s+/) : null; continue; }
        const reads = !only || only.includes('web');
        const fence = /^```(.*)$/.exec(lines[i]);
        if (!fence) { if (reads) shown.text += lines[i] + '\n'; continue; }
        const words = fence[1].split(/\s+/), body = [];
        for (i++; lines[i] !== '```'; i++) body.push(lines[i]);
        if (words[0] === 'html' && reads) shown.html = body.join('\n');
        if (words[1] !== 'web' || words.includes('support') || words.includes('fragment')) continue;
        const file = words.find(word => word.startsWith('file='));
        if (file) shown.files.set(file.slice(5), body.join('\n') + '\n');
    }
    return shown;
}

/** What the test alone adds to the end of a page's main.ts, to see what the page only draws. */
const hooks = {
    shooter: 'import { Vec3 } from "@purrnet/cheetah";\nimport { burst } from "./effects.js";\n'
        + 'Object.assign(window, { shots: () => sim.entities(Shot).length, sparks: () => effects.children.length, burst: () => burst(new Vec3(0, 1, 0)) });\n',
};

/** A page's game, built in a new project: its dist folder. */
async function made(slug) {
    const app = join(web, 'tests', '.out', `docs-${slug}`);
    rmSync(app, { recursive: true, force: true });
    const created = spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), app, '--packages', web], { encoding: 'utf8' });
    check(`${slug}: a new project`, created.status === 0, created.stderr);
    const shown = shownOn(slug);
    for (const [, sentence] of shown.text.matchAll(/\bdelete\s+((?:`src\/[\w.-]+`(?:,\s+|\s+and\s+)?)+)/gi)) {
        for (const [, file] of sentence.matchAll(/`(src\/[\w.-]+)`/g)) {
            check(`${slug}: the starter has the ${file} it says to delete`, existsSync(join(app, file)));
            rmSync(join(app, file));
        }
    }
    for (const [file, text] of shown.files) writeFileSync(join(app, 'src', file), text);
    if (shown.html) {
        const index = join(app, 'index.html'), starter = readFileSync(index, 'utf8'), hud = '<div id="hud"></div>';
        check(`${slug}: the starter's index.html has the line it says to replace`, shown.text.includes(`\`${hud}\``) && starter.includes(hud));
        writeFileSync(index, starter.replace(hud, shown.html));
    }
    if (hooks[slug]) writeFileSync(join(app, 'src', 'main.ts'), shown.files.get('main.ts') + hooks[slug]);
    let refused = '';
    await build({ logLevel: 'silent', configFile: join(app, 'vite.config.ts'), root: app }).catch(error => { refused = String(error?.message ?? error); });
    check(`${slug}: what the page shows builds`, !refused, refused);
    const tsc = spawnSync(process.execPath, [join(web, 'node_modules', 'typescript', 'bin', 'tsc'), '-p', app], { encoding: 'utf8' });
    check(`${slug}: ...and type-checks`, tsc.status === 0, tsc.stdout + tsc.stderr);
    return join(app, 'dist');
}

/** Opens a built game in the browser and hands its page to `plays`, then checks that it said nothing. */
async function played(slug, dist, plays) {
    const server = await serve(folder(dist, isolated));
    const page = await openChrome(browser, join(web, 'tests', '.out', `docs-${slug}-browser`), ['--window-size=1000,700', '--enable-unsafe-swiftshader']);
    const until = (what, expression, seconds = 20) =>
        eventually(what, () => page.value(expression), { seconds, sees: () => `The page said: ${page.problems.join('\n') || 'nothing'}` })
            .then(() => console.log(`ok: ${slug}: ${what}`), error => check(`${slug}: ${what}`, false, error.message));
    try {
        await page.open(server.url);
        await until('the page is up', "document.readyState === 'complete' && document.querySelectorAll('canvas').length > 0");
        await plays(page, until);
        const canvases = await page.value(`[...document.querySelectorAll('canvas')].map(c => c.getBoundingClientRect())
            .map(r => ({ left: r.left, top: r.top, right: r.right, bottom: r.bottom, wide: innerWidth, high: innerHeight }))`);
        check(`${slug}: one canvas, inside the window`, canvases.length === 1 && canvases.every(c => c.left >= 0 && c.top >= 0
            && c.right <= c.wide && c.bottom <= c.high && c.right - c.left > 100 && c.bottom - c.top > 100), JSON.stringify(canvases));
        check(`${slug}: ...and nothing in the console`, !page.problems.length, page.problems.join('\n'));
    } finally {
        await page.close();
        await server.close();
    }
}

/** How each page's game is played. */
const games = {
    async shooter(page, until) {
        await until('the HUD shows the player', "/^Player \\d+: 0/.test(document.querySelector('#scores')?.textContent ?? '') && document.querySelector('#health')?.textContent === 'Health: 3'");
        // Seen as it is drawn: the letters of the HUD are over the canvas, inside the window
        check('shooter: the HUD is inside the window', await page.value(`['#scores', '#health'].map(s => document.querySelector(s).getBoundingClientRect())
            .every(r => r.top >= 0 && r.bottom <= innerHeight && r.height > 0)`));
        const space = type => page.ask('Input.dispatchKeyEvent', { type, key: ' ', code: 'Space', windowsVirtualKeyCode: 32 });
        await space('keyDown');
        await until('Space shoots', 'shots() === 1');
        await space('keyUp');
        await page.value('burst()');
        check('shooter: a burst is on the page', await page.value('sparks()') === 1);
        await until('...and goes', 'sparks() === 0');
    },
    async testing(page, until) {
        await until('the match has the runner', "typeof check === 'function' && check().runners.length === 1 && check().frames > 10");
    },
};

// One Node.js to install, wherever a reader or npm looks: the packages' own `engines` and the pages that name it
const node = JSON.parse(readFileSync(join(web, 'packages', 'create-purr', 'package.json'), 'utf8')).engines?.node.replace('>=', '');
for (const name of readdirSync(join(web, 'packages'))) {
    const needs = JSON.parse(readFileSync(join(web, 'packages', name, 'package.json'), 'utf8')).engines?.node;
    check(`packages/${name} says which Node.js it needs`, !!node && needs === `>=${node}`, String(needs));
}
for (const page of ['docs/pages/getting-started.md', 'web/packages/create-purr/README.md', 'web/release/README.md']) {
    const named = [...readFileSync(join(web, '..', page), 'utf8').matchAll(/Node(?:\.js)?(?:\]\([^)]*\))? (\d[^,\n]*?)\.?\r?$/gm)].map(m => m[1]);
    check(`${page} asks for the same one`, named.length === 1 && named[0] === `${node} or newer`, named.join(' | '));
}

const only = args.includes('--pages') ? args[args.indexOf('--pages') + 1].split(',') : Object.keys(games);
for (const slug of only) {
    const dist = await made(slug);
    if (browser) await played(slug, dist, games[slug]);
    else console.log(`SKIPPED: ${slug} in a browser: no Chrome or Edge found`);
}
console.log('passed');
