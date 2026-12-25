// purr_godot_packages: the PurrNet Packages window (addons/purrnet) alone in a project, as it is before the framework's
// addon is there: packages.gd against tools/packages_site.mjs, the purrnet.dev Unreal's window is tested against too.
//   node godot/tests/packages.mjs --godot <Godot console executable> --work <folder> [--addon <the window's addon>]

import { cpSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

import { startPackagesSite } from "../../tools/packages_site.mjs";
import { run } from "../../tools/test_program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const { values } = parseArgs({ options: { godot: { type: "string" }, work: { type: "string" }, addon: { type: "string", default: join(here, "..", "addons", "purrnet") } } });
for (const needed of ["godot", "work"]) {
    if (!values[needed]) {
        console.error(`--${needed} is needed. See the top of godot/tests/packages.mjs.`);
        process.exit(2);
    }
}
const project = join(resolve(values.work), "project");
rmSync(project, { recursive: true, force: true });
mkdirSync(join(project, "tests"), { recursive: true });
cpSync(values.addon, join(project, "addons", "purrnet"), { recursive: true });
for (const script of ["packages.gd", "test_kit.gd"]) cpSync(join(here, script), join(project, "tests", script));
writeFileSync(join(project, "project.godot"), 'config_version=5\n\n[application]\n\nconfig/name="Purr packages test"\n');

const site = await startPackagesSite("godot");
const expected = join(project, "expected.json");
writeFileSync(expected, JSON.stringify(site.expected));
// The sign-in is kept here, not in this user's own PurrNet folder
const env = { PURRNET_API: site.api, PURRNET_CONFIG: join(project, "config"), PURRNET_EXPECTED: expected };
async function godot(what, seconds, ...args) {
    const { why, out, seconds: took } = await run(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env });
    console.log(`--- ${why ?? what} (${took.toFixed(1)} s)\n${out}`);
    return !why && !out.includes("SCRIPT ERROR"); // A script that errs goes on, and Godot's exit code doesn't say it
}
let ok = await godot("import", 600, "--import") && await godot("packages", 120, "--script", "res://tests/packages.gd");
for (const [is, what] of site.keyChecks()) {
    console.log(`${is ? "ok  " : "FAIL"} ${what}`);
    ok &&= is;
}
await site.close();
process.exit(ok ? 0 : 1);
