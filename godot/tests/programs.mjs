// purr_godot_programs: every program the addon starts goes through one script (purr_program.gd), which starts it whatever
// folders Godot opens at that moment (programs.gd).
//   node godot/tests/programs.mjs --godot <Godot console executable> --addon <the built addon> --work <folder>

import { cpSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

import { run } from "../../tools/test_program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" } } });
for (const needed of ["godot", "addon", "work"]) {
    if (!values[needed]) {
        console.error(`--${needed} is needed. See the top of godot/tests/programs.mjs.`);
        process.exit(2);
    }
}

let ok = true;
const addon = resolve(values.addon);
for (const file of readdirSync(addon, { recursive: true })) {
    if (!file.endsWith(".gd") || file.endsWith("purr_program.gd")) continue;
    for (const [i, line] of readFileSync(join(addon, file), "utf8").split("\n").entries()) {
        if (!/^[^#]*\bOS\.(execute|create_process|create_instance)/.test(line)) continue;
        ok = false;
        console.log(`FAIL ${file}:${i + 1} starts a program with Godot's OS, which can fail on Windows while a folder is opened. Start it with build/purr_program.gd.`);
    }
}

const project = join(resolve(values.work), "project");
rmSync(project, { recursive: true, force: true });
mkdirSync(join(project, ".godot"), { recursive: true });
cpSync(addon, join(project, "addons", "purr"), { recursive: true });
cpSync(join(here, "programs.gd"), join(project, "programs.gd"));
writeFileSync(join(project, "project.godot"), 'config_version=5\n\n[application]\n\nconfig/name="Programs"\n');
writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
const { why, out } = await run(values.godot, ["--headless", "--path", project, "--script", "res://programs.gd", "--", process.execPath],
    { what: "the programs", seconds: 120 });
console.log(out);
if (why) console.log(`FAIL ${why}`);
ok &&= !why && !/^(SCRIPT )?ERROR: |^WARNING: /m.test(out);
process.exit(ok ? 0 : 1);
