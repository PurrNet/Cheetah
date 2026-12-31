// The docs' API reference, from the comments in the code: every public type of each engine's API with what its summaries
// say, as pages of the PurrDocs repository (purrnet.dev's docs), so the site has them with its search and engine picker.
//
//   node tools/reference.mjs --write <PurrDocs folder> [--version <version>] [--only <engine>[,...]]
//   node tools/reference.mjs --json <folder> [--code <checkout>]   what was read, as JSON, for a look at it
//
// It writes cheetah/<engine>/api/ and those pages' lines of SUMMARY.md, and nothing else. What a release before this one
// hasn't, or had, is marked with its versions, by reading every release's code from its tag (tools/reference/history.mjs):
// a minute or more the first time. Without --version the code is the next version's, not released yet. Needs dotnet, the
// tags, and `npm ci` in web/. Each language is read by its own reader in tools/reference/, and tools/reference/map.mjs says which page a type
// is on. .github/workflows/reference.yml runs it at each release.

import { execFile } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';
import { readGDScript, readGDScriptAttributes } from './reference/gdscript.mjs';
import { dated, releases } from './reference/history.mjs';
import { ENGINES } from './reference/map.mjs';
import { pagesOf } from './reference/pages.mjs';
import { readTypeScript } from './reference/typescript.mjs';
import { readUnreal } from './reference/unreal.mjs';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const run = promisify(execFile);
const option = name => { const i = process.argv.indexOf(name); return i < 0 ? undefined : process.argv[i + 1]; };
const code = resolve(option('--code') ?? root);

const PACKAGES = [['@purrnet/cheetah', 'cheetah/src/index.ts'], ['@purrnet/three', 'three/src/index.ts'], ['@purrnet/r3f', 'r3f/src/index.tsx'],
    ['@purrnet/babylon', 'babylon/src/index.ts'], ['@purrnet/phaser', 'phaser/src/index.ts'], ['@purrnet/pixi', 'pixi/src/index.ts'], ['@purrnet/pixi3d', 'pixi3d/src/index.ts'],
    ['@purrnet/consensus', 'consensus/src/index.ts'], ['@purrnet/consensus/play', 'consensus/src/play.ts'], ['@purrnet/vite', 'vite/src/index.ts'], ['@purrnet/vite/server', 'vite/src/server.ts']]
    .map(([name, entry]) => ({ package: name, entry }));

const out = join(root, 'build/reference/csharp');
let built;
async function build() {
    // No build servers: one of another build would hold this one up, or outlive it
    built ??= process.argv.includes('--built') ? Promise.resolve() : run('dotnet', ['build', join(root, 'tools/reference/csharp/reference.csproj'), '-c', 'Release', '-o', out, '--nologo', '-v', 'q', '--disable-build-servers', '-m:1'], { cwd: root })
        .catch(e => { throw Error(`dotnet build of tools/reference/csharp failed:\n${e.stdout}${e.stderr}`); });
    await built;
}
async function csharp(engine, folder) {
    await build();
    const { stdout } = await run('dotnet', [join(out, 'reference.dll'), engine, join(code, folder)], { cwd: root, maxBuffer: 1 << 28 });
    return JSON.parse(stdout);
}
const FOLDERS = { unity: 'unity/dev.purrnet.cheetah/Runtime', godot: 'godot/addons/purr/runtime', attributes: 'godot/addons/purr/build', 'godot-csharp': 'godot/addons/purr/csharp/Api', 'three-js': 'web/packages', unreal: 'unreal/Purr/Source/Purr/Public' };
const KNOWN = `${FOLDERS.attributes}/purr_gd_attributes.gd`;
const readers = {
    unity: () => csharp('unity', FOLDERS.unity),
    godot: async () => { const { types, left } = readGDScript(code, FOLDERS.godot); return { types: [...existsSync(join(code, KNOWN)) ? readGDScriptAttributes(code, KNOWN) : [], ...types], left }; },
    'godot-csharp': () => csharp('godot', FOLDERS['godot-csharp']),
    'three-js': async () => readTypeScript(code, PACKAGES.filter(p => existsSync(join(code, 'web/packages', p.entry)))),
    unreal: async () => readUnreal(code, FOLDERS.unreal),
};

const docs = option('--write'), json = option('--json'), only = option('--only')?.split(',') ?? Object.keys(ENGINES);
if ((!docs && !json) || only.some(e => !ENGINES[e])) {
    console.error('Usage: node tools/reference.mjs --write <PurrDocs folder> [--version <version>] [--only <engine>[,...]]\n       node tools/reference.mjs --json <folder>\nEngines: ' + Object.keys(ENGINES).join(', '));
    process.exit(2);
}
if (docs && !existsSync(join(docs, 'SUMMARY.md'))) { console.error(`${docs} is not a PurrDocs checkout: it has no SUMMARY.md.`); process.exit(2); }

const read = Object.fromEntries(await Promise.all(only.map(async e => [e, await readers[e]()])));
if (json) { mkdirSync(json, { recursive: true }); for (const e of only) writeFileSync(join(json, `${e}.json`), JSON.stringify(read[e], null, 1)); }
if (docs) {
    const version = option('--version');
    await build();
    const past = await releases(root, version, Object.values(FOLDERS));
    // The guides a reference page may lead to: the pages of the menu, by their titles there
    const summary = readFileSync(join(docs, 'SUMMARY.md'), 'utf8'), eol = summary.includes('\r\n') ? '\r\n' : '\n';
    const guides = new Map([...summary.matchAll(/\[([^\]]+)\]\(cheetah\/([^)]+)\)/g)].filter(m => existsSync(join(docs, 'cheetah', m[2]))).map(m => [m[2], m[1]]));
    let menu = summary.split(/\r?\n/);
    for (const engine of only) {
        const { types } = dated(read[engine], past, engine, version);
        const made = pagesOf(engine, { types: types.filter(t => !t.unsaid) }, { guides, version });
        const folder = join(docs, made.folder);
        for (const old of existsSync(folder) ? readdirSync(folder) : []) if (!(old in made.files)) rmSync(join(folder, old), { recursive: true });
        mkdirSync(folder, { recursive: true });
        for (const [file, text] of Object.entries(made.files)) writeFileSync(join(folder, file), text);
        // Its lines of the menu: where they are already, or at the end of Cheetah's
        const mine = l => l.includes(`](${made.folder}/`), top = menu.findIndex(l => l.includes('](cheetah/README.md)'));
        if (top < 0) throw Error(`${docs}/SUMMARY.md has no line for cheetah/README.md, so the reference has no place in the menu`);
        const end = menu.findIndex((l, i) => i > top && !/^\s+\*/.test(l)), was = menu.findIndex(mine);
        const at = was < 0 ? (end < 0 ? menu.length : end) : was;
        menu = menu.filter(l => !mine(l));
        menu.splice(at, 0, ...made.menu);
        const shown = types.filter(t => !t.unsaid && !t.gone), members = shown.reduce((n, t) => n + t.members.length, 0);
        console.log(`${ENGINES[engine].name}: ${Object.keys(made.files).length} pages of ${shown.length} types and ${members} members${made.more.length ? `; on More, as map.mjs names no page for them: ${made.more.join(', ')}` : ''}`);
    }
    writeFileSync(join(docs, 'SUMMARY.md'), menu.join(eol));
}
