// What a page vite build wrote asks for beside itself (app.mjs and typescript.mjs, through
// cmake/run_web_served_test.mjs --routes): the files in its dist/assets, the folder PURR_TEST_DIST names.
import { fileURLToPath } from 'node:url';
import { folder } from '../../tools/test_program.mjs';

const files = folder(process.env.PURR_TEST_DIST || fileURLToPath(new URL('.out/app/dist', import.meta.url)));

export default function routes(request, response) {
    if (!request.url.startsWith('/assets/')) return false;
    files(request, response);
    return true;
}
