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
const config = (strict, isolatedModules = false) => JSON.stringify({ compilerOptions: { isolatedModules, target: 'ES2022', module: 'ESNext', moduleResolution: 'bundler',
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

// TypeScript's errors are kept per file: one in a file that wasn't saved comes and goes with what it names, however far away that is
const far = (body, more = '') => `export const far = () => { ${body} };\n${more}`;
const near = 'import { far } from "./far.js";\nexport interface Face { a: number; }\nexport const near = () => far();\n';
const reader = (sum = 'for (const v of this.l) sum += v;') => `import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { near } from "./near.js";
export class Reader extends Simulated {
    n: i32 = 1; l: i32[] = [1, 2];
    @simulate add() { let sum: i32 = 0; ${sum} this.n = sum; }
}
export const read: number = near();
`;
const none = fine(/component Reader/), reads = wrong(/reader\.ts:7:14 PTS0010 .*not assignable to type 'number'/);
const late = text => `import { Simulated, simulate, type i32 } from "@purrnet/cheetah";
import type { Face } from "./near.js";
export class Late extends Simulated { n: i32 = 1; @simulate add() { this.n += 1; } }
export const late: number = ${text};
`;
const lacks = wrong(/late\.ts:4:29 PTS0010 .*'given'/), lacksB = wrong(/late\.ts:4:42 PTS0010 .*'b'/);
for (const isolated of [false, true]) {
    write('tsconfig.json', config(false, isolated));
    write('src/far.ts', far('return 1;'), 60);
    write('src/near.ts', near, 60);
    write('src/reader.ts', reader(), 60);
    write('src/runner.ts', runner(3.25), 60);
    check(`a function two files away${isolated ? ', with isolatedModules' : ''}`, null, none);
    assert.deepEqual(check('...gives another value', () => write('src/far.ts', far('return 2;')), none), ['src/far.ts']);
    assert.deepEqual(check('...gives a text', () => write('src/far.ts', far('return "2";')), reads), ['src/far.ts']);
    check('...and nothing changed', null, reads);
    check('...and another file is saved', () => write('src/runner.ts', runner(4.25)), reads);
    check('...gives a number again', () => write('src/far.ts', far('return 3;')), none);
    check('...while this file has a line that is read as another', () => write('src/reader.ts', reader('this.l.forEach(v => { sum += v; });')), none);
    check('...gives a text', () => write('src/far.ts', far('return "4";')), reads);
    check('...and the line is changed too', () => write('src/reader.ts', reader('this.l.forEach(v => { sum -= v; });')), reads);
    check('...gives a number', () => write('src/far.ts', far('return 5;')), none);
    write('src/late.ts', late('given'));
    check('a name that no file declares', null, lacks);
    check('...and a file declares for all', () => write('src/far.ts', far('return 5;', 'declare global { var given: number; }\n')), none);
    check('...as a text', () => write('src/far.ts', far('return 5;', 'declare global { var given: string; }\n')), wrong(/late\.ts:4:14 PTS0010 .*'string'/));
    check('...and does not any more', () => write('src/far.ts', far('return 5;')), lacks);
    check('...and a script declares', () => write('src/given.ts', 'var given = 2;\n'), none);
    check('...and the script went', () => rmSync(join(project, 'src/given.ts')), lacks);
    check('a field that its interface lacks', () => write('src/late.ts', late('({} as Face).b')), lacksB);
    check('...and another file adds', () => write('src/far.ts', far('return 5;', 'declare module "./near.js" { interface Face { b: number; } }\n')), none);
    check('...and does not any more', () => write('src/far.ts', far('return 5;')), lacksB);
    rmSync(join(project, 'src/late.ts'));
}
