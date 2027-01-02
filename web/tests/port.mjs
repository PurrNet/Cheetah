// `purr port` for TypeScript (packages/vite/src/port): each folder of tests/port is a page's project whose classes are ported, and
// its expected.txt is all that is said of it: each script's changes, what was done, what stays and what is left. The whole of src is
// named, or what names.txt says. Of each:
//   - a run writes nothing, and one with --write writes what was shown;
//   - a second run changes nothing.
// Then, for some: Windows' line endings and a file's mark (BOM) stay, --json and --apply do as they say, a file that isn't UTF-8 is
// left as it is, and each exit code comes: 0 nothing to do, 1 failed, 2 a mistake in the command, 3 all ported, 4 something left.
//
//   node web/tests/port.mjs [--purr <an installed purr>] [--only <name>] [--update]
//
// --purr: `purr port` too, which runs the porter of the project's own @purrnet/vite.

import { spawn } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2), option = name => args.includes(name) ? args[args.indexOf(name) + 1] : null;
const purr = option('--purr') && resolve(option('--purr')), only = option('--only'), update = args.includes('--update');
const cases = join(web, 'tests', 'port'), out = join(web, 'tests', '.out', 'port'), porter = join(web, 'packages', 'vite', 'bin', 'purr-port.mjs');
let failed = 0, passed = 0;
const check = (is, what, detail = '') => {
    if (is) return passed++;
    failed++;
    console.log(`FAILED: ${what}${detail ? `\n${detail}` : ''}`);
};

const run = (command, commandArgs, cwd) => new Promise(done => {
    const child = spawn(command, commandArgs, { cwd, windowsHide: true });
    let said = '', errors = '';
    child.stdout.setEncoding('utf8').on('data', text => said += text);
    child.stderr.setEncoding('utf8').on('data', text => errors += text);
    child.on('error', e => done({ code: -1, said, errors: String(e) }));
    child.on('close', code => done({ code, said, errors }));
});
const port = (cwd, ...rest) => run(process.execPath, [porter, ...rest], cwd);

/** The project `name` by itself, as `change` makes each of its scripts. */
function project(name, as = name, change = text => Buffer.from(text)) {
    const to = join(out, as);
    rmSync(to, { recursive: true, force: true });
    mkdirSync(join(to, 'src'), { recursive: true });
    for (const file of ['tsconfig.json', 'vite.config.ts']) if (existsSync(join(cases, name, file))) cpSync(join(cases, name, file), join(to, file));
    if (existsSync(join(cases, name, 'public'))) cpSync(join(cases, name, 'public'), join(to, 'public'), { recursive: true });
    for (const file of readdirSync(join(cases, name, 'src'))) writeFileSync(join(to, 'src', file), change(readFileSync(join(cases, name, 'src', file), 'utf8').replaceAll('\r\n', '\n'), file));
    return to;
}
const scripts = root => Object.fromEntries(readdirSync(join(root, 'src')).map(file => [`src/${file}`, readFileSync(join(root, 'src', file))]));
const isSame = (a, b) => Object.keys(a).every(file => a[file].equals(b[file]));
const asSaid = of => of.said.replaceAll('\r\n', '\n') + (of.errors && `(errors) ${of.errors}`);

