// Values in Play: a real Godot editor with no window plays a game, a developer picks its nodes in the Remote tree, and
// what they change in the Inspector goes into the match.
//   - each kind of value, of a node and of a SimulatedComponent, of two nodes at once, and while the match is paused: the
//     match's code has it, and what watches the field ran
//   - a value the field can't have: said, and the node has the match's again
//   - this machine's own field (_mine): changed as any Godot game's
//   - in another machine's match: read only, with why, until this one runs its own again
//
//   node godot/tests/inspect.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
//     [--csharp]     (its scripts in C#, on a Godot .NET)
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { freePort, run, start, until } from "../../tools/test_program.mjs";
import { saidWrong } from "./said_wrong.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" },
    csharp: { type: "boolean" } } });
const csharp = values.csharp ?? false, said = `godot inspect${csharp ? " (C#)" : ""}`;
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) throw new Error(`${said}: --${needed} is needed`);
const work = resolve(values.work), project = join(work, "project"), ending = csharp ? "cs" : "gd";
const env = { PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains") };

rmSync(work, { recursive: true, force: true });
mkdirSync(join(project, ".godot"), { recursive: true });
cpSync(resolve(values.addon), join(project, "addons/purr"), { recursive: true });
cpSync(new URL("inspect", import.meta.url), join(project, "addons/inspect_test"), { recursive: true });
for (const file of ["files.gd", "inspector.gd"]) cpSync(new URL(`shared_play/${file}`, import.meta.url), join(project, "addons/inspect_test", file));
// What the match's code found in each field is in one beside it: `words` and `words_in`. Godot shows a C# field where it's an
// [Export] alone
writeFileSync(join(project, `Keeper.${ending}`), csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Keeper : SimulatedIdentity
{
    public enum Moods { Calm, Angry }

    [Export] public int health = 5;
    [Export] public float speed = 1.5f;
    [Export] public bool open;
    [Export] public string words = "none";
    [Export] public Vector3 home;
    [Export] public Moods mood;
    public float speed_in;
    public bool open_in;
    public string words_in = "";
    public Vector3 home_in;
    public Moods mood_in;
    public int steps;
    public int heard;
    public int was;
    [Export, Local] public int _mine = 7;

    [Simulate]
    void Step()
    {
        steps += 1;
        speed_in = speed;
        open_in = open;
        words_in = words;
        home_in = home;
        mood_in = mood;
    }

    [OnChanged(nameof(health))]
    void HealthChanged(int before, int now)
    {
        heard += 1;
        was = before;
    }
}
` : `class_name Keeper
extends SimulatedIdentity

enum Moods { CALM, ANGRY }

@export var health := 5
@export var speed := 1.5
var open := false
var words := "none"
var home := Vector3.ZERO
var mood := Moods.CALM
var marks: Array[int] = [1, 2]
var prices: Dictionary[int, float] = {}
@export var friends: Array[Keeper] = []
var chosen := -1
var speed_in := 0.0
var open_in := false
var words_in := ""
var home_in := Vector3.ZERO
var mood_in := Moods.CALM
var marks_in := 0
var prices_in := 0.0
var friends_in := 0
var nobody_in := false
var steps := 0
var heard := 0
var was := 0
var _mine := 7


#@simulate
func step(_delta: float) -> void:
	steps += 1
	speed_in = speed
	open_in = open
	words_in = words
	home_in = home
	mood_in = mood
	marks_in = 0
	for mark in marks:
		marks_in += mark
	prices_in = prices.get(4, 0.0)
	friends_in = 0
	for friend in friends:
		friends_in += friend.health
	nobody_in = chosen == -1


#@on(Simulated.player_joined)
func joined(player: int) -> void:
	chosen = player


#@on_changed(health)
func health_changed(before: int, _now: int) -> void:
	heard += 1
	was = before
`);
writeFileSync(join(project, `Shield.${ending}`), csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Shield : SimulatedComponent
{
    [Export] public int strength = 3;
    public int strength_in;

    [Simulate] void Step() { strength_in = strength; }
}
` : `class_name Shield
extends SimulatedComponent

var strength := 3
var strength_in := 0


#@simulate
func step(_delta: float) -> void:
	strength_in = strength
`);
writeFileSync(join(project, "main.tscn"), `[gd_scene format=3]

[ext_resource type="Script" path="res://Keeper.${ending}" id="1"]
[ext_resource type="Script" path="res://Shield.${ending}" id="2"]

[node name="Main" type="Node3D"]

[node name="Keeper" type="Node3D" parent="."]
script = ExtResource("1")

[node name="Shield" type="Node" parent="Keeper"]
script = ExtResource("2")

[node name="Other" type="Node3D" parent="."]
script = ExtResource("1")
`);
writeFileSync(join(project, "project.godot"), `config_version=5

[application]

config/name="Inspect"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"
Game="*res://addons/inspect_test/game.gd"

[cheetah]

hosting_mode=3

[dotnet]

project/assembly_name="Inspect"

[editor]

run/main_run_args="--headless --max-fps 60"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg", "res://addons/inspect_test/plugin.cfg")
`);
writeFileSync(join(project, ".godot/extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
if (csharp) {
    const sdk = readdirSync(join(dirname(values.godot), "GodotSharp/Tools/nupkgs")).map((name) => /^Godot\.NET\.Sdk\.([\d.]+)\.nupkg$/.exec(name)?.[1]).find(Boolean);
    writeFileSync(join(project, "Inspect.csproj"), `<Project Sdk="Godot.NET.Sdk/${sdk}">
  <PropertyGroup>
    <TargetFramework>${Number(sdk.split(".")[1]) >= 8 ? "net10.0" : "net8.0"}</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
  </PropertyGroup>
  <Import Project="addons/purr/csharp/PurrNet.Cheetah.Godot.props" />
</Project>
`);
    const compiled = spawnSync("dotnet", ["build", join(project, "Inspect.csproj"), "--nologo", "-v", "q"], { encoding: "utf8", windowsHide: true });
    if (compiled.status !== 0) throw new Error(`${said}: dotnet build ended with ${compiled.status}\n${compiled.stdout}${compiled.stderr}`);
}
const imported = await run(values.godot, ["--headless", "--path", project, "--import"], { what: "the import", seconds: 120, env });
if (imported.code !== 0) throw new Error(`${said}: ${imported.why}\n${imported.out.slice(-4000)}`);

const played = { at: join(work, "play") }, host = { at: join(work, "host") };
const editor = start(values.godot, ["--headless", "--editor", "--path", project], { what: "the editor", seconds: 600, env: { ...env, TEST_PLAY: played.at } });
function see(one, who) {
    try { one[who] = JSON.parse(readFileSync(`${one.at}.${who}`, "utf8")); } catch { /* Not yet, or as it is replaced */ }
    return one[who] ?? {};
}
const wait = (what, check, seconds = 60) => until(what, check, { seconds, every: 20, sees: () => JSON.stringify([played, host.game]) + editor.out.slice(-3000),
    wrong: () => (editor.over && "the editor ended by itself") || (host.run?.over && !host.leaves && `the host ended by itself:\n${host.run.out}`) || / error: .*/.exec(editor.out)?.[0] });
async function tell(one, who, order) {
    const file = `${one.at}.${who}.do`;
    writeFileSync(`${file}.tmp`, JSON.stringify(order));
    renameSync(`${file}.tmp`, file);
    await wait(`the ${who} hears ${JSON.stringify(order)}`, () => !existsSync(file), 120);
}
const has = (node, one = played) => see(one, "game").nodes?.[node].has ?? {};
const shows = () => see(played, "editor").inspector ?? {};
/** Picks nodes in the Remote tree */
async function look(...nodes) {
    await tell(played, "editor", { do: "look", ids: nodes.map((node) => played.game.nodes[node].id) });
    await wait(`the Inspector shows ${nodes}`, () => shows().path?.endsWith(`/Main/${nodes[0]}`) && Object.keys(shows().rows).some((row) => row in has(nodes[0])));
}
const type = (property, ...values) => typeIn(property, "", ...values);
/** ...in the field for a `part` of the value ("x"), or "" */
async function typeIn(property, part, ...values) {
    await tell(played, "editor", { do: "type", property, part, values });
    await wait(`${property} is typed`, () => see(played, "editor").typed === true, 5);
}
function check(right, what) {
    if (!right) throw new Error(`${what}: ${JSON.stringify([played, host.game])}`);
}
const rest = (ms) => new Promise((done) => setTimeout(done, ms));
const step = (text) => console.log(`${said}: ${text}`);

try {
    await wait("the editor is up", () => see(played, "editor").ready, 120);
    await tell(played, "editor", { do: "play" });
    await wait("the game plays", () => Number(has("Keeper").steps) > 30, 180);

    await look("Keeper");
    await rest(700);
    check(shows().note === "" && !shows().fixed.includes("health"), "its values can't be changed");
    await type("health", "40");
    await wait("the match has the health", () => has("Keeper").health === "40" && has("Keeper").heard === "1" && has("Keeper").was === "5");
    const typed = { speed: "2.25", open: "true", words: '"hé, you"', home: "Vector3(1, -2, 3.5)", mood: "1" };
    for (const [name, value] of Object.entries(typed)) await type(name, value);
    for (const [name, value] of Object.entries(typed)) await wait(`the match has ${name}`, () => has("Keeper")[name] === value && has("Keeper")[`${name}_in`] === value);
    if (!csharp) {
        await type("marks", "[7, 8, 9]");
        await wait("the match has the list", () => has("Keeper").marks_in === "24");
        await type("prices", "{ 4: 2.5 }");
        await wait("the match has the dictionary", () => has("Keeper").prices_in === "2.5");
        // A list of nodes, as Godot's debugger sends them, and a player's number that stands for nobody
        await type("friends", `[Object(EncodedObjectAsID,"object_id":${played.game.nodes.Other.id})]`);
        await wait("the match has the nodes", () => has("Keeper").friends_in === "5");
        await wait("the node has them too", () => has("Keeper").friends === "Other");
        await type("friends", "[]");
        await wait("the match has none of them", () => has("Keeper").friends_in === "0" && has("Keeper").friends === "");
        await type("chosen", "-1");
        await wait("the match has nobody", () => has("Keeper").nobody_in === "true" && has("Keeper").chosen === "-1");
    }
    await type("_mine", "8");
    await rest(1300); // ...past where the node is given what the match has
    check(Object.entries(typed).every(([name, value]) => has("Keeper")[name] === value) && has("Keeper")._mine === "8" && has("Keeper").health === "40", "a value didn't stay");
    check(has("Other").health === "5" && has("Other").words === '"none"', "another node changed");
    step("a node's values go into the match, and what watches one runs");

    check(!/Can't change/.test(editor.out), "a change was refused");
    await type("health", "99999999999");
    await wait("the refusal is said", () => /Can't change health of Keeper: `Keeper` takes an int from -2147483648 to 2147483647 for `health`, not 99999999999\./.test(editor.out));
    await wait("the node has the match's again", () => has("Keeper").health === "40");
    check(has("Keeper").heard === "1", "a refused change ran what watches it");
    step("a value the field can't have is refused, with why");

    await look("Keeper/Shield");
    await type("strength", "11");
    await wait("the match has the component's", () => has("Keeper/Shield").strength_in === "11");
    await look("Keeper", "Other");
    await type("health", "60");
    await wait("both have it", () => ["Keeper", "Other"].every((node) => has(node).health === "60" && Number(has(node).heard) > 0));
    step("a component's, and two nodes' at once");

    // Those that come in the middle of a script, Godot hands to a script last to first
    await tell(played, "game", { do: "busy" });
    await look("Keeper");
    for (const at of [3, 4, 5, 6]) {
        await type("speed", `${at}.25`, `${at}.5`, `${at}.75`);
        await wait("the match has the last of three quick changes", () => has("Keeper").speed_in === `${at}.75`, 15);
        await typeIn("home", "x", `Vector3(${at}, 0, 0)`);
        await wait("the match has the part that was typed", () => has("Keeper").home_in === `Vector3(${at}, -2, 3.5)`, 15);
    }
    step("quick changes, in their order");

    await look("Keeper");
    await tell(played, "game", { do: "pause" });
    await wait("the match is paused", () => see(played, "game").paused);
    await type("health", "70");
    await wait("the paused match has it", () => has("Keeper").health === "70" && has("Keeper").was === "60");
    const at = has("Keeper").steps;
    await rest(300);
    check(played.game.paused && has("Keeper").steps === at, "a change resumed the match");
    await tell(played, "game", { do: "resume" });
    await wait("it goes on", () => Number(has("Keeper").steps) > Number(at) + 30 && has("Keeper").health === "70");
    step("a paused match's, which stays paused");

    const port = await freePort();
    host.run = start(values.godot, ["--headless", "--max-fps", "60", "--path", project], { what: "the host", seconds: 300, env: { ...env, TEST_PLAY: host.at } });
    await wait("the host plays", () => Number(has("Keeper", host).steps) > 5, 120);
    await tell(host, "game", { do: "open", port });
    await wait("the host's match is open", () => see(host, "game").server && host.game.state === 2);
    await tell(played, "game", { do: "join", port });
    await wait("the played game is in the host's match", () => see(played, "game").state === 2 && !played.game.server && has("Keeper").health === "5");
    await wait("its values are read only, with why", () => shows().note === "These values can't be changed now: another machine runs the match. Change it there."
        && ["health", "speed", "words"].every((name) => shows().fixed.includes(name)));
    check(!shows().fixed.includes("_mine") && !shows().fixed.includes("position"), "what isn't the match's is read only");
    await wait("the match goes on", () => Number(has("Keeper").steps) > 90); // A join gives this machine's own values their first ones
    await type("_mine", "9");
    await rest(1300);
    check(has("Keeper")._mine === "9", "this machine's own value didn't stay");
    await tell(played, "game", { do: "start" });
    await wait("a match of its own again, whose values can be changed", () => see(played, "game").server && shows().note === "" && !shows().fixed.some((row) => row in has("Keeper")));
    await type("health", "80");
    await wait("the match has it", () => has("Keeper").health === "80" && has("Keeper").was === "5");
    check(has("Keeper", host).health === "5", "the host's match changed");
    step("another machine's match is read only, and says why");

    const wrong = saidWrong(editor.out, (line) => line.includes("Can't change health of Keeper"));
    if (wrong) throw new Error(`the editor said: ${wrong}`);
    host.leaves = true;
    await tell(host, "game", { do: "quit" });
    await tell(played, "editor", { do: "quit" });
    console.log(`ok: ${said}`);
} catch (error) {
    console.error(`${said}: FAILED: ${error.message}\n${editor.out.slice(-3000)}`);
    process.exitCode = 1;
} finally {
    await Promise.all([editor.stop(), host.run?.stop()]);
}
