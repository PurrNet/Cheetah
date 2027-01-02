// The match goes on in the next Play from where Play was stopped (Project Settings > Cheetah > Debug > Resume Match): a
// real Godot editor with no window, and the games it plays and ends, as a developer's Play and Stop do.
//   - stopped, a method changed and a field added, played: on from there, the new code in it
//   - a field's type changed: on from there, and told what wasn't kept
//   - a value set in the scene changed: from the beginning, and why is told
//   - discarded, or the option off: from the beginning, with nothing told
//   - a game that starts its match later (a menu): the saved match waits for it
//   - a match others could join: from the beginning, and why is told
//
//   node godot/tests/resume.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
//     [--csharp]     (its Counter in C#, on a Godot .NET)
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { freePort, run, start, until } from "../../tools/test_program.mjs";
import { saidWrong } from "./said_wrong.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" },
    csharp: { type: "boolean" } } });
const csharp = values.csharp ?? false, said = `godot resume${csharp ? " (C#)" : ""}`;
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) throw new Error(`${said}: --${needed} is needed`);
const work = resolve(values.work), project = join(work, "project"), at = join(work, "play");
const script = join(project, csharp ? "Counter.cs" : "counter.gd"), scene = join(project, "main.tscn"), saved = join(project, ".godot/purr/resume/match");
const env = { PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains"), TEST_PLAY: at };

rmSync(work, { recursive: true, force: true });
mkdirSync(join(project, ".godot"), { recursive: true });
cpSync(resolve(values.addon), join(project, "addons/purr"), { recursive: true });
cpSync(new URL("resume", import.meta.url), join(project, "addons/resume_test"), { recursive: true });
cpSync(new URL("shared_play/files.gd", import.meta.url), join(project, "addons/resume_test/files.gd"));
writeFileSync(script, csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Counter : SimulatedIdentity
{
    [Export] public int Begins = 5;
    [Export] public PackedScene TokenScene;
    public int Steps;
    public int Mark;

    [Simulate]
    void Step()
    {
        Steps += 1;
        if (Steps == 1)
        {
            var made = TokenScene.Instantiate<Token>();
            AddChild(made);
        }
        Mark = 1;
    }
}
` : `class_name Counter
extends SimulatedIdentity

@export var begins := 5
@export var token_scene: PackedScene
var steps := 0
var mark := 0


#@simulate
func _step(_delta: float) -> void:
	steps += 1
	if steps == 1:
		var made := token_scene.instantiate() as Token
		add_child(made)
	mark = 1
`);
// ...and a scene it makes, whose script gets a field meanwhile
const token = join(project, csharp ? "Token.cs" : "token.gd");
writeFileSync(token, csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Token : SimulatedIdentity
{
    public int Worth = 3;
}
` : `class_name Token
extends SimulatedIdentity

var worth := 3
`);
writeFileSync(join(project, "token.tscn"), `[gd_scene format=3]

[ext_resource type="Script" path="res://${csharp ? "Token.cs" : "token.gd"}" id="1"]

[node name="Token" type="Node3D"]
script = ExtResource("1")
`);
writeFileSync(scene, `[gd_scene format=3]

[ext_resource type="Script" path="res://${csharp ? "Counter.cs" : "counter.gd"}" id="1"]
[ext_resource type="PackedScene" path="res://token.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Counter" type="Node3D" parent="."]
script = ExtResource("1")
${csharp ? "Begins" : "begins"} = 6
${csharp ? "TokenScene" : "token_scene"} = ExtResource("2")
`);
writeFileSync(join(project, "project.godot"), `config_version=5

[application]

config/name="Resume"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"
Game="*res://addons/resume_test/game.gd"

[cheetah]

hosting_mode=3
debug/resume_match=true

[dotnet]

project/assembly_name="Resume"

[editor]

run/main_run_args="--headless --max-fps 60"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg", "res://addons/resume_test/plugin.cfg")
`);
writeFileSync(join(project, ".godot/extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
if (csharp) {
    const sdk = readdirSync(join(dirname(values.godot), "GodotSharp/Tools/nupkgs")).map((name) => /^Godot\.NET\.Sdk\.([\d.]+)\.nupkg$/.exec(name)?.[1]).find(Boolean);
    writeFileSync(join(project, "Resume.csproj"), `<Project Sdk="Godot.NET.Sdk/${sdk}">
  <PropertyGroup>
    <TargetFramework>${Number(sdk.split(".")[1]) >= 8 ? "net10.0" : "net8.0"}</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
  </PropertyGroup>
  <Import Project="addons/purr/csharp/PurrNet.Cheetah.Godot.props" />
</Project>
`);
    const compiled = spawnSync("dotnet", ["build", join(project, "Resume.csproj"), "--nologo", "-v", "q"], { encoding: "utf8", windowsHide: true });
    if (compiled.status !== 0) throw new Error(`${said}: dotnet build ended with ${compiled.status}\n${compiled.stdout}${compiled.stderr}`);
}
const imported = await run(values.godot, ["--headless", "--path", project, "--import"], { what: "the import", seconds: 120, env });
if (imported.code !== 0) throw new Error(`${said}: ${imported.why}\n${imported.out.slice(-4000)}`);

const editor = start(values.godot, ["--headless", "--editor", "--path", project], { what: "the editor", seconds: 900, env });
const seen = {};
function see(who) {
    for (let tries = 0; tries < 100; tries++) {
        try { return seen[who] = JSON.parse(readFileSync(`${at}.${who}`, "utf8")); } catch { /* Not yet, or as it is replaced */ }
        if (!seen[who]) return {};
        Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 5); // What it said before can be of the Play before
    }
    return seen[who];
}
const wait = (what, check, seconds = 180) => until(what, check, { seconds, every: 20, sees: () => JSON.stringify(seen) + editor.out.slice(-3000), wrong: () => (editor.over && "the editor ended by itself") || / error: .*/.exec(editor.out)?.[0] });
async function tell(who, order) {
    const file = `${at}.${who}.do`;
    writeFileSync(`${file}.tmp`, JSON.stringify(order));
    renameSync(`${file}.tmp`, file);
    await wait(`the ${who} hears ${JSON.stringify(order)}`, () => !existsSync(file));
}
let last = 0;
/** Play, until the new game shows its scene: what it says */
async function play() {
    await tell("editor", { do: "play" });
    await wait("the game is there", () => (see("game").pid ?? last) !== last);
    last = seen.game.pid;
}
const counts = (more = 0) => wait(`the count is past ${more}`, () => see("game").first > 0 && seen.game.steps > more && seen.game);
/** Stop, as the editor's button does it: how far the match was */
async function stop() {
    await tell("editor", { do: "stop" });
    await wait("the game has ended", () => see("editor").playing === false);
    return see("game").steps;
}
const set = (name, to) => tell("editor", { do: "set", name, to });
const told = (words) => wait(`the editor tells "${words}"`, () => (see("editor").told ?? "").includes(words), 20);
const change = (file, from, to) => {
    const text = readFileSync(file, "utf8");
    if (!text.includes(from)) throw new Error(`${said}: ${file} has no "${from}"`);
    writeFileSync(file, text.replace(from, to));
};
function check(right, what) {
    if (!right) throw new Error(`${what}: ${JSON.stringify(seen)}`);
}
const step = (text) => console.log(`${said}: ${text}`);

try {
    await wait("the editor is up", () => see("editor").ready, 120);
    await play();
    let f = await counts(200);
    check(f.first < 60 && f.mark === 1 && !see("editor").told, "the first Play isn't from the beginning");
    let was = await stop();

    change(script, csharp ? "Mark = 1;" : "mark = 1", csharp ? "Mark = 2;" : "mark = 2");
    change(token, csharp ? "public int Worth = 3;" : "var worth := 3", csharp ? "public int Worth = 3;\n    public Vector3 Home;" : "var worth := 3\nvar home := Vector3.ZERO");
    await play();
    f = await counts(was + 100);
    // Stop ends the game at once: the last second may not be saved
    check(f.first > was - 120 && f.first <= was + 60, `the second Play isn't from where the first was stopped (${was})`);
    check(f.mark === 2, "the changed method isn't in the match");
    await told("goes on");
    was = await stop();
    step("a stopped match goes on, with the code as it is now");

    await play();
    f = await counts();
    check(f.first > was - 120, `the third Play isn't from where the second was stopped (${was})`);
    was = await stop();
    change(script, csharp ? "public int Mark;" : "var mark := 0", csharp ? "public Vector3 Mark;" : "var mark := Vector3.ZERO");
    change(script, csharp ? "Mark = 2;" : "mark = 2", csharp ? "Mark = Vector3.One;" : "mark = Vector3.ONE");
    await play();
    f = await counts();
    check(f.first > was - 120, `a field of another type starts the match over (${was})`);
    await told("couldn't keep: 1 field");
    await stop();
    step("a field whose type changed starts at its default, and that is told");

    change(scene, "egins = 6", "egins = 7");
    await play();
    f = await counts(100);
    check(f.first < 60 && f.begins === 7, "a scene that changed still goes on");
    await told("started from the beginning");
    await stop();
    step("a scene that changed starts over, and says so");

    await tell("editor", { do: "discard" });
    await play();
    f = await counts(100);
    check(f.first < 60 && !see("editor").told, "a discarded match goes on");
    was = await stop();

    await set("cheetah/testing/start_server_flags", 0);
    await set("cheetah/testing/start_client_flags", 0);
    await play();
    await new Promise((done) => setTimeout(done, 1500));
    check(see("game").first === -1, "a match started by itself");
    await tell("game", { do: "start" });
    f = await counts();
    check(f.first > was - 120, `a match started later isn't from where the last was stopped (${was})`);
    step("a match started from a menu goes on too");

    await tell("game", { do: "open", port: await freePort() });
    await wait("the match is open", () => see("game").open);
    await new Promise((done) => setTimeout(done, 1500));
    await stop();
    await play();
    await tell("game", { do: "start" });
    f = await counts(100);
    check(f.first < 60, "a match others could join goes on");
    await told("join");
    await stop();
    step("a match others could join starts over, and says so");

    await set("cheetah/debug/resume_match", false);
    await play();
    await tell("game", { do: "start" });
    f = await counts(100);
    check(f.first < 60 && !see("editor").told && !existsSync(saved), "with the option off a match is kept");
    await stop();
    // Godot's editor may fail to change its C# for what a build made, and has faults of its own from then on: it can't let go of
    // what it had (its issue 78513), or (4.7) has a base class of two scripts twice
    const [sound] = csharp ? editor.out.split(/Failed to unload assemblies|ERROR: System\.ArgumentException: An item with the same key/) : [editor.out];
    const bad = saidWrong(sound);
    if (bad) throw new Error(`the editor said: ${bad}`);
    await tell("editor", { do: "quit" });
    console.log(`ok: ${said}`);
} catch (error) {
    console.error(`${said}: FAILED: ${error.message}\n${editor.out.slice(-3000)}`);
    process.exitCode = 1;
} finally {
    await editor.stop();
}
