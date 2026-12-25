// A project opened in Godot's editor for the first time, with the addon in it and no purr on the machine, as a developer
// who just copied the addon in has it: the addon fetches its purr while the editor scans the project, and the editor
// neither crashes nor has a script err. The archive comes from a server of this test's own on 127.0.0.1, slowly, so the
// fetch is going on through the whole scan; what's in it is no real purr.
//
//   node godot/tests/first_open.mjs --godot <Godot console executable> --addon <the built addon> --work <folder>
//        [--opens <how many first opens, 3>]

import { cpSync, existsSync, mkdirSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { currentHost, makeZip, sha256 } from "../../tools/fetch_conformance.mjs";
import { run, serve } from "../../tools/test_program.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, opens: { type: "string", default: "3" } } });
const said = "godot first open";
for (const needed of ["godot", "addon", "work"]) {
    if (values[needed]) continue;
    console.error(`${said}: --${needed} is needed`);
    process.exit(2);
}
const work = resolve(values.work), project = join(work, "project"), toolchains = join(work, "toolchains");
const VERSION = "0.0.1", LIMIT = 90;

const executable = process.platform === "win32" ? "purr.exe" : "purr";
const archive = makeZip({ [`bin/${executable}`]: { data: Buffer.alloc(4000000, "not really purr "), method: "store" } });
const archives = ["x64", "arm64"].map((cpu) => ({ host: currentHost(process.platform, cpu), name: "purr.zip", bytes: archive.length, sha256: sha256(archive) }));

// The archive in 200 parts, 25 ms apart: five seconds
const server = await serve((asked, answer) => {
    answer.writeHead(200, { "Content-Length": archive.length, Connection: "close" });
    const part = Math.ceil(archive.length / 200);
    let at = 0;
    const timer = setInterval(() => {
        answer.write(archive.subarray(at, at + part));
        at += part;
        if (at < archive.length) return;
        clearInterval(timer);
        answer.end();
    }, 25);
    answer.on("close", () => clearInterval(timer));
});

// Ends the editor once the addon's purr is there, or with 3 where the fetch failed
const QUITS = `@tool
extends EditorPlugin

var _done := 0

func _process(_delta: float) -> void:
	var own: PurrToolchain = PurrToolchain.the()
	if own.phase == PurrToolchain.Phase.FAILED:
		printerr("first open: ", own.words())
		get_tree().quit(3)
	if own.phase == PurrToolchain.Phase.READY:
		_done += 1
		if _done == 30:
			print("first open: fetched")
			get_tree().quit()
`;

function makeProject() {
    rmSync(work, { recursive: true, force: true });
    mkdirSync(join(project, "addons", "first_open"), { recursive: true });
    cpSync(values.addon, join(project, "addons", "purr"), { recursive: true });
    writeFileSync(join(project, "addons", "purr", "purr.json"), JSON.stringify({ source: "https://example.invalid/{version}/{name}", archives }));
    writeFileSync(join(project, "addons", "first_open", "plugin.cfg"), `[plugin]\n\nname="First open test"\ndescription=""\nauthor="PurrNet"\nversion="0.1"\nscript="quits.gd"\n`);
    writeFileSync(join(project, "addons", "first_open", "quits.gd"), QUITS);
    writeFileSync(join(project, "main.tscn"), `[gd_scene format=3]\n\n[node name="Main" type="Node3D"]\n`);
    writeFileSync(join(project, "project.godot"), `config_version=5\n\n[application]\n\nconfig/name="First open"\nrun/main_scene="res://main.tscn"\n\n` +
        `[editor_plugins]\n\nenabled=PackedStringArray("res://addons/purr/plugin.cfg", "res://addons/first_open/plugin.cfg")\n`);
}

function open() {
    const env = { PURR: "", PURR_TOOLCHAINS: toolchains, PURR_RELEASES: `${server.url}/v{version}/{name}` };
    return run(values.godot, ["--headless", "--editor", "--path", project], { what: "the editor", seconds: LIMIT, env });
}

let failed = 0;
for (let n = 1; n <= Number(values.opens); n++) {
    makeProject();
    const { why: ended, late, out, seconds } = await open();
    const erred = out.match(/SCRIPT ERROR: .*/)?.[0];
    const fetched = existsSync(toolchains) && readdirSync(toolchains).some((folder) => existsSync(join(toolchains, folder, "bin", executable)));
    const why = erred && !late ? `a script erred (${erred})${ended ? `, and ${ended}` : ""}`
        : ended ? ended
        : !fetched ? "the addon's purr wasn't fetched" : "";
    console.log(`${said}: open ${n}: ${why || "the purr was fetched, with no error"} (${seconds.toFixed(1)} s)`);
    if (!why) continue;
    failed++;
    console.error(out.slice(-4000));
}
await server.close();
if (failed) {
    console.error(`${said}: FAILED: ${failed} of ${values.opens} first opens`);
    process.exit(1);
}
console.log(`ok: ${said}`);
