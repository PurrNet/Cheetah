// Shove, a whole game no page has, written from the addon's pages alone (godot/tests/shove; Unity's is
// unity/tests/guide/Shove): made in an empty project from the install on, and played by its own buttons and keys,
// alone and, with --online, by two Godots through a room's code on PurrNet's shared test relay.
//
//   node godot/tests/shove.mjs --godot <Godot console executable> --addon <the addon> --work <folder> [--purr <purr>] [--online]
//
// The install is the README's: the zip of the addon's repository, as GitHub makes it, put in the open project by Godot's
// AssetLib > Import... window, and the plugin ticked. What the plugin sets up by itself (its autoload) is not written
// here: it has to have done so.

import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { start as program } from "../../tools/test_program.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" }, online: { type: "boolean" } } });
const said = "godot shove";
function fail(message) {
    console.error(`${said}: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "work"]) if (!values[needed]) fail(`--${needed} is needed`);
const here = join(dirname(fileURLToPath(import.meta.url)), "shove");
const work = resolve(values.work), project = join(work, "project");

// The zip GitHub makes of the addon's repository: what a release puts there, with the addon under test, archived by git,
// which leaves out what the repository's .gitattributes say
const laid = join(work, "repository"), zip = join(work, "Cheetah-Godot-main.zip");
function run(command, args, cwd = laid) {
    const ran = spawnSync(command, args, { cwd, encoding: "utf8", windowsHide: true });
    if (ran.status !== 0) fail(`${command} ${args.join(" ")}: ${ran.stderr || ran.error}`);
    return ran.stdout.trim();
}
for (const made of [project, laid]) {
    rmSync(made, { recursive: true, force: true });
    mkdirSync(made, { recursive: true });
}
run(process.execPath, [join(dirname(fileURLToPath(import.meta.url)), "..", "..", "tools", "release.mjs"), "--lay", "godot", laid]);
rmSync(join(laid, "addons", "purr"), { recursive: true });
cpSync(values.addon, join(laid, "addons", "purr"), { recursive: true });
run("git", ["init", "-q"]);
run("git", ["-c", "core.autocrlf=false", "-c", "core.safecrlf=false", "add", "-f", "-A"]);
run("git", ["-c", "core.autocrlf=false", "archive", "--format=zip", "--prefix=Cheetah-Godot-main/", "-o", zip, run("git", ["write-tree"])]);

// An empty project, whose one plugin is the test's own (assetlib/install.gd), which presses what a person presses
cpSync(join(here, "..", "assetlib"), join(project, "addons", "assetlib"), { recursive: true });
const main = 'run/main_scene="res://main.tscn"\n'; // Set once the scene is there
writeFileSync(join(project, "project.godot"), `${readFileSync(join(here, "project.godot"), "utf8").replaceAll("\r\n", "\n").replace(main, "")}
[editor_plugins]

enabled=PackedStringArray("res://addons/assetlib/plugin.cfg")
`);

const env = { ASSETLIB_ZIP: zip, PURR: values.purr ? resolve(values.purr) : "", PURR_TOOLCHAINS: join(work, "toolchains") };
function start(what, seconds, args) {
    const ran = program(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env });
    ran.ended = ran.ended.then(({ why, out, seconds: took }) => {
        const erred = out.match(/SCRIPT ERROR: .*/)?.[0];
        if (why || erred) fail(`${why ?? `${what} had a script error`}${erred ? ` (${erred})` : ""}\n${out.slice(-6000)}`);
        console.log(`${said}: ${what} (${took.toFixed(1)} s)`);
        for (const line of out.match(/\[measured\].*/g) ?? []) console.log(line);
    });
    return ran;
}

const installed = start("installed from its zip in the open editor: AssetLib > Import..., Install, ticked", 180, ["--editor"]);
await installed.ended;
if (!installed.out.includes("ok: installed")) fail(`the install didn't end\n${installed.out.slice(-4000)}`);
if (/^(ERROR|WARNING)/m.test(installed.out)) fail(`installing the addon wrote an error\n${installed.out.slice(-6000)}`);
rmSync(join(project, "addons", "assetlib"), { recursive: true });
const settings = readFileSync(join(project, "project.godot"), "utf8");
if (!settings.includes('"res://addons/purr/plugin.cfg"')) fail(`ticking the plugin didn't reach project.godot\n${settings}`);
writeFileSync(join(project, "project.godot"), settings.replace('"res://addons/assetlib/plugin.cfg", ', "").replace("[application]\n\n", `[application]\n\n${main}`));
// The game's own files
for (const name of readdirSync(here)) if (name !== "project.godot") cpSync(join(here, name), join(project, name));
cpSync(join(here, "..", "test_kit.gd"), join(project, "test_kit.gd"));

// The editor, opened again with the plugin on and the game there, and closed once the plugin has done its part
const opened = start("the editor opened with the plugin on", 180, ["--editor", "--quit-after", "600"]);
await opened.ended;
if (!/^Purr=/m.test(readFileSync(join(project, "project.godot"), "utf8"))) fail(`the plugin didn't set itself up\n${opened.out.slice(-4000)}`);
if (/^(ERROR|WARNING)/m.test(opened.out)) fail(`opening the project wrote an error\n${opened.out.slice(-6000)}`);
writeFileSync(join(project, "build_game.gd"), `extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true)
	for problem in build.diagnostics:
		printerr("%s:%d %s" % [problem.file, problem.line, problem.message])
	quit(0 if ok and build.diagnostics.is_empty() else 1)
`);
await start("built", 600, ["--script", "res://build_game.gd"]).ended;
await start("two rounds played and won alone", 120, ["--script", "res://play.gd", "--", "alone"]).ended;
await start("a fall brings the player back", 60, ["--script", "res://play.gd", "--", "fall"]).ended;
if (values.online) {
    const host = start("online, the host", 200, ["--script", "res://play.gd", "--", "host"]);
    await host.says(/ok: room \S+\./).catch((error) => fail(`no room opened on the relay: ${error.message}`));
    const friend = start("online, the friend", 150, ["--script", "res://play.gd", "--", "friend", host.out.match(/ok: room (\S+)\./)[1]]);
    await Promise.all([host.ended, friend.ended]);
    const [one, other] = [host, friend].map((ran) => ran.out.match(/ok: won (.*)\./)?.[1]);
    if (!one || one !== other) fail(`the two show different winners: "${one}" and "${other}"`);
    console.log(`${said}: both show "${one}"`);
}
// The plugin not ticked: the game says so, as nothing in it would move
const ticked = readFileSync(join(project, "project.godot"), "utf8");
writeFileSync(join(project, "project.godot"), ticked.replace(/\[(autoload|editor_plugins)\]\n[^[]*/g, ""));
const unticked = start("played with the plugin not ticked", 60, ["--quit-after", "30"]);
await unticked.ended;
writeFileSync(join(project, "project.godot"), ticked);
const told = unticked.out.match(/Turn on PurrNet Cheetah in Project > Project Settings > Plugins/g)?.length ?? 0;
if (told !== 1) fail(`with the plugin not ticked, the game should say so once, and said it ${told} times\n${unticked.out.slice(-3000)}`);
console.log(`ok: ${said}`);
