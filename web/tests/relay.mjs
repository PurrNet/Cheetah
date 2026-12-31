// A PurrLay on this machine (platform/tests/purrlay_local.mjs) in a process of its own, for a test whose own does other
// work: a match gives up on a relay that is silent for 5 seconds, as one would be that shares its thread with a compiler.
import { fork } from 'node:child_process';
import { once } from 'node:events';
import { fileURLToPath } from 'node:url';
import { createPurrLay } from '../../platform/tests/purrlay_local.mjs';

const here = fileURLToPath(import.meta.url);

/** The relay's address, and how to end it. `options`: createPurrLay's. */
export async function startRelay(options = {}) {
    const child = fork(here, ['serve', JSON.stringify(options)], { windowsHide: true, execArgv: [] });
    const [url] = await Promise.race([once(child, 'message'),
        once(child, 'exit').then(([code]) => { throw Error(`the test's relay ended as it started (exit code ${code})`); })]);
    return { url, close: () => child.kill() };
}

if (process.argv[1] === here && process.argv[2] === 'serve') {
    process.on('disconnect', () => process.exit()); // The test ended, however it did
    process.send((await createPurrLay(JSON.parse(process.argv[3]))).url);
}
