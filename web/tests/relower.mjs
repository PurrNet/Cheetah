// A lowering keeps what TypeScript parsed for the one after it (Frontend.programOf). After each kind of edit to a project,
// one Frontend that has lowered it all along says what a new one says, and parses only what changed.
//
//   node web/tests/relower.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { mkdirSync, rmSync, utimesSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Frontend } from '../packages/vite/dist/lower/index.js';

const project = join(resolve(fileURLToPath(new URL('.', import.meta.url))), '.out', 'relower').replace(/\\/g, '/');
rmSync(project, { recursive: true, force: true });
const write = (path, text, age = 0) => {
    mkdirSync(dirname(join(project, path)), { recursive: true });
    writeFileSync(join(project, path), text);
    const time = Date.now() / 1000 - age;
    if (age) utimesSync(join(project, path), time, time);
};
const config = strict => JSON.stringify({ compilerOptions: { target: 'ES2022', module: 'ESNext', moduleResolution: 'bundler',
    experimentalDecorators: false, noImplicitAny: strict, lib: ['ES2022', 'DOM'], types: [], skipLibCheck: true }, include: ['src'] });
const runner = (speed, more = '') => `import { simulate, Simulated, type f32 } from "@purrnet/cheetah";
import { Lane } from "./lane.js";
${more}
export class Runner extends Simulated {
    speed: f32 = ${speed};
    lane = Lane.Left;
    @simulate run() { this.speed += 1; }
}
`;
write('tsconfig.json', config(false));
write('src/runner.ts', runner(1.25), 60);
write('src/lane.ts', 'export enum Lane { Left = 1, Right = 2 }\n', 60);

const kept = new Frontend(project);
const said = lowered => ({ purr: lowered.purr, empty: lowered.empty, files: [...lowered.files],
                           problems: lowered.problems.map(p => `${p.file}:${p.line}:${p.column} ${p.code} ${p.message}`) });
let files = null;
/** Lowers after `edit`, and says which of the program's files were parsed for it. */
function check(what, edit, expect) {
    edit?.();
    const now = said(kept.lower({ title: 'relower' }));
    assert.deepEqual(now, said(new Frontend(project).lower({ title: 'relower' })), what);
    expect(now);
    const last = files;
    files = new Map(kept.program.getSourceFiles().map(f => [f.fileName, f]));
    const parsed = [...files].filter(([name, file]) => last?.get(name) !== file).map(([name]) => name.replace(`${project}/`, ''));
    console.log(`ok - ${what}`);
    return parsed;
}
const fine = pattern => now => { assert.deepEqual(now.problems, []); assert.match(now.purr, pattern); };
const wrong = pattern => now => assert.match(now.problems.join('\n'), pattern);

assert.ok(check('the first lowering', null, fine(/speed = 1\.25/)).length > 50);
assert.deepEqual(check('nothing changed', null, fine(/speed = 1\.25/)), []);
assert.deepEqual(check('a number saved', () => write('src/runner.ts', runner(2.25)), fine(/speed = 2\.25/)), ['src/runner.ts']);
assert.deepEqual(check('...and again at once, as long as it was', () => write('src/runner.ts', runner(3.25)), fine(/speed = 3\.25/)), ['src/runner.ts']);
assert.deepEqual(check('saved with the same text', () => write('src/runner.ts', runner(3.25)), fine(/speed = 3\.25/)), []);
assert.deepEqual(check('another file it reads', () => write('src/lane.ts', 'export enum Lane { Left = 4, Right = 2 }\n'), fine(/4/)), ['src/lane.ts']);
const importing = 'import { pace } from "paces";\nexport const paced: number = pace;';
check('a package that is not there', () => write('src/runner.ts', runner(3.25, importing)), wrong(/PTS0010 .*paces/));
check('...and then is', () => {
    write('node_modules/paces/package.json', '{ "name": "paces", "version": "1.0.0", "types": "index.d.ts" }');
    write('node_modules/paces/index.d.ts', 'export declare const pace: number;\n');
}, fine(/speed = 3\.25/));
check('a file that went', () => rmSync(join(project, 'src/lane.ts')), wrong(/PTS0010 .*lane/));
check('...and came back', () => write('src/lane.ts', 'export enum Lane { Left = 1, Right = 2 }\n'), fine(/speed = 3\.25/));
const loose = 'export function twice(x) { return x + x; }';
check('what one tsconfig.json lets through', () => write('src/runner.ts', runner(3.25, loose)), fine(/speed = 3\.25/));
check('...and another does not', () => write('tsconfig.json', config(true)), wrong(/PTS0010 .*implicitly/));