async function one(name) {
    // (names.txt: what is named in place of the whole folder)
    const named = join(cases, name, 'names.txt'), what = existsSync(named) ? readFileSync(named, 'utf8').trim().split(/\s+/) : ['src'];
    const root = project(name), before = scripts(root), shown = await port(root, ...what), file = join(cases, name, 'expected.txt');
    const text = `${asSaid(shown)}(code ${shown.code})\n`;
    if (update) writeFileSync(file, text);
    check(existsSync(file) && readFileSync(file, 'utf8').replaceAll('\r\n', '\n') === text, `${name} is ported as tests/port/${name}/expected.txt has it (--update writes it)`, text);
    check(isSame(before, scripts(root)), `${name}: nothing is written without --write`);
    const written = await port(root, '--write', '--json', ...what), data = JSON.parse(written.said), after = scripts(root);
    check(written.code === shown.code && data.code === shown.code && data.notWritten.length === 0 && data.written.length === data.files.length, `${name}: --write writes every script that changes`, written.errors);
    for (const { path, after: to } of data.files) check(after[path].equals(Buffer.from(to, 'base64')) && !after[path].equals(before[path]), `${name}: ${path} is written as it was shown`);
    for (const path of Object.keys(before)) if (!data.files.some(f => f.path === path)) check(after[path].equals(before[path]), `${name}: ${path}, which isn't ported, stays as it was`);
    const again = JSON.parse((await port(root, '--write', '--json', ...what)).said);
    check(again.files.length === 0 && isSame(after, scripts(root)), `${name}: a second run changes nothing`, again.files.map(f => f.diff).join('\n'));
}

async function endings() {
    const plain = JSON.parse((await port(project('names', 'names-lf'), '--json', 'src')).said);
    const windows = JSON.parse((await port(project('names', 'names-crlf', text => Buffer.from(`\uFEFF${text.replaceAll('\n', '\r\n')}`)), '--json', 'src')).said);
    const text = f => Buffer.from(f.after, 'base64').toString('utf8');
    check(windows.files.length === plain.files.length && windows.files.every((f, i) => text(f) === `\uFEFF${text(plain.files[i]).replaceAll('\n', '\r\n')}`), "a script's line endings and its mark stay", windows.files.map(f => JSON.stringify(text(f))).join('\n'));
}

async function applied() {
    const root = project('seconds', 'applied'), shown = await port(root, '--json', 'src'), data = JSON.parse(shown.said), kept = join(root, 'shown.json');
    writeFileSync(kept, shown.said);
    const before = scripts(root), file = join(root, 'src', 'kart.ts');
    writeFileSync(file, `${before['src/kart.ts']}// Changed since\n`);
    const late = await port(root, '--apply', kept);
    check(late.code === 1 && /Not written: src\/kart\.ts changed on disk/.test(late.said) && readFileSync(file, 'utf8').endsWith('// Changed since\n'), '--apply writes no script that changed since', late.said + late.errors);
    writeFileSync(file, before['src/kart.ts']);
    const now = await port(root, '--apply', kept);
    check(now.code === 0 && readFileSync(file).equals(Buffer.from(data.files[0].after, 'base64')), '--apply writes what was shown', now.said + now.errors);
}

