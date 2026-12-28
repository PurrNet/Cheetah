// node --import web/tests/oldest/hook.mjs <a test>: the renderers a test and our packages import are this folder's.
import { readFileSync } from 'node:fs';
import { createRequire, registerHooks } from 'node:module';
import { pathToFileURL } from 'node:url';

const here = createRequire(import.meta.url);
const renderers = Object.keys(JSON.parse(readFileSync(new URL('package.json', import.meta.url), 'utf8')).devDependencies);

// As a bundler has them: one Three.js, for what imports it and what requires it, and Phaser without its sources' own packages
const files = { three: './node_modules/three/build/three.module.js', phaser: 'phaser/dist/phaser.js' };

let resolving = false; // newer Nodes run this hook for `here.resolve` too

registerHooks({
    resolve(name, context, next) {
        const [renderer] = renderers.filter(one => name === one || name.startsWith(`${one}/`));
        if (!renderer || resolving) return next(name, context);
        const wanted = files[name] ?? name;
        if (context.conditions.includes('import')) return next(wanted, { ...context, parentURL: import.meta.url });
        resolving = true;
        try {
            return { url: pathToFileURL(here.resolve(wanted)).href, shortCircuit: true };
        } finally {
            resolving = false;
        }
    },
});
