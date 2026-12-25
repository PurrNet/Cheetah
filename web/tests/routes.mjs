// What the test's page asks for beside itself (cmake/run_web_served_test.mjs --routes): web/'s files, read-only,
// with the types a browser needs to run them, and what mock_embed.mjs takes from elsewhere in the repository.
import { readFile } from 'node:fs/promises';
import { extname, normalize, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = resolve(fileURLToPath(new URL('..', import.meta.url)));
const beside = ['/cmake/page_host.mjs', '/platform/web/purr.js'];
const types = {
    '.js': 'text/javascript; charset=utf-8',
    '.mjs': 'text/javascript; charset=utf-8',
    '.wasm': 'application/wasm',
    '.json': 'application/json',
    '.map': 'application/json',
};

export default function routes(request, response) {
    const path = decodeURIComponent(request.url.split('?')[0]);
    const shared = beside.includes(path);
    if (!shared && !/^\/(node_modules|packages|tests)\//.test(path)) return false;
    const file = normalize(resolve(shared ? resolve(root, '..') : root, '.' + path));
    if (!shared && !file.startsWith(root + sep)) return false;
    readFile(file).then(bytes => {
        response.writeHead(200, {
            'content-type': types[extname(file)] || 'application/octet-stream',
            'cross-origin-resource-policy': 'same-origin',
        });
        response.end(bytes);
    }, () => {
        response.writeHead(404);
        response.end();
    });
    return true;
}
