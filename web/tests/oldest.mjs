// The oldest version of each renderer our packages take (tests/oldest/package.json): the tests of each on it, in Node. The
// starters are built and played on them by app_renderers.mjs --oldest, and instances are drawn by tests/instances_draw_*oldest.html.
//
//   npm ci --prefix web/tests/oldest
//   node web/tests/oldest.mjs
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { start } from '../../tools/test_program.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const manifest = path => JSON.parse(readFileSync(join(web, path, 'package.json'), 'utf8'));
const oldest = manifest('tests/oldest').devDependencies;
const newest = manifest('.').devDependencies;

for (const folder of readdirSync(join(web, 'packages'))) {
    if (folder === 'pixi3d') {
        // It takes PixiJS 3D's one version there is, and the PixiJS that asks for: the other tests are on them. Once there's
        // a newer one it's here too, in a folder of its own, since its PixiJS isn't the oldest @purrnet/pixi takes
        for (const [name, takes] of Object.entries(manifest(`packages/${folder}`).peerDependencies)) {
            assert.equal(takes, `>=${newest[name]}`, `@purrnet/pixi3d takes ${name} ${takes}, and web/package.json has ${newest[name]}: test the older one here`);
        }
        continue;
    }
    for (const [name, takes] of Object.entries(manifest(`packages/${folder}`).peerDependencies ?? {})) {
        if (!['three', 'react'].includes(name) && !['babylon', 'phaser', 'pixi', 'r3f'].includes(folder)) continue; // vite's and TypeScript's
        assert.equal(takes, `>=${oldest[name]}`, `@purrnet/${folder} takes ${name} ${takes}, and tests/oldest has ${oldest[name]}`);
        assert.equal(manifest(`tests/oldest/node_modules/${name}`).version, oldest[name], `run npm ci --prefix web/tests/oldest: its ${name} is another version`);
    }
}
console.log('ok - what each package takes is what is tested');

const hook = new URL('oldest/hook.mjs', import.meta.url).href;
const failed = [];
await Promise.all(['models', 'phaser', 'babylon', 'instances', 'instances_babylon', 'wheel_meshes', 'r3f'].map(async test => {
    const { out, why } = await start(process.execPath, ['--import', hook, join(web, 'tests', `${test}.mjs`)], { what: test, cwd: web, seconds: 120 }).ended;
    if (why) failed.push(test);
    console.log(why ? `FAILED - ${test}.mjs on the oldest versions: ${why}\n${out.trimEnd()}` : `ok - ${test}.mjs on the oldest versions`);
}));
if (failed.length) process.exit(1);
