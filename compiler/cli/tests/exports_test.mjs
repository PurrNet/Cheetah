// Exercise the Mach-O shipping link policy on real cross-target objects; never
// execute a cross-built program.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";

function run(executable, args) {
    const r = spawnSync(executable, args, { encoding: "utf8", windowsHide: true });
    assert.equal(r.status, 0, `${executable} ${args.join(" ")}\n${r.stderr}`);
    return r.stdout;
}
const [compiler, readobj, work] = process.argv.slice(2);
mkdirSync(work, { recursive: true });
const source = join(work, "exports.c");
writeFileSync(source, "__attribute__((noinline)) int PrivateGameFunction(void) { return 42; }\n"
    + "int main(void) { return PrivateGameFunction(); }\n");
for (const arch of ["arm64", "x86_64"]) {
    const output = join(work, `macos-${arch}`);
    run(compiler, [`--target=${arch}-apple-macos11`, "-nostdlib", "-fuse-ld=lld",
        "-Wl,-dead_strip,-S,-x,-no_exported_symbols", source, "-o", output]);
    const symbols = run(readobj, ["--symbols", "--macho-dysymtab", output]);
    assert.match(symbols, /Symbols \[\s*\]/);
    assert.match(symbols, /nextdefsym: 0/);
}
console.log("Shipping exports: macOS arm64/x86_64 passed.");
