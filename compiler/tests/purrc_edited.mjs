// A purrc as it is rebuilt from a compiler source with a comment edited: the same program, but for its runtime
// identity (PURR_SIMULATION_RUNTIME, a hash of the compiler's and the engine's sources, compiler/CMakeLists.txt),
// which goes into every game's simulation identity. Writes <to>, a copy of <purrc> with that identity's text,
// <runtime>, changed in its last digit wherever it is. For purrc_restat.cmake, which builds a game with the copy.
//
// node purrc_edited.mjs <purrc> <to> <runtime>
import { readFileSync, writeFileSync } from 'node:fs';

const [from, to, runtime] = process.argv.slice(2);
if (!/^[0-9a-f]{64}$/.test(runtime ?? '')) {
    console.error(`the runtime identity is 64 hex digits, not '${runtime}'`);
    process.exit(1);
}
const bytes = readFileSync(from);
const was = Buffer.from(runtime, 'latin1');
const now = Buffer.from(runtime.slice(0, -1) + (runtime.at(-1) === '0' ? '1' : '0'), 'latin1');
let count = 0;
for (let at = bytes.indexOf(was); at >= 0; at = bytes.indexOf(was, at + was.length)) {
    now.copy(bytes, at);
    count++;
}
if (!count) {
    console.error(`${from} doesn't hold its runtime identity ${runtime}: is it this build's purrc?`);
    process.exit(1);
}
writeFileSync(to, bytes);
console.log(`${to}: the runtime identity ${now.toString('latin1')}, in ${count} place${count === 1 ? '' : 's'}`);
