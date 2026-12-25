// `npx purr-relay` (packages/vite/bin/purr-relay.mjs) runs Purr's own relay from an installed @purrnet/vite, where the
// repository's relay/ isn't: the package carries a copy of it in packages/vite/relay/. This holds the copy to the
// relay, so a change to relay/ that isn't copied fails here, with what to run.
//
//   node web/tests/relay_copy.mjs
import { existsSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const relay = join(web, '..', 'relay');
if (!existsSync(relay)) {
    console.log("SKIPPED: no relay/ beside web/ (a Cheetah-Web checkout): the package's copy is the relay");
    process.exit(0);
}
const stale = ['relay.mjs', 'lobbies.mjs'].filter(name =>
    !readFileSync(join(relay, name)).equals(readFileSync(join(web, 'packages', 'vite', 'relay', name))));
if (stale.length) {
    console.log(`FAILED: web/packages/vite/relay/ isn't the relay: ${stale.join(' and ')} differ from relay/'s. ` +
        `Copy them from the repository's root: cp ${stale.map(name => `relay/${name}`).join(' ')} web/packages/vite/relay/`);
    process.exit(1);
}
console.log("relay_copy: @purrnet/vite's purr-relay carries the relay as relay/ has it");