async function codes() {
    const root = project('clean', 'codes'), says = async (what, code, words, ...rest) => {
        const got = await port(root, ...rest);
        check(got.code === code && words.test(got.said + got.errors), `${what} ends with ${code}`, `${got.code}\n${got.said}${got.errors}`);
    };
    await says('a mistake in the command', 2, /port doesn't take '--all'/, '--all', 'src');
    await says('no script', 2, /port needs the scripts or folders/);
    await says('a file that is not there', 1, /no file or folder src\/gone\.ts/, 'src/gone.ts');
    await says('a file that is no script', 1, /isn't a TypeScript file/, 'tsconfig.json');
    await says('a script ported whole', 3, /Written: src\/walker\.ts/, '--write', 'src/walker.ts');
    await says('a script that is simulated', 0, /Nothing to do\. These scripts are already simulated\./, 'src');
}

/** A script by its name: what stays is said of the class in it, and one that shows things is ported where it's the one with a tick there. */
async function byName() {
    const root = project('stays', 'named'), oak = await port(root, 'src/oak.ts');
    check(oak.code === 4 && /src\/oak\.ts:3: Oak is a Three\.js Object3D\. Put its game part in a class that extends Simulated\./.test(oak.said), 'a class that extends one of the project\'s is the one that is named', oak.said + oak.errors);
    writeFileSync(join(root, 'src', 'hud.ts'), 'export class Hud {\n  shown = 0;\n\n  update(): void {\n    this.shown = 1;\n  }\n}\n');
    const found = await port(root, 'src'), named = await port(root, 'src/hud.ts');
    check(/src\/hud\.ts:1: Hud shows things or runs the page, by its name\. Name its file to make it simulated\./.test(found.said) && named.code === 3, 'a script that shows things is ported by its name alone', found.said + named.said);
}

/** What extends an engine's object is parted the same whatever the game counts in, and one that counts in meters is told of the setting. */
async function inMeters() {
    const pixels = project('split', 'split-pixels'), plain = project('split', 'split-meters'), config = join(plain, 'vite.config.ts'), lines = of => asSaid(of).split('\n').filter(line => !/^Left for you/.test(line));
    writeFileSync(config, readFileSync(config, 'utf8').replace('pixels: true', ''));
    const was = lines(await port(pixels, 'src')), got = lines(await port(plain, 'src')), more = got.filter(line => !was.includes(line)), less = was.filter(line => !got.includes(line));
    check(!/pixels/.test(readFileSync(config, 'utf8')) && !less.length && more.length === 1 && /^ {2}vite\.config\.ts:\d+: The match counts in meters, with y up\. Write purr\(\{ pixels: true \}\) in vite\.config\.ts\.$/.test(more[0]), 'a split class is the same without `pixels: true`, with one line more', [...less.map(l => `- ${l}`), ...more.map(l => `+ ${l}`)].join('\n'));
}

async function otherLetters() {
    const root = project('clean', 'latin', text => Buffer.from(`// Caf\u00e9\n${text}`, 'latin1')), before = scripts(root), got = await port(root, '--write', 'src');
    check(got.code === 4 && /This file isn't written in UTF-8\. Save it as UTF-8, then port again\./.test(got.said) && isSame(before, scripts(root)), "a file that isn't UTF-8 stays as it is", got.said + got.errors);
}

async function throughPurr() {
    const root = project('seconds', 'through'), own = await port(root, 'src'), got = await run(purr, ['port', 'src'], root);
    check(got.code === own.code && asSaid(got) === asSaid(own), "`purr port` says what the project's porter does", got.said + got.errors);
    const named = await run(purr, ['port', '--write', 'src/kart.ts'], root), again = await run(purr, ['port', 'src/kart.ts'], root);
    check(named.code === 4 && /Written: src\/kart\.ts/.test(named.said) && !/ported/.test(again.said), '`purr port` writes, and has nothing to change after', again.said + again.errors);
    const alone = mkdtempSync(join(tmpdir(), 'purr port '));
    try {
        writeFileSync(join(alone, 'player.ts'), 'export class Player { update() {} }\n');
        const nowhere = await run(purr, ['port', 'player.ts'], alone);
        check(nowhere.code === 1 && /isn't in a TypeScript project/.test(nowhere.errors), 'a script of no project is refused', nowhere.said + nowhere.errors);
        writeFileSync(join(alone, 'tsconfig.json'), '{}\n');
        const without = await run(purr, ['port', 'player.ts'], alone);
        check(without.code === 1 && /has no @purrnet\/vite\. Run `npm install -D @purrnet\/vite`/.test(without.errors), 'a project without the package is told to add it', without.said + without.errors);
    } finally {
        rmSync(alone, { recursive: true, force: true });
    }
}

const jobs = [...readdirSync(cases).sort().map(name => [name, () => one(name)]), ['endings', endings], ['applied', applied], ['codes', codes], ['byName', byName], ['inMeters', inMeters], ['otherLetters', otherLetters], ...purr ? [['throughPurr', throughPurr]] : []]
    .filter(([name]) => !only || name === only);
await Promise.all(Array.from({ length: 4 }, async () => {
    for (let job = jobs.shift(); job; job = jobs.shift()) await job[1]().catch(e => check(false, job[0], e.stack));
}));
console.log(failed ? `${failed} checks failed, ${passed} passed` : `passed (${passed} checks)`);
process.exitCode = failed ? 1 : 0;
