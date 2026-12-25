// purr_godot_fetch: the addon's fetch of its own purr (fetch.gd), against the server every engine's is held to
// (tools/fetch_conformance.mjs, C10_fetch_faults), whose record says what was asked of it.
//   node godot/tests/fetch.mjs --godot <Godot console executable> --addon <the built addon> --purr <purr> --work <folder>

import { cpSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

import { startFetchFaultServer } from "../../tools/fetch_conformance.mjs";
import { run } from "../../tools/test_program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, purr: { type: "string" }, work: { type: "string" } } });
for (const needed of ["godot", "addon", "purr", "work"]) {
    if (!values[needed]) {
        console.error(`--${needed} is needed. See the top of godot/tests/fetch.mjs.`);
        process.exit(2);
    }
}
// The demo's project, since a build comes to its purr only where there is something to build
const project = join(resolve(values.work), "project");
rmSync(project, { recursive: true, force: true });
cpSync(join(here, "..", "Demo"), project, { recursive: true, filter: (path) => ![".godot", "addons", "bin", "obj"].includes(basename(path)) });
cpSync(resolve(values.addon), join(project, "addons", "purr"), { recursive: true });
mkdirSync(join(project, "tests"), { recursive: true });
cpSync(join(here, "fetch.gd"), join(project, "tests", "fetch.gd"));
mkdirSync(join(project, ".godot"), { recursive: true });
writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");

const server = await startFetchFaultServer({ version: "0.0.1" });
const says = join(project, "server.json");
writeFileSync(says, JSON.stringify(server.info()));
const env = { PURR_COMMAND: "", PURR: resolve(values.purr), PURR_FETCH_SERVER: says };
async function godot(what, seconds, ...args) {
    const { why, out, seconds: took } = await run(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env });
    console.log(`--- ${why ?? what} (${took.toFixed(1)} s)\n${out}`);
    return !why && !out.includes("SCRIPT ERROR"); // A script that errs goes on, and Godot's exit code doesn't say it
}
let ok = await godot("import", 600, "--import") && await godot("fetch", 150, "--script", "res://tests/fetch.gd");
for (const [is, what] of server.caseChecks()) {
    console.log(`${is ? "ok  " : "FAIL"} ${what}`);
    ok &&= is;
}
await server.close();
for (const frontend of ["godot", "godot-csharp"]) console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: "C10_fetch_faults", frontend, pass: ok })}`);
process.exit(ok ? 0 : 1);
