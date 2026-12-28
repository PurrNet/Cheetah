// purr_godot_update: the Cheetah panel's Update button (addons/purr/build/purr_update_row.gd) against a GitHub of this
// machine's own: update.gd has what is looked for, shown, installed and refused.
//   node godot/tests/update.mjs --godot <Godot console executable> --work <folder>

import { cpSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

import { makeZip } from "../../tools/fetch_conformance.mjs";
import { run, serve } from "../../tools/test_program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const { values } = parseArgs({ options: { godot: { type: "string" }, work: { type: "string" } } });
for (const needed of ["godot", "work"]) {
    if (!values[needed]) {
        console.error(`--${needed} is needed. See the top of godot/tests/update.mjs.`);
        process.exit(2);
    }
}
const project = join(resolve(values.work), "project"), addons = join(here, "..", "addons");
rmSync(project, { recursive: true, force: true });
mkdirSync(join(project, "tests"), { recursive: true });
cpSync(join(addons, "purrnet"), join(project, "addons", "purrnet"), { recursive: true });
cpSync(join(here, "update.gd"), join(project, "tests", "update.gd"));
cpSync(join(addons, "purr", "build", "purr_update_row.gd"), join(project, "tests", "purr_update_row.gd"));
writeFileSync(join(project, "project.godot"), 'config_version=5\n\n[application]\n\nconfig/name="Purr update test"\n');

const addon = (name, version) => makeZip({
    [`addons/${name}/plugin.cfg`]: `[plugin]\n\nname="${name}"\nversion="${version}"\nscript="plugin.gd"\n`,
    [`addons/${name}/plugin.gd`]: `# ${version}\n`,
});
// Each folder is a repository whose newest release is another: /<repository>/releases/latest sends on to its tag
const newest = { same: "v0.5.0", older: "v0.4.9", newer: "v0.10.0", half: "v0.10.0", odd: "nightly" };
const site = await serve((request, response) => {
    const [, repository, , ...rest] = new URL(request.url, "http://127.0.0.1").pathname.split("/");
    const tag = newest[repository];
    if (tag && rest.join("/") === "latest") return response.writeHead(302, { location: `${site.url}/${repository}/releases/tag/${tag}` }).end();
    const file = rest.join("/").match(/^download\/v([\d.]+)\/(purr|purrnet)-godot-addon\.zip$/);
    if (tag && file && !(repository === "half" && file[2] === "purr")) return response.writeHead(200).end(addon(file[2], file[1]));
    return response.writeHead(404).end();
});
async function godot(what, seconds, ...args) {
    const { why, out, seconds: took } = await run(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env: { PURR_UPDATE_SITE: site.url } });
    console.log(`--- ${why ?? what} (${took.toFixed(1)} s)\n${out}`);
    return !why && !out.includes("SCRIPT ERROR"); // A script that errs goes on, and Godot's exit code doesn't say it
}
const ok = await godot("import", 600, "--import") && await godot("update", 90, "--script", "res://tests/update.gd");
await site.close();
process.exit(ok ? 0 : 1);
