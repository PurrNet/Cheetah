---
title: Testing your game
features: [time-travel-inspect, desync-check]
---

A test plays the match as a player would: it starts the match, presses keys, lets ticks run and reads what the match
did. The match runs the same way in a test as in Play, so what a test reads is what a player gets.
The web examples use the starter's `Runner`. The other examples play [the arena shooter](shooter.md).

:::unity
A PlayMode test (Unity Test Framework) loads your scene, starts the match, presses keys and reads what happened.
To check simulated code without opening Unity, see [Running the match without Unity](run-without-unity.md).

A project made from one of Unity's templates has the Test Framework. A minimal one adds it: Window > Package Manager,
**+** > **Install package by name...**, `com.unity.test-framework` (or `"com.unity.test-framework": "1.4.6"` in
`Packages/manifest.json`, the version Unity 6000.0 offers).

## The assemblies

A test assembly can't name the classes of `Assembly-CSharp`, so the game's scripts go in an assembly of their own:
a folder with the scripts and an `.asmdef`.

`Assets/Game/Game.asmdef`:

```json
{
  "name": "Game",
  "references": ["PurrNet.Runtime", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics", "UnityEngine.UI"]
}
```

`Assets/Tests/Tests.asmdef`:

```json
{
  "name": "Tests",
  "references": ["Game", "PurrNet.Runtime", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics", "UnityEngine.UI"],
  "optionalUnityReferences": ["TestAssemblies"]
}
```

For standalone UDP without Unity UI, the same two files can be smaller. Save the first under
`Assets/Game` and the second under `Assets/Tests` alongside the scripts they compile.

```json
{
  "name": "Game",
  "references": ["PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics"]
}
```

```json
{
  "name": "Tests",
  "references": ["Game", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics"],
  "optionalUnityReferences": ["TestAssemblies"]
}
```

If you create the project and scripts together for a batch run, you can avoid first-compile errors for
`[On<T>]`. Before launching Unity, put `-langversion:11` (Unity 6000.5 and newer) or `-langversion:preview` (Unity
6000.4 and older) on its own line in `Assets/csc.rsp` and
beside each game or test `.asmdef` (`Assets/Game/csc.rsp` and `Assets/Tests/csc.rsp` here).
Keep any other compiler options. If the file already sets `-langversion:`, review that setting before changing it.

Otherwise Cheetah adds the option during compilation unless you've chosen a language version.
Unity can print the same CS8652 errors several times before recompiling successfully in the same run.
Check the final result before treating an early `Tundra build failed` as a failed test run.
Unity 2022.3 doesn't recompile in a project's first run: write the files first, or run it a second time.

`PurrNet.Cheetah.Api` is what simulated scripts use; `PurrNet.Cheetah.Runtime` has the `PurrRunner`, which a
test starts the match with, and which a plain script of the game reads too (`PurrRunner.current.room`, a menu's room
code). Standalone projects get `PlayerID` from `PurrNet.Cheetah.Runtime`. You can omit `PurrNet.Runtime` from
both lists, but scripts that name `PlayerID` still need `using PurrNet;`. Include `PurrNet.Runtime` when
PurrNet Lion supplies `PlayerID`. `Unity.Mathematics` has `float2` and `float3`, which `devices.mouse.position` and
others are; it is installed with Cheetah. Omit `UnityEngine.UI` if neither assembly uses it. The scenes a test loads are in the
build's scene list (File > Build Profiles).

## The tests

On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None` in the code of this page: the form with it is
deprecated there and gives a warning.

```csharp unity
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class ArenaTests
{
    PurrRunner runner;
    string held;
    bool tapSpace;

    // The keys the test holds, given to the match as this machine's input each frame
    void Press(ref PurrEmbedInput input)
    {
        input = default; // This test supplies all the devices
        if (held != null) Assert.IsTrue(input.Hold(held), $"Unknown key '{held}'");
        if (tapSpace)
        {
            Assert.IsTrue(input.Hold("space"));
            tapSpace = false; // Clear the request. Leave Space in this frame's input.
        }
    }

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        // Play makes the runner for you; a test makes its own
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        Assert.IsTrue(runner.running, $"the game loads: {runner.message}");
        Session.Start(); // a match of this machine's own, whatever the runner's start flags say
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        runner.editInput -= Press;
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator TheHostsPlayerWalksRight()
    {
        // The match makes the host's player as it starts: wait for it
        Player me = null;
        var until = Time.realtimeSinceStartup + 10;
        while (me == null)
        {
            Assert.Less(Time.realtimeSinceStartup, until, "a player was made for the host");
            yield return null;
            foreach (var p in Object.FindObjectsByType<Player>(FindObjectsSortMode.None))
                if (p.isOwner) me = p;
        }

        var from = me.transform.position.x;
        held = "d";
        yield return new WaitForSeconds(1);
        held = null;
        Assert.Greater(me.transform.position.x, from + 2, "D moved the player right");
    }

    [UnityTest]
    public IEnumerator OneFrameOfSpaceFiresAShot()
    {
        var until = Time.realtimeSinceStartup + 10;
        while (!System.Array.Exists(Object.FindObjectsByType<Player>(FindObjectsSortMode.None), p => p.isOwner))
        {
            Assert.Less(Time.realtimeSinceStartup, until, "waiting for the host's player");
            yield return null;
        }
        tapSpace = true;
        while (Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length == 0)
        {
            Assert.Less(Time.realtimeSinceStartup, until, "waiting for the shot");
            yield return null;
        }
    }

    [UnityTest]
    public IEnumerator SpaceFiresAShotThatGoesAfterTwoSeconds()
    {
        yield return new WaitForSeconds(0.5f);
        held = "space";
        yield return new WaitForSeconds(0.2f);
        held = null;
        Assert.AreEqual(1, Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length, "one shot, however long Space is held");
        yield return new WaitForSeconds(2.5f);
        Assert.AreEqual(0, Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length, "the shot is gone after 2 seconds");
    }
}
```

```csharp unity support file=Player.cs
public class Player : SimulatedIdentity { }
```

```csharp unity support file=Projectile.cs
public class Projectile : SimulatedIdentity { }
```

- **The runner** (`PurrRunner`) is what plays the match on this machine. Play adds one for any scene with a simulated
  script; a test's scene is loaded by the test, so it adds one itself. `runner.running` is true once your game is loaded and can
  play a match, and `runner.message` says why not where it isn't.
- **`Session.Start()` starts the match.** A runner made by code has no start flags. One in the scene opens your
  [test room](network.md#your-test-room) with its flags, and `Session.Start()` plays alone in its place, with no network.
- **Before sending a command to a scene object**, wait for `target != null && target.entity != default`
  with a deadline, just as the test above waits for its player. The runner can start before that object
  represents an entity. After a scene change, look up the current object again.
- **If ticks advance but every scene object keeps a default entity**, check File > Build Profiles > Scene List.
  If you deleted and recreated the scene, its path can still look right while the list holds its old GUID.
  When `PurrBuild.Batch` reports a stale GUID, remove the entry, add the scene again at the same
  position and rebuild. Unity 6000.3 can keep the old GUID if a setup script replaces the list in
  one assignment. Prepare the complete replacement list first, preserving order and enabled flags.
  For the recreated scene use `new EditorBuildSettingsScene(new GUID(AssetDatabase.AssetPathToGUID(path)), enabled)`.
  Set `EditorBuildSettings.scenes = System.Array.Empty<EditorBuildSettingsScene>();` then assign the prepared list.
- **Keys** go through `runner.editInput` in PlayMode and in built players, including headless bots. Each runner frame
  starts with a fresh device read. Set `input = default;` first if the bot should ignore real devices. Call `Hold` for
  each key in a chord every frame you want it held. `Hold` returns false for an unknown name. Use the exact spelling in
  `PurrInputReader.Keys`, including `"a"`, `"digit2"` for the top row, `"numpad2"`, `"space"`, `"enter"`, `"leftArrow"`,
  `"leftShift"` and `"leftCtrl"`. Neither `"2"` nor `"Alpha2"` names a key here.
- **One-frame taps** work when the key is still held at the end of the runner's edit. All `editInput` subscribers
  edit the same input by reference, in subscription order. Only the final value reaches the game. If a scene bot
  and a PlayMode test both subscribe `Press`, the first call resets `tapSpace` and the second clears Space with
  `input = default;`. Subscribe once. If a guest bot shares the scene, subscribe it only when launching as a guest.
  Returning early from `Start` still leaves `Update` running.
- **Repeated taps** need a frame with the key up between presses. A frame can run zero or several ticks: a key let go and
  pressed again before a tick goes up in the next one and down in the one after, and more taps than one before a tick are
  one. Wait for the simulated press counter to advance before the next tap.
  There is no fixed minimum in milliseconds. Use a real-time timeout and assert the game result, since the tick
  that receives a key or command can affect a physics outcome.
- **Axes** use the project's Input Manager bindings. With the defaults, hold `"a"` for Horizontal -1 or `"d"` for +1.
  For a guest, edit the guest runner's input and wait for its owned player to appear. Check that player's movement
  before testing a collision or handoff. An unowned object reads the host's input.
- **The mouse** goes the same way, in the same callback: `input.mouseX` and `input.mouseY` are the pointer, in the
  screen's logical pixels from its **top** left (y goes down, unlike `Input.mousePosition`), and `input.mouseButtons` the
  held buttons, a bit each: left `1`, right `2`, middle `4` (`input.mouseButtons |= 1;` holds the left button).
- **What the match did** is read as a HUD reads it: the simulated objects' fields and transforms, as this frame
  shows them. Wait for it by frames or seconds (`yield return null`, `WaitForSeconds`); the match runs its ticks
  between them. Integer/bool fields update immediately; `float` and `Vector3` fields interpolate across frames between
  ticks, so in high-FPS headless `-batchmode -nographics` tests a newly set float (such as a cooldown jumping from `0`
  to `3.0`) may read a tiny blended value on its first frame unless marked `[Snap]` (e.g. `[Snap] public float stunTimer;`).
  Transforms glide between ticks the same way unless snapped (`entity.Snap()` in an `[On<T>]` handler).
- **A target to shoot at**: a scene of its own, with a `Player` placed in it that nobody owns. An object
  nobody owns reads the host's keys, so mark `Control` `[Simulate, With<Owner>]` to keep the target still. Put the
  scene in the build's scene list too. The match plays the scenes open as the runner starts, and the build's first
  scene isn't loaded unless it's one of them, a match the test starts again included.
:::

:::godot godot-csharp
## Tests without a window

A test is a script Godot runs with `--script`, with no window and no editor: it opens the main scene, presses keys,
waits for ticks and reads what the match did.
:::

:::godot-csharp
The script is GDScript, as `godot --script` runs a GDScript, and it reads your C# nodes' fields with `get("Field")`.
The keys it presses reach your C# code as a player's, so a C# game is tested as a GDScript one is.
:::

:::godot godot-csharp
### Set up the project without the editor

Turning the plugin on in the editor writes two things into `project.godot`. On a machine that never opens the editor
(a CI runner, a fresh checkout), write them yourself:

```
[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")
```

`Purr` is the node that runs the match on this machine. Input Map actions written by hand are `move_left={...}`, with no
quotes around the name: Godot ignores a quoted one.

### Build the game

```gdscript
# tests/build_game.gd
extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true)
	var explained := false
	for problem in build.diagnostics:
		printerr(PurrDock.line_of(problem))
		if problem.severity == "error":
			explained = true
	if not ok and not explained:
		printerr("Simulation build failed. " + build.output)
	quit(0 if ok and build.diagnostics.is_empty() else 1)
```

`PurrDock.line_of(problem)` prints the script, location and diagnostic code when available, followed by the message
and notes. This script exits with code 1 for any diagnostic in `PurrBuild.diagnostics`, including a
Cheetah warning. Other tools report their own warnings separately.

**Before the first import on Godot 4.7.2**, create the project's `.godot` directory if needed. Put
`res://addons/purr/purr.gdextension` on its own line in `.godot/extension_list.cfg` if missing. Keep any other
extensions listed there. This lets Godot load the extension at startup and avoids a crash when it discovers
the extension during import. Repeat this setup if CI starts with an empty cache.
:::

:::godot
Run from the project directory in a shell with `&&` (including PowerShell 7). The chain stops on failure.

```
godot --headless --path . --import &&
godot --headless --path . --script res://tests/build_game.gd &&
godot --headless --path . --script res://tests/test_arena.gd &&
godot --headless --path . --quit-after 60
```

The last command plays the main scene for 60 frames. The first build waits for `purr` to download.

If Godot on Windows (seen with 4.5 and 4.7) exits with `0xC0000005` (sometimes reported as 139) on import, build or
test, check for scripts that reference each other's types. Godot can crash while unloading scripts
even when the build log shows only the banner or the import log ends with a completed step.
For example, a climber may export
a `Bell` while the bell declares `func ring(by: Climber)` or loops with `for c: Climber in climbers`.
These references can form a cycle even if only one script exports a field. Loading such scripts can
crash Godot at exit even without an addon. Break the cycle where one node only needs to tell the other something. For example, keep
the game's reference to a paddle and have the paddle emit a match signal for pause or restart. The game handles
the signal with `#@on(...)`.

Check spawn casts and queries together. If `Arena` uses `player_scene.instantiate() as Player` and
`Player` calls `Simulated.find_all(Arena)` to update a counter, each script holds the other.
Move the counter to a [separate scoreboard](spawning.md#removing-it-when-they-leave) and query
`Scoreboard` from `Player`. This keeps the update in the same handler. Verify both a fresh import
and the first build in separate processes.

Also check for a script passing its own class as a value, such as `Simulated.find_all(Climber)` inside
`Climber`. For a fixed pair, export the partner node and assign it in the scene. When two nodes need
each other's fields, one can reference a base class that declares just the fields it reads, as the
[shooter's](shooter.md) shot names `Target` and not `Player`. If a
spawner already uses `Ball`, put `@before(Ball)` on its tick instead of adding `@after(Spawner)`
to the ball's tick.

This can happen even on the first import with the extension already listed. For example,
`Visibility.set_component(self, Seat, Audience.only(owner_id))` inside `Seat` passes the script its own
class. Move the spawned handler to a separate `SimulatedSystem` as in [the spy example](visibility.md#one-part-of-an-object).
Keep the call on the spawn event so it runs for every new seat. Check the process exit code as well
as the assertions. A later successful import can miss the same fault.
:::

:::godot-csharp
Use the .NET edition of Godot. Run from the project directory in a shell with `&&` (including PowerShell 7).
Build the assembly first. Otherwise a fresh import can report that a C# autoload is not compiling.

```
dotnet build -warnaserror &&
godot --headless --path . --import &&
godot --headless --path . --script res://tests/build_game.gd &&
godot --headless --path . --script res://tests/drive.gd
```

On Windows, Godot 4.7.2 .NET can hang after recompiling with `--build-solutions --quit` or report only
`An EditorPlugin build callback failed`. Run the separate commands above even after a timeout. The assembly can
be newer than the simulation. `dotnet build -warnaserror` shows C# compiler diagnostics and fails on warnings.
For example, CS0108 for a method hiding `Node3D.Show()` can pass `build_game.gd` but fail that .NET step.
If you have several projects, specify the game's `.csproj`. Then a fresh Godot process loads that assembly to
inspect scenes and print simulation diagnostics. The first simulation build waits for `purr` and `purr-cs` to download.
:::

:::godot godot-csharp
Give each process a time limit in CI. Capture both output streams and fail on script errors even if Godot
returns zero. A `--quit-after` limit can end a broken script with exit code 0. For the test below, require
a line containing exactly `ARENA PASS` and reject `SCRIPT ERROR:`, `ERROR:` or `WARNING:` anywhere in the
log. Stop on a timeout, crash or nonzero exit even if the success line appeared.

**Repeat the whole chain after editing simulation code, scenes or resources.** Running a test with
`--script` skips Play's build. With the default debug build, Cheetah stops the test with exit code 1 if it
detects a stale simulation. The error names the changed input or a missing build record. Rebuild once after
upgrading from a version without that record. You can edit a plain GDScript test and rerun it on its own.

### A test

The [shooter's](shooter.md) player should walk right when D is held. Adapt the script path and
input binding if your game uses different ones.
:::

:::godot
```gdscript
# tests/test_arena.gd
extends SceneTree

var failed := false


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()                 # A match of this process's own: the start flags don't start one for a test
	_run.call_deferred()


func _run() -> void:
	# The main scene and the match: both are there once the match has ticked
	var startup_deadline := Time.get_ticks_msec() + 30000
	while current_scene == null or Match.tick < 1:
		if Time.get_ticks_msec() >= startup_deadline:
			printerr("Timed out waiting for the main scene and the first match tick")
			quit(1)
			return
		await process_frame
	var purr := root.get_node("Purr")
	purr.set_time_travel(10.0)      # pause() is time travel's: keep the last ten seconds first

	# The match makes the host's player as it starts: wait for it
	# Resolve the script after autoloads are ready, even if it uses an Events singleton.
	var player_script := load("res://player.gd")
	var me: Node3D = null
	var deadline := Time.get_ticks_msec() + 10000
	while me == null and Time.get_ticks_msec() < deadline:
		await process_frame
		for p: Node3D in Simulated.find_all(player_script):
			if p.get("is_owner"):
				me = p
	if me == null:
		_check(false, "a player was made for the host")
		quit(1)
		return

	var from := me.position.x
	_key(KEY_D, true)
	await _ticks(60)                # a second of ticks
	_key(KEY_D, false)
	_check(me.position.x > from + 2.0, "D moves the player right")

	purr.pause()
	await process_frame
	var paused_at := Match.tick
	await _ticks(10, 1.0)
	_check(Match.tick == paused_at, "a paused match doesn't tick")
	purr.resume()
	if not failed:
		print("ARENA PASS")
	quit(1 if failed else 0)


# Waits until `count` more ticks have run, or `limit` seconds have passed
func _ticks(count: int, limit := 10.0) -> void:
	var until := Match.tick + count
	var deadline := Time.get_ticks_msec() + int(limit * 1000.0)
	while Match.tick < until and Time.get_ticks_msec() < deadline:
		await process_frame


func _key(key: Key, pressed: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.keycode = key
	event.pressed = pressed
	Input.parse_input_event(event)


func _check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	failed = failed or not ok
```
:::

:::godot-csharp
```gdscript
# tests/drive.gd
extends SceneTree

var failed := false


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()                 # A match of this process's own: the start flags don't start one for a test
	_run.call_deferred()


func _run() -> void:
	# The main scene and the match: both are there once the match has ticked, the host's player soon after
	var deadline := Time.get_ticks_msec() + 10000
	while _players().is_empty() and Time.get_ticks_msec() < deadline:
		await process_frame
	if _players().is_empty():
		_check(false, "a player was made for the host")
		quit(1)
		return

	var me: Node3D = _players()[0]
	var from := me.position.x
	_key(KEY_D, true)               # held across ticks, as a player holds it
	await _ticks(60)                # a second of ticks
	_key(KEY_D, false)
	_check(me.position.x > from + 2.0, "D moves the player right")
	_check(me.get("Health") == 3, "nobody hit the player")    # a C# field, by its name
	if not failed:
		print("ARENA PASS")
	quit(1 if failed else 0)


# The shooter's players: the nodes whose script is Player.cs
func _players() -> Array:
	if current_scene == null or Match.tick < 1:
		return []
	return current_scene.find_children("*", "RigidBody3D", true, false).filter(
		func(n: Node) -> bool: return n.get_script() != null and n.get_script().resource_path.ends_with("Player.cs"))


# Waits until `count` more ticks have run, or `limit` seconds have passed
func _ticks(count: int, limit := 10.0) -> void:
	var until := Match.tick + count
	var deadline := Time.get_ticks_msec() + int(limit * 1000.0)
	while Match.tick < until and Time.get_ticks_msec() < deadline:
		await process_frame


func _key(key: Key, pressed: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.keycode = key
	event.pressed = pressed
	Input.parse_input_event(event)


func _check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	failed = failed or not ok
```
:::

:::godot godot-csharp
- **Open the main scene with `change_scene_to_file`**, and run the test from `_run.call_deferred()`: `Purr` isn't
  ready inside `_initialize()`. The match takes its nodes from the current scene. A scene you add with
  `root.add_child(...)` isn't the current scene, so the match runs without its nodes, and nobody's player is made.
- **Reach `Purr` with `root.get_node("Purr")`.** Godot reads a `--script` file before it adds the autoloads, so the name
  `Purr` isn't known there. `Match`, `Session` and `Simulated` are classes and work as they are.
- **Wait for ticks, not frames**, as frames come much faster without a window. Give every wait a time limit, so a test
  that goes wrong ends instead of hanging.
- **Count game messages once.** A simulated print can appear on both native stderr and Godot stdout.
  In a headless test, connect to `root.get_node("Purr").logged` and count each `(kind, text)` with
  `kind == PurrRunner.Log.GAME`. Two events can print identical text, so keep both signal calls.
- **Press keys** with an `InputEventKey` that has `physical_keycode`, `keycode` and `pressed` set, given to
  `Input.parse_input_event(event)`. It reaches the match and Godot's `Input` alike, so an action bound in the Input Map
  reads it too, as the input of this machine's player. `Input.action_press("jump")` holds an action with no key. Release
  what you press.
  With buffered input, `Input.is_physical_key_pressed(key)` can still return the old state in the
  frame that calls `Input.parse_input_event(event)`. Wait until you observe the press before
  scheduling its release, and give the test a timeout if the key never changes.
  When testing a hold, log the physical key state and the axis you submit each frame. In the match,
  count ticks with a nonzero axis. A press queued at tick 87 may first move the player at tick 88.
  If tick 107 is the first idle tick, that gives 19 movement ticks. Compare the host and guest
  over the same confirmed ticks. For an exact 20-tick movement test, start a counter on the first
  press in the match and drive movement from that counter. Test keyboard delivery separately.
  To check six taps, count six press edges in the match. Log the tick of each press and release.
  One frame can advance several ticks, so a held action with auto-repeat may move twice before
  your test releases it. For navigation, wait for the cell you want rather than counting key calls.
- **What the match did** is read as a HUD reads it: the simulated nodes' fields and positions, as this frame shows
  them. A guest can show a tiny change in position even while the simulated body is still.
  Even in solo play, a `Vector3` field you set alongside a finished flag can still show an
  intermediate value when the flag first becomes true. For a checkpoint test, compare the
  positions in simulation or record integer millimetres there and read those fields from the test.
  For a display check, choose a tolerance in the scene's units and wait for the position to stay
  within it for several frames, with a timeout. After a correction, a guest can still be easing
  toward the target 20 ticks later.
  To test an exact hold, store the first paused position in the simulation. On each later paused
  tick, increment a counter if the position differs. Check that the counter stays zero and that
  the match actually ran the expected number of paused ticks.
- **Allow time for input and blending.** Releasing a key at a displayed angle can overshoot it by several
  ticks. Test a range. To check a pendulum has settled, require both a small angle and a low speed over
  several consecutive ticks. A single slow sample can be the top of a swing.

### Run a solo test faster

By default 3,000 ticks at 60 ticks per second take about 50 seconds. For a solo test, add
`--fixed-fps 120` before `--script`. Godot supplies 1/120 second per frame and runs the frames as fast
as it can. At 60 ticks per second the match still takes two frames per tick. Keep normal timing for
network tests, where other processes and timeouts use real time.

Measure elapsed time with `Time.get_ticks_usec()` before and after the part you want to time. Divide
the difference by 1,000,000 for seconds. This includes Godot's frame work and any waiting. For the cost
of individual simulation ticks, use the debugger's **Cheetah** tab.
:::

:::godot
- **Load your own autoload's scripts with `load(...)`**, for the same reason as `Purr`: the autoload isn't there yet
  when Godot reads the test's own file. This includes indirect dependencies. If `ArenaManager` uses an
  autoload through another class, a type annotation, `as ArenaManager` or `preload` can pull it in too soon.
  Load the scene inside the deferred function and use a base type there.

```gdscript
extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	var arena: Node = load("res://main.tscn").instantiate()
	root.add_child(arena)
	var manager: Node = arena.get_node("ArenaManager")
	print(manager.get("score"))
	quit()
```
:::

:::godot-csharp
- **`Match.tick`** is GDScript's name of C#'s `Match.Tick`.
- **A `[Command]` is sent from C#**: a GDScript `call` runs the method's body on this machine alone. Give the scene a
  plain C# node for the test to call, whose method calls the command.

### Drive a C# game from GDScript

Once the match starts, get `var purr := root.get_node("Purr") as PurrRunner` in the `SceneTree` test.
The C# examples later on this page call C#'s `Session`. In GDScript, use these equivalents.

| C# game | GDScript test |
|---|---|
| `Session.SetDesyncCheck(true)` | `purr.set_desync_check(true)` |
| `Session.SaveCheckpoint()` | `purr.save_checkpoint()` returns an empty byte array on failure |
| `Session.LoadCheckpoint(bytes)` | `purr.load_checkpoint(bytes)` returns a boolean |
| `Session.SetTimeTravel(60f)` | `Session.set_time_travel(60.0)` |
| `Session.Pause()`, `Session.Resume()` | `Session.pause()`, `Session.resume()` |
| `Session.Recording()`, `Session.Replay(bytes)` | `Session.recording()`, `Session.replay(bytes)` |
| `Session.ShowTick(tick)`, `Session.EndReplay()` | `Session.show_tick(tick)`, `Session.end_replay()` |
| `Session.Travel().Checked` | `Session.travel().checked` |

GDScript's `Session` has no desync or checkpoint methods. Call the runner directly for those.

Use `player.get("IsOwner")` to check local ownership. Godot cannot pass the C# `PlayerID` struct to
GDScript, so `player.get("OwnerId")` returns `null` even for an owned player. For the owner's number,
use the [C# helper in the scripts guide](scripts.md). `purr.status.player` identifies this machine's
player, which can differ from the owner.
:::

:::godot godot-csharp
### Two machines

Two Godots on one machine play one match over Godot's own UDP (`godot_network` on `Purr`), bound to `127.0.0.1` so
nothing leaves the machine. The host opens the match and starts the second one, each a script of its own:
:::

:::godot
```gdscript
# tests/host.gd
extends SceneTree

const PORT := 47123


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	_run.call_deferred()


func _run() -> void:
	var purr := root.get_node("Purr")
	purr.bind_address = "127.0.0.1"
	purr.godot_network = true
	if not Session.open(PORT):      # Starts a match and opens it
		quit(1)
		return
	var open_deadline := Time.get_ticks_msec() + 30000
	while not purr.status.get("open", false):
		if Time.get_ticks_msec() >= open_deadline:
			printerr("Host did not open: ", purr.status)
			quit(1)
			return
		await process_frame
	var client := OS.create_process(OS.get_executable_path(), ["--headless", "--path",
		ProjectSettings.globalize_path("res://"), "--script", "res://tests/client.gd"])
	var deadline := Time.get_ticks_msec() + 60000
	if client <= 0:
		quit(1)
		return
	var player_script := load("res://player.gd")
	var saw_both := false
	while OS.is_process_running(client) and Time.get_ticks_msec() < deadline:
		saw_both = saw_both or Simulated.find_all(player_script).size() == 2
		await process_frame
	if OS.is_process_running(client):
		OS.kill(client)
		quit(1)
		return
	var result := OS.get_process_exit_code(client)
	print("host saw both players: %s, client exit: %d" % [saw_both, result])
	quit(0 if saw_both and result == 0 else 1)
```

```gdscript
# tests/client.gd
extends SceneTree

const PORT := 47123


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	_run.call_deferred()


func _run() -> void:
	var purr := root.get_node("Purr")
	purr.bind_address = "127.0.0.1"
	purr.godot_network = true
	if not Session.join("127.0.0.1:%d" % PORT):
		quit(1)
		return
	var player_script := load("res://player.gd")
	var deadline := Time.get_ticks_msec() + 30000
	while Time.get_ticks_msec() < deadline:
		await process_frame
		if purr.status.get("state", 0) != 2 or purr.status.get("server", true):
			continue
		var players = Simulated.find_all(player_script)
		if players.size() != 2:
			continue
		for p: Node in players:
			if p.get("is_owner"):
				print("client joined as ", p.get("owner_id"))
				quit(0)
				return
	printerr("client didn't join: ", purr.status)
	quit(1)
```

```
godot --headless --path . --script res://tests/host.gd
```
:::

:::godot-csharp
For the [first game](getting-started.md), save this as `tests/host.gd`. The second process runs the
same script with a guest argument. Both check for two live movers. From a GDScript test,
`Simulated.find_all` accepts a C# script and includes live nodes kept across scene changes.
For your own game change the script path and expected count, and check its scores or positions too.

```gdscript
extends SceneTree

const PORT := 45871
var mover_script: Script

func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	_run.call_deferred()

func _run() -> void:
	mover_script = load("res://Mover.cs")
	var deadline := 0
	var purr := root.get_node("Purr") as PurrRunner
	purr.bind_address = "127.0.0.1"
	purr.godot_network = true
	if OS.get_cmdline_user_args().has("guest"):
		if not Session.join("127.0.0.1:%d" % PORT):
			quit(1)
			return
		deadline = Time.get_ticks_msec() + 30000
		while Time.get_ticks_msec() < deadline:
			await process_frame
			if purr.status.get("state") == 2 and not purr.status.get("server", true) and _two_movers():
				print("guest sees both movers")
				quit(0)
				return
		printerr("Guest timed out: ", purr.status)
		quit(1)
		return

	if not Session.open(PORT):      # Starts a match and opens it
		quit(1)
		return
	var open_deadline := Time.get_ticks_msec() + 30000
	while not purr.status.get("open", false):
		if Time.get_ticks_msec() >= open_deadline:
			printerr("Host did not open: ", purr.status)
			quit(1)
			return
		await process_frame
	var guest := OS.create_process(OS.get_executable_path(), ["--headless", "--path",
		ProjectSettings.globalize_path("res://"), "--script", "res://tests/host.gd", "--", "guest"])
	if guest <= 0:
		printerr("Could not start the guest")
		quit(1)
		return
	deadline = Time.get_ticks_msec() + 70000
	var seen := false
	while OS.is_process_running(guest) and Time.get_ticks_msec() < deadline:
		await process_frame
		seen = seen or _two_movers()
	if OS.is_process_running(guest):
		OS.kill(guest)
		printerr("Guest exceeded its deadline")
		quit(1)
		return
	var result := OS.get_process_exit_code(guest)
	print("Host saw both movers: ", seen, ", guest exit: ", result)
	quit(0 if seen and result == 0 else 1)

func _two_movers() -> bool:
	return Simulated.find_all(mover_script).size() == 2
```

```
godot --headless --path . --script res://tests/host.gd
```

For a detailed guest report, write a file under `user://` and read it on the host after the guest exits
successfully. Use a fresh filename per run. Godot parses JSON numbers as floats, so convert small counters
with `int(...)` and keep hashes and 64-bit IDs as strings from the start.
:::

:::godot godot-csharp
- **`bind_address`** is the address Godot's network listens on: `"*"`, every address of the machine (the default), or
  `"127.0.0.1"`, this machine alone. On one machine set it on both, before `Session.open` and `Session.join`.
- Check `purr.status.state == 2` and `not purr.status.server` before selecting the guest's owned player.
  In games with spare player nodes, count assigned owners. Capture the disconnect reason when it arrives.
- For a headless HUD test, set `root.size = Vector2i(1280, 720)` in your `SceneTree` script and wait for
  the controls to lay out before calling `root.push_input(event)`. Check the target's `get_global_rect()`.
  The default headless window can be only 64 by 64 pixels.
- A float read from a node can still be blending when a collision count changes. For an exact impact
  check, record the result in simulation as an integer in the units the test needs, such as rounded
  pixels per second. Assert that value after the collision. See [views](views.md) for interpolation.
- Give the guest its own log with `--log-file` when launching it from the host.
- On two computers, leave `bind_address` as it is and join the host's address on the network:
  `Session.join("192.168.1.20:47123")`.
- **Over PurrNet's relay** instead, the host's `Session.open()` gives `Session.room` a moment later, and the joiner
  `Session.join(room)` with it: pass the room on the joiner's command line, after `--`, and read it with
  `OS.get_cmdline_user_args()`.

### Launch each peer from a test runner

If a wrapper must start both processes, keep the setup and join code above. Remove the host's
`OS.create_process` call and child monitoring. Replace the guest's early success exit with a gameplay check.

1. Once `purr.status.get("open", false)` is true, call `print("HOST_READY")` once. Keep advancing frames
   until the guest joins. Fail with `quit(1)` if the deadline expires.
2. Have the runner stream the host's output. Start the guest when a complete `HOST_READY` line arrives.
   Give each process a separate log and a timeout that covers startup and play.
3. Check a change only the guest can cause. For example, have the guest push a switch and wait for both
   peers to see the door open. Have the host reset the puzzle and wait for the guest to acknowledge
   the reset in the match before closing the host. Print the switch count and door state on each peer.
4. Require both exits to be zero, both logs to contain the expected results, and neither log to contain
   a script error. Compare the values at each milestone. The peers may observe them on different frames.

:::
:::godot
Run the host first, then the client on readiness.

```
godot --headless --path . --script res://tests/host.gd
godot --headless --path . --script res://tests/client.gd
```
:::
:::godot-csharp
Run the same script twice, passing `guest` to the second process on readiness.

```
godot --headless --path . --script res://tests/host.gd
godot --headless --path . --script res://tests/host.gd -- guest
```
:::
:::godot godot-csharp
### Read the network counters

In a `--script` test, get `var purr := root.get_node("Purr") as PurrRunner` and read `purr.status` each
frame once the match starts. The dictionary describes this machine. A rise in `again_ticks` is normal
when predicting other players' moves. Investigate a rise in `resyncs` in a full-world match.

| `Purr.status` keys | Meaning |
|---|---|
| `state`, `player` | 0 offline, 1 connecting, 2 playing. Player numbers start at 1, with 0 for no player. |
| `join_progress` | How far this machine is on its way into the match, 0 to 1: 1 once it's in. |
| `server`, `open`, `room` | Whether this machine hosts, whether others can join it, and the room code or address (empty if unavailable). Solo play counts as hosting. |
| `region` | Where the match's Consensus room is, like `france`. Empty in any other match. |
| `match` | Which match this machine is in, or was in last: another number once one is started, joined or taken over. |
| `verified_tick`, `predicted_tick` | Ticks confirmed by the server and ticks simulated here including prediction. Subtract the first from the second to get the current lead. |
| `delay_ticks`, `ping_ms` | Delay applied to local input in ticks and round-trip time to the server in milliseconds. |
| `again_ticks` | Total predicted ticks rerun this match after a wrong prediction. A single correction can rerun several ticks. |
| `resyncs` | Full worlds resent after a confirmed tick disagreed with the server. With hidden state this stays zero even if a fault exists. |
| `world_resends` | Other world resends, for example after falling behind or a build change. Includes all resends with hidden state. |
| `repairs` | Updates to the player's visible state accepted in place of a whole world or frame. Hidden information can make these necessary. |
| `sent_bytes`, `received_bytes` | Cumulative network traffic. Subtract two samples to measure an interval. |
| `sent_rate`, `received_rate`, `again_rate` | Bytes sent, bytes received and predicted ticks rerun, each per second. |
| `disconnects`, `reason`, `message` | Count of disconnect events, reason code (`Session.Reason`) and optional explanation. A denied open can leave solo play running. Catch each event with `Session.disconnected`. |
| `quit` | The game requested an exit. |

In a debug build, the editor's **Debugger > Monitors** has the ping, both traffic rates, resyncs and repairs under **Purr**.

### Measure frame time during a join

In a GDScript `SceneTree` test, call `process_frame.connect(sample_frame)` once before opening or joining.
The first signal sets the baseline. Keep the sampler connected through any helpers that wait for a tick.

```gdscript
var previous_us := -1
var longest_us := 0
var samples := 0

func sample_frame() -> void:
	var now := Time.get_ticks_usec()
	if previous_us >= 0:
		longest_us = maxi(longest_us, now - previous_us)
		samples += 1
	previous_us = now
```

Record `samples` and `longest_us` on each peer after the join. At 60 ticks per second, a helper that
waits 60 ticks can take a second across many frames. Timing only the calls around that helper counts
the whole wait as one frame. Check that the sample count advances during the wait. In a separate
headless run, insert `OS.delay_msec(1000)` on the main thread and wait for the next frame to confirm
the sampler catches the pause. Measure connection time separately from the join request to `state == 2`.

### Compare the same tick on both machines

Once connected, call `root.get_node("Purr").set_time_travel(10.0)` on each machine. Have the host send a future
history tick (for example `int(root.get_node("Purr").status.verified_tick) + 240`) to the client through a
fresh test file or a test message. After distinct
inputs, wait with a timeout until both have verified that tick and it is still in both histories. Run this
function on each side with the same number.

```gdscript
func report_tick(agreed: int) -> void:
	var purr := root.get_node("Purr") as PurrRunner
	var deadline := Time.get_ticks_msec() + 10000
	while int(purr.status.get("verified_tick", -1)) < agreed and Time.get_ticks_msec() < deadline:
		await process_frame
	if int(purr.status.get("verified_tick", -1)) < agreed:
		printerr("Tick was never verified: ", agreed)
		quit(1)
		return
	if not purr.pause():
		printerr(purr.travel().why)
		quit(1)
		return
	await process_frame
	if not purr.show_tick(agreed) or purr.travel().shown != agreed:
		printerr("Could not show tick ", agreed)
		quit(1)
		return
	print("tick ", agreed, " hash ", purr.travel().hash)
	purr.resume()
```

Capture stdout and stderr from both processes. Fail on either nonzero exit, timeout, missing report or mismatched
tick or hash when both machines simulate the full world. A matching hash checks only that snapshot.
After a checkpoint load, history and `verified_tick` restart at zero while `Match.tick` continues from
the saved game. Use `travel().shown` to check the history tick. If you also compare node fields, wait
with a deadline for the expected game state while paused, then read the fields before resuming.
The presentation can take several frames to catch up.

:::

:::web
A web game's match runs in its page. A test plays the game the way a player does: the built page in a real browser,
with no window, real key presses, and the match read back on the page through the `Simulation` that `Simulation.load`
returned, as the page's HUD reads it. There is no separate simulator to drive from Node: the page's own loop calls
`sim.frame()`, the match ticks by the clock, and a test waits for the state it expects.

The examples use the starter's (`npm create purr`) `Runner`, one per player, moved with WASD, and
[Playwright](https://playwright.dev); any tool that drives Chrome headless works the same way.

## 1. Let the test read the match

Add a few lines to the page: the URL says what this page does, and `window.check()` gives the test plain values.

```ts web file=main.ts
import * as THREE from "three";
import { Session } from "@purrnet/cheetah";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Runner } from "./runner.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(50, canvas.clientWidth / canvas.clientHeight, 0.1, 100);

// Test hooks: ?desync checks every tick, ?host opens a room, ?join=CODE joins one, ?relay=ws://... meets on that relay
const params = new URLSearchParams(location.search);
const relay = params.get("relay");
export const sim = await Simulation.load(game, {
    scene,
    canvas,
    start: true,                       // a match of this page's own, unless ?join joins one
    desyncCheck: params.has("desync"),
    timeTravel: { keepSeconds: 10 },   // the last ten seconds kept for time travel, from the first tick
    ...(relay ? { relay, hosting: "player-hosted" } : {}),
});
// Simulation.load handles ?host and ?join=CODE. Only a custom invite needs a manual join.
const invite = params.get("invite");
if (invite && !params.has("join") && !params.has("host")) Session.join(invite);

// What a test reads: plain values, as of the last frame
let frames = 0;
Object.assign(window, {
    // Test build only. A test can inspect an agreed past tick while frames keep running.
    sim,
    check: () => ({
        frames,
        status: sim.status,
        runners: sim.entities(Runner).map((r) => ({ x: r.position.x, z: r.position.z, mine: r.isOwner })),
        joined: Runner.joined,
    }),
});

renderer.setAnimationLoop(() => {
    sim.frame();
    frames++;
    renderer.render(scene, camera);
});
```

```ts web support file=runner.ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Runner extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        Runner.spawn({ position: new Vec3(Runner.joined * 2, 0, 0), owner: e.player });
        Runner.joined += 1;
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const runner of Runner.findAll()) {
            if (runner.owner === e.player) runner.destroy();
        }
    }
}
```

```ts web support file=game/game.ts
import type { Game } from "@purrnet/cheetah";

export declare const game: Game;
```

- `sim.entities(Runner)` gives each runner's fields, `position`, `owner` and `isOwner`, as of the last frame.
- A class's `static` fields are read through the class: `Runner.joined`.
- `sim.status` says whether this machine is in a match (`state`), which player it is (`player`, from 1), whether it is
  the host (`server`) and the room's code (`room`). Check `state` first. A connected player can
  have `reason === "left"`. Use `Session.onDisconnected` to catch a departure or a refused open,
  which can leave the host playing solo.
- `desyncCheck: true` runs every tick twice and reports a field that comes out differently as an error in the console.
  A test that fails on console errors (below) then fails on code that isn't the same on every machine.

## 2. Build and serve it

```bash
npm install -D playwright
npx playwright install chromium
```

The test starts Vite's dev server itself, the one `npm run dev` runs, which builds the game. A new project's rooms open
on that server's pages. On a built page (`npm run build`, then `vite preview`) they need a
[linked project](link-project.md) or [a relay of your own](#two-machines).

If a test calls an `@dev` command, use a debug simulation on every peer. `vite build --mode test`
sets Vite's environment, but Cheetah still defaults to a distribution build. The call can pass
TypeScript checks and then fail with “is not a function” in the browser. In the test configuration,
set `mode: "debug"` in the existing `purr({ ... })` options. Keep the normal build separate.
See [developer commands](dev.md#which-builds-have-the-console).

## 3. Drive it with real keys

`tests/play.mjs`: two machines in one room, the guest holds D, and the host sees its runner move.

```js
// node tests/play.mjs: two machines, a real key, the match checked on both
import { chromium } from "playwright";
import { createServer } from "vite";

const server = await createServer({ server: { host: "127.0.0.1", port: 4173, strictPort: true } });
await server.listen();
const url = "http://127.0.0.1:4173/";
const launch = () => chromium.launch({ args: ["--mute-audio", "--enable-unsafe-swiftshader"] });
const errors = [];

async function open(browser, query) {
    const page = await browser.newPage();
    page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
    page.on("pageerror", (e) => errors.push(String(e)));
    await page.goto(url + query);
    await page.waitForFunction(() => typeof window.check === "function");
    return page;
}
const read = (page) => page.evaluate(() => window.check());

// One browser per machine: a tab in the background stops its frames, and with them its input
const one = await launch(), two = await launch();
try {
    const host = await open(one, "?host&desync");
    await host.waitForFunction(() => window.check().status.room !== "", null, { timeout: 30000 });
    const code = (await read(host)).status.room;
    const guest = await open(two, `?join=${code}&desync`);
    await guest.waitForFunction(() => window.check().status.state === "connected" && !window.check().status.server, null, { timeout: 30000 });
    for (const page of [host, guest]) {
        await page.waitForFunction(() => window.check().runners.length === 2 && window.check().runners.some((r) => r.mine));
    }

    // The guest holds D for half a second: its runner goes right on both machines
    const start = (await read(guest)).runners.find((r) => r.mine).x;
    await guest.keyboard.down("KeyD");
    await guest.waitForTimeout(500);
    await guest.keyboard.up("KeyD");
    await host.waitForFunction((x) => window.check().runners.some((r) => !r.mine && r.x > x + 1), start);

    if (errors.length) throw new Error(`the pages logged errors:\n${errors.join("\n")}`);
    console.log("ok: two machines, one room, the guest's move seen by the host");
} finally {
    await one.close();
    await two.close();
    await server.close();
}
```

- **Keys** are named as `KeyboardEvent.code` names them (`KeyW`, `ArrowLeft`, `Space`, `ShiftLeft`), which is how
  the game's `devices.keyboard` reads them. A key held across frames moves for as long as it's held; a press and
  release between two frames (`page.keyboard.press("Space")`) still gives the next local sample a `down`.
  On a guest, that sample can reach the server after its tick. The press then counts a few ticks later.
  Check the result on the host as well as the guest. For a discrete request such as loading cargo, use
  an [owner-only command](commands.md) and check the boat is still at the dock when the command runs.
- **The mouse**: `page.mouse.move(x, y)`, `page.mouse.down()`, `page.mouse.up()`, in the page's pixels. The game
  reads `devices.mouse.position` on the canvas, from its bottom left.
- **Wait for state, not for time.** Ticks run by the clock, so a slow machine runs fewer frames in a second:
  `page.waitForFunction(...)` until the value is there, with a time limit, rather than a fixed sleep and a check.
- **One page alone** is a match of one player (no `?host`): enough for most of a game's rules.

## Two machines

- **One browser per machine.** Launch the browser once per machine, as above. Two tabs of one browser are two
  machines only while both are in front: a tab in the background stops `requestAnimationFrame`, so its `sim.frame()`,
  its ticks and its input stop with it.
- **The relay.** Rooms go through PurrLay, PurrNet's relay. Without a `projectKey` in `Simulation.load`, rooms
  work on the dev server's pages and a [temporary link](share-link.md) only, and the test needs the internet. A test with no internet, or of a built page with
  no project, runs a relay of its own, where matches are Player Hosted: start `npx purr-relay` (it comes with `@purrnet/vite`, and prints its address first, like
  `ws://192.168.1.20:5280`), and give both pages that address, `?host&relay=ws://...` and `?join=CODE&relay=ws://...`
  with the hooks above. With `PURR_HIDDEN=1` it listens on this machine alone and prints `ws://127.0.0.1:5280`;
  `PORT=0` gives it any free port. It only introduces players, who then connect straight to each other and can see each
  other's IP address.
- **Keep the local relay out of the game.** `relay` and `hosting: "player-hosted"` are for a test, a LAN or no
  internet. Pass them only when the page's address asks for them, as the hooks above do. Written into the game, they
  keep everyone off PurrLay: players on other networks can't join, and the match ends when its host leaves or freezes.
- **Measure the first WebRTC join separately.** Start measuring host frame intervals before opening
  the room. Keep recording while the guest joins. Some browsers pause the page the first time they
  construct an `RTCPeerConnection`. Cheetah creates and closes a temporary peer when the host
  first opens a WebRTC room. Open the room in the lobby so the pause happens before gameplay,
  even if nobody joins. Compare the first and second joins, then repeat in a fresh browser.
  Guests, offline games and PurrLay rooms skip this warmup.
- **The guest joins with the host's code**: wait until the host's `status.room` isn't empty, then open the guest with
  it. Use either `?join=CODE` or the page's own `?invite=CODE` above. A manual join can run immediately after
  load. A solo page also reports `"connected"`, so check `!status.server` on the guest. The player number can
  arrive before the owned entity. Wait for `runners.some(r => r.mine)` before reading that runner.
- **Simulate a slower connection.** Append `&latency=80&jitter=10&loss=2` to the guest URL, for example
  `?join=CODE&latency=80&jitter=10&loss=2`. Each direction adds 80 ms plus up to 10 ms at random and drops
  2% of packets on average. Start with latency alone and check `sim.status.ping` after several exchanges.
  Expect at least 160 ms of round-trip delay. Compare a confirmed tick on both pages before judging a
  mismatch. A late frame or a smoothed position alone does not tell you how often the match rolled back.
  Web's `sim.status` has no rollback counter. Log predicted and verified events separately to see
  which actions survived correction. Match events by player and action sequence number. A predicted
  milestone can repeat or disappear, so the verified list can be shorter. The difference in counts
  does not measure rollback frequency.
- **Wait for the displayed result.** A discrete finish flag can change while a float or position is still
  interpolating. For a race that stops four runners at 300 m, wait for both conditions on each page.

```js
await page.waitForFunction(() => {
    const { finished, runners } = window.check(); // expose the finish count and each distance in the hook
    return finished === 4 && runners.length === 4 && runners.every(r => Math.abs(r.distance - 300) < 0.001);
});
```

When teleporting a runner, call `this.snap()`. After a checkpoint load the entity list can be empty until the next frame,
so guard early reads with `runners[0]?.x` or wait for the runner again.

### Test a host change mid-turn

Enable [host migration](network.md#when-the-host-leaves) and start a room with just two players.
Suppose player 1 holds the amber seat and player 2 holds jade. The board clears a seat to zero on
`PlayerLeft` and keeps orders already accepted for the turn. Expose both seat numbers, the turn and
the first order in `window.check()` alongside `sim.status.server` and `sim.status.state`.

On turn 4, have amber choose tile 14. Wait for the guest to see that order on a verified tick
before the host leaves. Keep jade's move pending. On the guest, wait for the seat to clear as well
as for the connection to recover. The page can become the server before the game handles `PlayerLeft`.

```js
await guest.waitForFunction(() => {
    const { server, state, amber, jade, turn, first } = window.check();
    return server && state === "connected" && amber === 0 && jade === 2 && turn === 4 && first === 14;
});
```

Now send jade's move and check that turn 5 reflects both orders. If the game lets the remaining
player control the vacant seat, test that permission on turn 5.

### Run a relay for one test

For a project installed with npm, run this helper from the project root. Wrap the room test above in
`await withRelay(async suffix => { ... })` and append `suffix` to **both** queries in `open`, for example
`await open(one, "?host&desync" + suffix)`. Each run gets a free loopback port and stops its own relay
even when an assertion fails.

```js
import { spawn } from "node:child_process";
import { once } from "node:events";
import { createInterface } from "node:readline";

async function withRelay(play) {
    const child = spawn(process.execPath, ["node_modules/@purrnet/vite/bin/purr-relay.mjs"], {
        env: { ...process.env, PURR_HIDDEN: "1", PORT: "0" },
        stdio: ["ignore", "pipe", "inherit"], windowsHide: true
    });
    const lines = createInterface({ input: child.stdout });
    try {
        const [address] = await once(lines, "line", { signal: AbortSignal.timeout(10000) });
        await play("&relay=" + encodeURIComponent(address));
    } finally {
        lines.close();
        child.kill();
    }
}
```

### Join a local dedicated server

Build the page with `npm run build` and the server with `npx purr-server build --release --out server-build` from the same
project. Use the same game settings in both builds. In the relay helper above, use the address from the
first line for both browsers and for the server. Keep the server running through the last assertion.

1. Launch the executable from `server-build` with `--port 7777 --frames 120000`, setting `PURR_HIDDEN=1`
   and `PURR_RELAY` to the relay address in the child process. Choose a free UDP port. Keep room support
   enabled for browsers. For a game without an authenticator, pass `--anonymous` to the executable.
   The `npx purr-server run` wrapper adds it automatically for such games unless you pass `--no-anonymous`.
2. Read stderr until a line starts with `purr: server room`. Take the code before the semicolon.
   Fail on early exit or a startup timeout and include the server log.
3. Request a match once. Give the second browser the allocated room, including the match number.
   For an authenticated game, set up each player's credentials before joining. The server runs
   the authenticator in a separate process. Give it its own configuration there. A password set
   by the page's menu only changes that browser's copy.

```js
// Inside withRelay, with two browsers and serverCode from the server log
const first = await open(one, "?desync&join=" + encodeURIComponent(serverCode + "/0") + suffix);
await first.waitForFunction(() => {
    const { state, server, room } = window.check().status;
    return state === "connected" && !server && /\/[1-9]\d*$/.test(room);
});
const room = (await read(first)).status.room;
const second = await open(two, "?desync&join=" + encodeURIComponent(room) + suffix);
await second.waitForFunction(code => window.check().status.room === code &&
    window.check().runners.some(r => r.mine), room);
```

Check each player's private state from the other browser as soon as it joins and again after the first
command. Stop the server in `finally` and wait for it to exit before releasing the relay.
`--frames` counts passes through the server loop, including idle updates. Each pass requests a 1 ms
wait and can take longer. Use a separate wall-clock deadline for the test. The match tick rate controls
game time independently.

For a clean disconnect test, call `Session.leave()` through the page's controls and keep both pages
running. Wait for the leaving page to go offline and for the remaining player to see the roster change
from `Events.PlayerLeft`. Give each wait a timeout. Then close the first browser and reconnect with the
same credentials. Test abrupt loss separately by closing a browser without calling `Session.leave()`.

### Two players grab the same item

Two pages pressing a button together can send inputs for different ticks. Each page samples on
its own frames, and a guest's input has to reach the host. A host winning repeated races on
loopback doesn't establish a host priority rule. There's no fixed head start to give a guest.

Test the rule and the network separately.

1. In a test match, put both hands in reach of one free parcel. Have one simulated method try
   both grabs in the same tick. Check that the first successful grab sets the holder before
   the second attempt reads it. Try both orders. If the game needs another tie-breaker, gather
   both requests and choose the winner explicitly.
2. In two browsers, hold the grab button on both pages. Have the match announce the winning
   hand and parcel in an [event](events.md). Wait for the same verified result on both pages.
   Check that exactly one hand holds the parcel and the parcel names that hand. Repeat with
   guest latency and with each player pressing first. A predicted grab can be corrected.

### Compare a full-world snapshot

Enable history on both pages with `timeTravel: { keepSeconds: 10 }` in `Simulation.load` and expose
`window.sim` in the test build as above. Wait for the guest to join before choosing a tick. It can't
inspect ticks before its own history starts. If the test times out, print each page's `sim.status`
and `sim.travel` together to distinguish a failed join from missing history.

While live, `sim.travel.last` advances but `sim.travel.hash` can stay `"0000000000000000"`. Two such
values prove nothing. Pause, select the same retained tick, and require a usable hash on each page.

Wait until both pages have heard the same verified milestone, such as a delivery. Then compare a
snapshot **after** it. Pick a tick beyond both pages' current histories and wait for both pages to
record it. A tick from `Match.tick` in the event is a game clock reading. Passing it directly to
`showTick` can select the wrong snapshot, especially after [host migration](network.md#when-the-host-leaves).

```js
async function hashAt(page, tick) {
    try {
        await page.evaluate((t) => {
            const s = window.sim;
            if (t < s.travel.kept || t > s.travel.last || !s.pause() || !s.showTick(t))
                throw new Error(`Cannot inspect tick ${t} (kept ${s.travel.kept}, last ${s.travel.last})`);
        }, tick);
        const result = await page.waitForFunction((t) => {
            const { state, shown, hash } = window.sim.travel;
            return state === "paused" && shown === t && /^[0-9a-f]{16}$/.test(hash)
                && hash !== "0000000000000000" && hash;
        }, tick, { timeout: 5000 });
        return await result.jsonValue();
    } finally {
        // resume() switches the history cursor immediately. The next frame refreshes game fields.
        const frame = await page.evaluate(() => {
            if (!window.sim.travel.paused) return null;
            if (!window.sim.resume()) throw new Error("Cannot resume after inspecting a tick");
            return window.check().frames;
        });
        if (frame !== null)
            await page.waitForFunction(f => window.check().frames > f, frame, { timeout: 5000 });
    }
}

async function compare(host, guest) {
    const ends = await Promise.all([host, guest].map(page => page.evaluate(() => {
        const { state, last } = window.sim.travel;
        if (state !== "live") throw new Error(`Expected live history, got ${state}`);
        return last;
    })));
    const tick = Math.max(...ends) + 1;
    await Promise.all([host, guest].map(page => page.waitForFunction(t => {
        const { state, last } = window.sim.travel;
        return state === "live" && last >= t;
    }, tick, { timeout: 10000 })));
    const [a, b] = await Promise.all([hashAt(host, tick), hashAt(guest, tick)]);
    if (!a || a !== b) throw new Error(`Tick ${tick}: host ${a}, guest ${b}`);
}
```

For games with hidden state, check the shared fields and what each player is allowed to see instead.

### After the host leaves

With `purr({ hostMigration: true })`, the new host starts a fresh history at tick zero from
the last verified world. The world's `Match.tick` and your scores continue. A guest might start
its new history at tick 13, for example. Only compare ticks from the same handover that both
pages retain, between the larger `kept` and the smaller `last`, inclusive. Discard any tick you
picked before the handover. If the event itself matters, compare its verified payload on both
pages. The helper above checks the world slightly later.

In the Playwright script, put the following inside the `try` block after the movement check.
Use the `Runner` leave handler above so both survivors can observe the old host's removal.
Keep frames running. Detecting a closed browser can take several seconds.

```js
const three = await launch();
try {
    const late = await open(three, `?join=${code}&desync`);
    const survivors = [guest, late];
    const roster = (page, count) => page.waitForFunction(n => {
        const { status, runners } = window.check();
        return status.state === "connected" && runners.length === n && runners.some(r => r.mine);
    }, count, { timeout: 30000 });
    await Promise.all([host, ...survivors].map(page => roster(page, 3)));
    await one.close(); // Drop the host. For a graceful leave, call Session.leave() on its page instead.
    await Promise.all(survivors.map(page => roster(page, 2)));
    const roles = await Promise.all(survivors.map(read));
    if (roles.filter(r => r.status.server).length !== 1) throw new Error("Expected one new host");
    const i = roles.findIndex(r => r.status.server);
    await compare(survivors[i], survivors[1 - i]);
} finally {
    await three.close();
}
```

## What a test may run headless

You can test the game, its input, rooms on the relay, Three.js drawing and screenshots (`page.screenshot()`).
If your browser already provides WebGL, omit the software rendering flag in the example. Pass `--mute-audio`
so a test makes no sound. A test never needs a visible window, and on a machine that builds other things it shouldn't
open one.

A way to run the match from Node without a browser isn't built, nor two players on one machine: each machine is one
player.

The calls below are on `sim`, and `Simulation.load` takes two of them as options at the start (`desyncCheck` and
`timeTravel`, above).
:::

:::unreal
A test is one of Unreal's **Automation Tests**: it opens your level, starts Play, presses keys and reads your Actors'
fields. Starting Play builds the match first, as the Play button does.

## A test that plays the level

The test uses the editor, so the game's module needs it in an editor build. In `Source/Arena/Arena.Build.cs`:

```csharp
if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
```

```cpp unreal support file=ArenaPlayer.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "ArenaPlayer.generated.h"

UCLASS()
class AArenaPlayer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Health = 3;

	SIMULATE(WithOwner) void Control()
	{
		if (Input::IsKeyDown(EKeys::D)) AddActorWorldOffset(FVector(0, 600, 0) * Match::DeltaTime());
	}
};
```

```cpp unreal file=ArenaTests.cpp
#include "ArenaPlayer.h"

#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/AutomationTest.h"
#include "PurrMatch.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Tests/AutomationEditorCommon.h"

// This machine's player, null until the match has them
static AArenaPlayer* FindMine()
{
	if (!GEditor->PlayWorld) return nullptr;
	for (TActorIterator<AArenaPlayer> It(GEditor->PlayWorld); It; ++It)
	{
		if (It->IsOwner()) return *It;
	}
	return nullptr;
}

static void SendKey(const FKey& Key, EInputEvent Event)
{
	APlayerController* Player = GEditor->PlayWorld->GetFirstPlayerController();
	Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, Event, 1.0f, false, 0));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArenaMoves, "Arena.HoldingDMovesTheOwner", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FArenaMoves::RunTest(const FString& Parameters)
{
	// Each line below waits its turn, over as many frames as it takes
	const TSharedRef<FVector> From = MakeShared<FVector>();
	AddCommand(new FEditorLoadMap(TEXT("/Game/Arena")));
	AddCommand(new FStartPIECommand(false));
	AddCommand(new FUntilCommand([] { return FindMine() != nullptr; }, [this] { AddError(TEXT("no player came in")); return true; }, 30));
	AddCommand(new FFunctionLatentCommand([this, From]
	{
		if (const AArenaPlayer* Mine = FindMine())
		{
			TestEqual(TEXT("a new player's health"), Mine->Health, 3);
			*From = Mine->GetActorLocation();
			SendKey(EKeys::D, IE_Pressed);
		}
		return true;
	}));
	AddCommand(new FUntilCommand([From] { return FindMine() && FindMine()->GetActorLocation().Y > From->Y + 100; }, [this] { AddError(TEXT("holding D moved nobody")); return true; }, 5));
	AddCommand(new FFunctionLatentCommand([] { SendKey(EKeys::D, IE_Released); return true; }));
	AddCommand(new FEndPlayMapCommand());
	return true;
}

#endif
```

- **The Actors show the match**: read their fields and their places. What a frame shows can be a tick the server hasn't
  confirmed; `IsVerified` events and `UPurrMatch::GetTick()` are the match's own.
- **The match** is the game instance's `UPurrMatch`:
  `GEditor->PlayWorld->GetGameInstance()->GetSubsystem<UPurrMatch>()`. It opens, joins, saves and loads.
- **The project's [start flags](network.md#what-starts-a-match) start the test's match**, as when you press Play. With
  **Hosting Mode** at **Consensus** or **Player Hosted**, that is in this computer's test room, over the internet. To test
  alone, clear them and call `UPurrMatch::Start()` after `FStartPIECommand`.
- **An error in the Output Log fails the test**, Cheetah's among them, and so what the desync check finds does.
- **An action of Enhanced Input** is pressed by its key as above, or by
  `InjectInputForAction` of the player's `UEnhancedInputLocalPlayerSubsystem`.

## Running them

In the editor: **Tools > Session Frontend > Automation**. From a command line, with the project's C++ built:

```
UnrealEditor-Cmd Arena.uproject -ExecCmds="Automation RunTests Arena; Quit" -TestExit="Automation Test Queue Empty" -RenderOffScreen -unattended -nosound -log
```

A test's name begins with what it's asked for: `RunTests Arena` runs each `Arena....`. The log has `Result={Success}` or
`Result={Fail}` for each, and `-ReportExportPath=<folder>` writes them as JSON.

## Two machines

A process runs one match, so two players are two processes of the same project, not two windows of one Play. Press Play
once in the level, which builds its match, then start each as a game:

```
UnrealEditor Arena.uproject /Game/Arena -game -windowed -ResX=960 -ResY=540
```

With the start flags as they are, both are in this computer's test room and show both players. Or one calls
`UPurrMatch::Open(7777)` and the other `ConnectTo("127.0.0.1", 7777)`, from a menu's buttons for example, with no room
between them.
:::

## Find what doesn't agree: the desync check

Two machines that disagree are corrected by the server, which a player sees as a jump. The desync check runs every
tick twice and names the field that came out otherwise. A game whose simulated code is right has none. It costs time,
so turn it on to look for something, or in a test: code that isn't the same on every machine shows up there
before it shows up between two.

```csharp unity fragment
runner.SetDesyncCheck(true); // re-simulates each tick and logs any divergence
```

```gdscript godot fragment
Purr.set_desync_check(true)
```

```csharp godot-csharp fragment
Session.SetDesyncCheck(true);
```

```ts web fragment
sim.setDesyncCheck(true);
```

```cpp unreal fragment
Match->SetDesyncCheck(true); // each tick runs twice, and the Output Log names the field that came out otherwise
```

:::godot godot-csharp
In a native Godot `SceneTree` test, connect once after the runner has started and before sending inputs.
Use the test's final exit code to fail on any runner problem, including a desync.

```gdscript
var problems: Array[String] = []

func watch_match() -> void:
	var purr := root.get_node("Purr") as PurrRunner
	purr.logged.connect(func(kind: int, text: String) -> void:
		if kind == PurrRunner.Log.PROBLEM:
			problems.append(text))
	purr.set_desync_check(true)

func finish_test(assertion_failed: bool) -> void:
	quit(1 if assertion_failed or not problems.is_empty() else 0)
```

Godot also prints an error such as `Purr: Tick 148 gave a different result`, with field differences
when available. The runner reports up to three mismatches per activation. A clean run is silent.
There is no enabled flag or pass count in `Purr.status`. Changing the setting starts a fresh live history,
so enable it before the part you want to record. Rerunning ticks requires a recorded input history.
Sharded matches and guests with hidden state keep snapshots only.
:::

:::unreal
`Match` is the game instance's `UPurrMatch`. **Project Settings > Plugins > PurrNet Cheetah > Desync Check** starts every
match with it. A Shipping game has none.
:::

## Save and restore the match

A checkpoint saves the host's world as bytes. Loading it starts a new session on this machine with that
world and the player who saved it. **Session ticks start at zero.** For example, a timer stored in the
world keeps its saved value, even if the session has only run for two ticks since loading.

```csharp unity fragment
byte[] checkpoint = runner.SaveCheckpoint(out string said); // `said` is a status message even on success; check `checkpoint != null`
// ... advance the match and mutate state ...
bool restored = runner.LoadCheckpoint(checkpoint, out string loadSaid);
```

```gdscript godot fragment
var saved := Purr.save_checkpoint()          # empty on a guest or if saving failed
# ... the match goes on ...
var restored := Purr.load_checkpoint(saved)
```

```csharp godot-csharp fragment
byte[] saved = Session.SaveCheckpoint();     // null on a guest or if saving failed
// ... the match goes on ...
bool restored = Session.LoadCheckpoint(saved);
```

```ts web fragment
const saved = sim.saveCheckpoint();          // null when it can't
// ... the match goes on ...
const restored = saved !== null && sim.loadCheckpoint(saved);
```

```cpp unreal fragment
TArray<uint8> Checkpoint;
FString Said;
bool bSaved = Match->SaveCheckpoint(Checkpoint, Said);      // Said says why where it's false
// ... advance the match and mutate state ...
bool bRestored = Match->LoadCheckpoint(Checkpoint, Said);
```

After a code change, the loader matches fields by name. Check the return value before testing the restored world.

:::godot godot-csharp
Loading rebuilds the scene. A successful call can still show the old frame. During the rebuild,
the tick can read zero and a search can
return no simulated nodes. Discard old references. Wait with a deadline for the new node and a field
you saved, then check that the restored match advances.
:::

For a direct connection, loading on the host ends the old connection. Test that the guest disconnects,
open the restored match again, then reconnect the guest. Compare a saved field on both machines after
the guest joins.

**One boat per player number**

Save with two players and one boat each. Load on the host and check **before reopening**.
Only the saving player is in the new session, but both boats and their owner numbers are
still in the world. The load sends no `PlayerLeft` for the absent guest. Counting boats
cannot tell you who is connected.

A new guest can get the old number, and their join has {{rejoined}} true whoever they are
([Who comes back to a saved match](saved.md#who-comes-back-to-a-saved-match)). If every join spawns a boat, both
peers can now see three boats with owners 1, 2 and 2. For shared boats that anyone in the same slot may
use, check for that slot's boat before spawning. If the guest gets a different number,
the old boat stays in the world until your game retires or reassigns it.

:::godot-csharp
In a dock's simulated join handler, count the join even when the boat already exists.
Here `Joined` counts joins, `Port` selects the starting row and
`BoatScene` is the dock's exported boat scene.

```csharp godot-csharp fragment
[On<Events.PlayerJoined>]
void Join(Events.PlayerJoined e)
{
    var seat = Joined;
    Joined += 1;
    foreach (var existing in FindAll<Boat>())
    {
        if (existing.OwnerId == e.Player) return;
    }

    var boat = BoatScene.Instantiate<Boat>();
    boat.Position = new Vector3(seat * 3f, 0f, Port * 10f);
    boat.Seat = seat;
    boat.GiveOwnership(e.Player);
    AddSibling(boat);
}
```
:::

When number 2 joins again, check on both peers that there are two boats, one per owner,
and that boat 2 kept its saved seat. For private characters or inventory, keep the match
closed until you have removed guest control of saved objects. Verify a stable account ID
before granting control again. A reused player number cannot identify a returning person.

:::unity
- `SaveCheckpoint(out string said)` returns a complete deterministic binary snapshot (`byte[]`, non-null on success) and populates `said` with a status/error sentence; `LoadCheckpoint(bytes, out string said)` returns `true` when restored.
- `LoadCheckpoint` clears the old Time Travel recording. Wait for the next frame before reading
  `runner.status.verifiedTick`. The tick in the load message identifies the save in the previous session.
- In a standalone UDP test, call `Session.Open(port)` again on the host after loading. Once the host
  is open, call `Session.Connect("127.0.0.1", port)` on a guest running on the same machine.
  See [Saving the match to disk](saved.md#saving-the-match-to-disk).
- If your test or editor script imports both `System.IO` and `PurrNet.Cheetah`, spell out `System.IO.File`,
  `System.IO.Path` and `System.IO.Directory` to avoid `CS0104`. You can also alias each name, as in
  `using File = System.IO.File;`.
:::

:::godot godot-csharp
In a GDScript driver, `Match.tick` continues from the saved world. After loading a save from tick
17 and advancing two ticks, `Match.tick` can read 19 while `purr.status.verified_tick` reads 2.
To inspect that tick, call `purr.set_time_travel(10.0)` once the original match is running,
before you save. The setting survives the load, but the history starts over. Check that the
new window from `purr.travel().first` through `purr.travel().last` includes 2 before calling
`purr.show_tick(2)`. Without recording, `last` can stay at zero while the match advances.
Reacquire the scene nodes before comparing their fields.
:::

:::web
After `loadCheckpoint`, read fields at the next `sim.frame()`.
:::

:::unreal
Both are Blueprint nodes of the **Purr Match** subsystem too. After `LoadCheckpoint` the level's Actors show the saved match from
the next frame. To keep it on disk, put the bytes in a `USaveGame` ([Saving a match](saved.md#saving-the-match-to-disk)).
:::

:::unity
## Play at a build's speed

Play compiles your simulated code in pieces, so an edit is quick. Most of it runs as fast as in the finished game, but
some calls between your files are slower. To see how fast the match really is, press the orange button beside Unity's Play button, **Play Optimized**. It fills while the game
compiles, then Play starts, and it keeps moving for as long as you're playing optimized. Press it again to stop.

- Code gains if it often calls methods in other files that are long or change what they're given. The rest runs the
  same in both.
- A change to your code takes several seconds longer to compile, so use Unity's own Play button while you work on the
  game.
- Views and other scripts still run in the editor. Make a build to measure those.

If you can't see the button in Unity 6000.3 or newer, right-click the main toolbar and turn on **Cheetah > Play
Optimized**.
:::

:::godot godot-csharp
## Go on where you stopped

Play starts the match from its start. While you tune one place in the game, turn on **Project Settings > Cheetah >
Debug > Resume Match**: the next Play goes on from where you stopped the last one, with your code as it is now. The game saves
its match once a second, so up to a second of it can be missing.

- It starts from the start once you change a scene or a value set in one, and says so in the editor.
- To start over yourself, choose **Project > Tools > Cheetah: Discard Saved Match**.
- Only a match of this machine's own is kept, not one that others could join: set **Hosting Mode** to **Single Player**
  while you use it.
- If the match starts from a menu, it goes on once you start it there.
:::

:::unreal
## Play at a packaged game's speed

Play compiles your simulated code in pieces, so an edit is quick. Most of it runs as fast as in the finished game, but
some calls between your files are slower. To see how fast the match really is, press the orange button beside Unreal's Play
button, **Play Optimized**. It glows for as long as you're playing optimized. Press it again to stop.

- A change to your code takes several seconds longer to compile, so use Unreal's own Play button while you work on the
  game.
- `VIEW_CALL()` methods and the rest of your C++ and Blueprints still run in the editor. Package the game to measure those.

## Go on where you stopped

Play starts the match from its start. While you tune one place in the game, turn on **Editor Preferences > Plugins >
PurrNet Cheetah > Resume the match in the next Play**: the next Play goes on from where you stopped the last one, with your
code as it is now. It starts from the start once you move or change what's placed in the level, and says so. **Discard Saved
Match**, in the same place, starts the next Play over. Only a match of this machine's own is kept, not one that others could
join: set **Hosting Mode** to **Single Player** while you use it.
:::

## Recording, replaying and going back in time

On the machine that runs the match, the runner can record every tick, show an earlier one again, and replay a
recording while it checks that each tick comes out the same: the world after each replayed tick has the hash it had
when it was played.

To pause gameplay for everyone, use the [match time scale](time-scale.md). Time Travel controls
only this machine. A guest inspecting an earlier tick can fall behind while the host keeps playing.

Compare hashes across machines only for the same verified tick of the same full world. With visibility filtering,
the server holds private state and each player can have a different world. Compare the public fields that should
agree and check separately that private data stays hidden. A zero live hash is insufficient evidence of agreement.
Pause and select a tick kept by both machines before reading the hash.

:::unity
The editor's window for it is **Tools > PurrNet Cheetah > Time Travel**; a test does the same through `PurrRunner`:
:::

:::godot godot-csharp
The debugger's **Time Travel** tab pauses the match, steps it, drags it back and goes on from an earlier tick, and
saves or opens a recording. Its **Cheetah** tab shows where each tick's time goes, at your script's lines. A test does
the same from code:
:::

:::web
A test does it through `sim`:
:::

:::unreal
The editor's window for it is **Tools > Cheetah Time Travel**, while you play: pause, step, drag back, go on from an earlier
tick, and save or open a recording. A test does the same through `UPurrMatch`:
:::

```csharp unity
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class ReplayTests
{
    PurrRunner runner;

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Session.Start();                                    // a match of this machine's own
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator TheMatchReplaysTheSame()
    {
        yield return new WaitForSeconds(2);                  // play something

        Assert.IsTrue(runner.Pause(), runner.travel.why);
        byte[] recording = runner.Recording();               // the match from its start, null with nothing recorded
        uint last = runner.travel.last;
        Assert.IsTrue(runner.ShowTick(last));
        ulong played = runner.travel.hash;                   // the world after the last tick

        Assert.IsTrue(runner.Replay(recording), runner.travel.refused);
        yield return null;
        Assert.IsTrue(runner.ShowTick(last), $"Replay stopped at {runner.travel.checkedTo}, unreadable {runner.travel.unreadable}");
        yield return null;
        Assert.AreEqual(0u, runner.travel.differs, "the first tick that came out otherwise");
        Assert.AreEqual(0u, runner.travel.unreadable, "the first tick this build couldn't replay");
        Assert.AreEqual(runner.travel.last, runner.travel.checkedTo);
        Assert.AreEqual(played, runner.travel.hash);

        runner.EndReplay();                                  // back to the match, paused where it was
        runner.Resume();
    }
}
```

```gdscript godot fragment
Purr.set_time_travel(10.0)                   # once the match runs: keep the last ten seconds, which pausing needs
# ... play something ...
if not Purr.pause():
	get_tree().quit(1)
	return
var recording := Purr.recording()            # the match from its start
var last: int = Purr.travel().last
if not Purr.show_tick(last):
	get_tree().quit(1)
	return
var played: String = Purr.travel().hash      # the world after the last tick

if not Purr.replay(recording):
	get_tree().quit(1)
	return
if not Purr.show_tick(last):
	get_tree().quit(1)
	return
await get_tree().process_frame
var travel := Purr.travel()
assert(travel.other_build == 0 and travel.checked == last)
assert(travel.differs == 0)                  # the first tick that came out otherwise, 0 for none
assert(travel.unreadable == 0)               # the first tick this build couldn't replay, 0 for none
assert(travel.hash == played)

Purr.end_replay()                            # back to the match, paused where it was
Purr.resume()
```

```csharp godot-csharp fragment
Session.SetTimeTravel(10f);                  // once the match runs: keep the last ten seconds, which pausing needs
// ... play something ...
if (!Session.Pause()) throw new System.InvalidOperationException("Session.Pause() failed");
byte[] recording = Session.Recording();      // the match from its start
int last = Session.Travel().Last;
if (!Session.ShowTick(last)) throw new System.InvalidOperationException("Session.ShowTick(last) failed");
string played = Session.Travel().Hash;       // the world after the last tick

if (!Session.Replay(recording)) throw new System.InvalidOperationException("Session.Replay(recording) failed");
if (!Session.ShowTick(last)) throw new System.InvalidOperationException("Session.ShowTick(last) failed");
// ... a frame later ...
var travel = Session.Travel();
if (travel.OtherBuild != 0 || travel.Checked != last || travel.Differs != 0 || travel.Unreadable != 0 || travel.Hash != played)
    throw new System.InvalidOperationException($"Replay differs at or before tick {last}");

Session.EndReplay();                         // back to the match, paused where it was
Session.Resume();
```

```ts web fragment
sim.setTimeTravel(10);                       // keep the last ten seconds (or `timeTravel` in Simulation.load)
// ... play something ...
sim.pause();
const recording = sim.recording()!;          // the match from its start, null with nothing recorded
if (!sim.showTick(sim.travel.last)) throw new Error("Cannot select the last tick");
sim.frame();
const played = sim.travel.hash;              // the world after the last tick
if (played === "0000000000000000") throw new Error("No snapshot hash available");

sim.replay(recording);
sim.showTick(sim.travel.last);               // every tick up to it is made again and checked
sim.frame();
const travel = sim.travel;
// travel.differs: the first tick that came out otherwise, 0 for none
// travel.unreadable: the first tick this build couldn't replay, 0 for none
// travel.hash === played

sim.endReplay();                             // back to the match, paused where it was
sim.resume();
```

```cpp unreal file=ReplayTests.cpp
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "PurrMatch.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Tests/AutomationEditorCommon.h"

static UPurrMatch* FindMatch()
{
	const UWorld* World = GEditor->PlayWorld;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArenaReplays, "Arena.TheMatchReplaysTheSame", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FArenaReplays::RunTest(const FString& Parameters)
{
	const TSharedRef<uint64> Played = MakeShared<uint64>(0);
	// Ends the test's wait with the error it says
	const auto Fail = [this](const TCHAR* Why) { return [this, Why] { AddError(Why); return true; }; };
	AddCommand(new FEditorLoadMap(TEXT("/Game/Arena")));
	AddCommand(new FStartPIECommand(false));
	AddCommand(new FUntilCommand([] { return FindMatch() && FindMatch()->GetTick() > 120; }, Fail(TEXT("no match ran")), 30)); // play something
	AddCommand(new FFunctionLatentCommand([this, Played]
	{
		UPurrMatch* Match = FindMatch();
		if (!Match || !TestTrue(TEXT("the match pauses"), Match->SetPaused(true))) return true;
		Match->ShowTick(Match->GetTravel().Last);
		*Played = Match->GetTravel().Hash;                        // the world after the last tick
		const FString File = FPaths::ProjectSavedDir() / TEXT("test.purrrec");
		FString Why;
		TestTrue(TEXT("it's saved from its start"), Match->SaveRecording(File));
		TestTrue(TEXT("it opens"), Match->Replay(File, Why));     // Why says why it didn't
		Match->ShowTick(Match->GetTravel().Last);
		return true;
	}));
	AddCommand(new FUntilCommand([] { return FindMatch() && FindMatch()->GetTravel().Checked == FindMatch()->GetTravel().Last; }, Fail(TEXT("the replay stopped")), 30));
	AddCommand(new FFunctionLatentCommand([this, Played]
	{
		UPurrMatch* Match = FindMatch();
		if (!Match) return true;
		const FPurrTravel Is = Match->GetTravel();
		TestEqual(TEXT("the first tick that came out otherwise"), Is.Differs, 0);
		TestEqual(TEXT("the first tick this build couldn't replay"), Is.Unreadable, 0);
		TestEqual(TEXT("the last tick's world"), Is.Hash, *Played);
		Match->EndReplay();                                       // back to the match, paused where it was
		Match->SetPaused(false);
		return true;
	}));
	AddCommand(new FEndPlayMapCommand());
	return true;
}

#endif
```

:::unity
What is kept is set on the runner:

- **`timeTravel`**: `PurrTimeTravel.Editor` (what a new runner has), `EditorAndPlayers` (built players too, so a
  tester's recording comes with a bug report) or `Off`.
- **`keepSeconds`** (10): how many seconds of the latest ticks show at once. Earlier ones are made again from the
  recording's start, which takes longer.
- **`KeepTicks()`** applies the two after you change them while the match runs. A match that wasn't recorded is
  recorded from then on.

| Call | What it does |
|---|---|
| `Pause()`, `Resume()` | stops the match at its latest tick, and lets it go on. While a recording shows: stops and plays it |
| `Step()` | one tick on |
| `ShowTick(tick)` | shows the world after `tick` ticks, from `Travel.first` to `Travel.last` |
| `ContinueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `Recording()`, `SaveRecording(path)` | the match's recording as bytes, or written to a `.purrrec` file |
| `Replay(bytes)`, `ReplayFile(path)` | shows a recording from its first tick, paused; the match waits |
| `EndReplay()` | back to the match, paused where it was |

Each but `Recording()` and `EndReplay()` returns `false` when it can't be done. `travel.why` says why the match can't
pause, and `travel.refused` why the last recording wasn't taken.

**Reading a Unity object in a test.** Read the fields you want directly, for example `board.seats`.
Cheetah uses those reads to decide which values to copy to Unity. Reflection alone can return the
starting value even after the match changes it. Cheetah tracks each field separately. A direct read of
`board.seats` lets reflection see its updated value too, but doesn't cause `board.score` to update.
For a privacy test, read the same fields on both runs and include any displayed values derived from the secret.

**Counting events while travelling.** In a live match, network rollback won't repeat a confirmed
event. Playing a recording deliberately delivers events again to both `[On<T>, Local]` and
`[On<T>, Local, Verified]` handlers. If you hear a joint break live and play through it once,
each handler can count two calls for the same break.

`ShowTick` can also deliver events when you revisit a tick. Holding the same tick on screen
doesn't repeat them, and a jump can skip events between the two ticks. Neither `ShowTick` nor
`ContinueFromHere` rewinds `[Local]` fields on a Unity object. For a count that follows the
world you see, increment a simulated field in the simulated event handler and read it in `[View]`.

`runner.travel` (a `PurrTravel`) says where it is, as of the last call or frame:

| Field | What it is |
|---|---|
| `state` | `Off` (nothing is kept), `None` (no match it can pause), `Live`, `Paused` or `Replay` |
| `first`, `last`, `shown` | the first and last tick that show, and the one shown |
| `kept` | the first tick that shows at once |
| `hash` | the hash of the selected snapshot |
| `checkedTo` | replaying: how many ticks were made again and checked |
| `differs` | ...the first tick whose world wasn't the recording's, 0 for none. `expected` and `got` are its two hashes |
| `unreadable` | ...the first tick this build couldn't replay, 0 for none |
| `otherBuild` | the recording is from a build with other simulation code (1) or other data (2, whose ticks aren't checked) |
:::

:::unreal
**Editor Preferences > Plugins > PurrNet Cheetah > Keep Seconds** (10) is how many seconds of the latest ticks show at once; the
window sets it too. Earlier ones are made again from the match's start, which takes longer. A packaged game keeps nothing
until it calls `KeepTicks(Seconds)`, once its match runs.

| Call | What it does |
|---|---|
| `SetPaused(true)`, `SetPaused(false)` | stops the match at its latest tick, and lets it go on. While a recording shows: stops and plays it |
| `StepTick()` | one tick on |
| `ShowTick(Tick)` | shows the world after `Tick` ticks, from `GetTravel().First` to `GetTravel().Last` |
| `ContinueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `SaveRecording(File)` | writes the match's recording to a `.purrrec` file |
| `Replay(File, Why)` | shows a recording from its first tick, paused; the match waits. `Why` says why it can't |
| `EndReplay()` | back to the match, paused where it was |

Each but `EndReplay()` returns `false` when it can't be done. `GetTravel()` says where it is:

| Field | What it is |
|---|---|
| `State` | `Off` (nothing is kept), `None` (no match it can pause: `Why` says why), `Live`, `Paused` or `Replay` |
| `First`, `Last`, `Shown` | the first and last tick that show, and the one shown |
| `Kept` | the first tick that shows at once |
| `Hash` | the hash of the world shown |
| `Checked` | replaying: how many ticks were made again and compared |
| `Differs` | ...the first tick whose world wasn't the recording's, 0 for none. `Expected` and `Got` are its two hashes |
| `Unreadable` | ...the first tick this build couldn't replay, 0 for none |
| `OtherBuild` | the recording is from a build with other simulation code (1) or other data (2, whose ticks aren't checked) |
:::

:::godot
`Purr.set_time_travel(seconds)` sets how many seconds of the latest ticks are kept, 0 for none: call it once the
match runs, as pausing needs it.

| Call | What it does |
|---|---|
| `Purr.pause()`, `Purr.resume()` | pauses and resumes solo play or replay. With other machines connected, freezes this machine's view while the match continues |
| `Purr.step()` | one tick on |
| `Purr.show_tick(tick)` | shows the world after `tick` ticks |
| `Purr.continue_from_here()` | the host resumes the match for everyone from the selected tick and discards later ticks |
| `Purr.recording()`, `Purr.save_recording(path)` | the match's recording as bytes, or written to a `.purrrec` file |
| `Purr.replay(bytes)` | shows a recording from its first tick, paused; the match waits |
| `Purr.end_replay()` | back to the match, paused where it was |

Each but `recording()` and `end_replay()` returns `false` when it can't be done. For a shared gameplay pause,
set `Match.time_scale = 0` in simulation. Ticks and commands keep running, so an undo command can restore
a move from match history while paused.
:::

:::godot godot-csharp
### Read time travel in a Godot test

In a native `SceneTree` test of either a GDScript or a C# game, call `Session.set_time_travel(60.0)`
after startup. This forwards to `set_time_travel` on the same runner you get from `root.get_node("Purr")`.
Play several ticks, then call `_check(await replay_matches(), "replayed the same match")`
before the final exit check. This helper checks a solo recording against the same build.

```gdscript
func replay_matches() -> bool:
	if not Session.pause():
		return false
	var last: int = Session.travel().last
	var bytes := Session.recording()
	if bytes.is_empty() or not Session.show_tick(last):
		Session.resume()
		return false
	await process_frame
	var played: String = Session.travel().hash
	if not Session.replay(bytes):
		Session.resume()
		return false
	var selected := Session.show_tick(last)
	await process_frame
	var result := Session.travel()
	Session.end_replay()
	Session.resume()
	return (selected and result.replaying and result.other_build == 0 and result.first < last
		and result.checked == last and result.differs == 0 and result.unreadable == 0
		and result.hash == played and played != "0000000000000000")
```

In a GDScript test, `root.get_node("Purr").travel()` returns this dictionary. In a web export it's empty until the
page has loaded the match.

| `Purr.travel()` keys | Meaning |
|---|---|
| `state` | 0 off, 1 no match available to pause, 2 live, 3 paused, 4 showing a recording. |
| `first`, `kept`, `last`, `shown` | First available tick, earliest tick ready immediately, latest tick, and selected tick. Earlier ticks back to `first` can be reconstructed. |
| `tick_rate`, `hash` | Ticks per second and the selected world's 16-digit hexadecimal hash. Live play returns zeroes. Pause and select a tick first. |
| `paused`, `replaying`, `playing` | Whether the display is paused, a recording is loaded, and the recording is advancing, respectively. A paused replay has both `paused` and `replaying` set. |
| `background` | The live match continues behind the selected tick. |
| `followed` | For a live match, 0 local host, 1 guest with hidden state, 2 sharded, 3 guest with the full world. Only 0 can continue from an earlier tick. Both 0 and 3 can save recordings. |
| `why`, `refused` | Why pausing is unavailable and why the last recording failed to open. Empty when there is no problem. |
| `checked`, `differs`, `unreadable` | Replay checked through this tick, first mismatch, and first tick that could not be replayed. The last two are zero if none. |
| `expected`, `got` | Recorded and replayed hashes at the first mismatch. |
| `other_build` | 0 same simulation, 1 changed simulation with the same layout, 2 changed data layout. Only 2 skips hash verification and leaves `checked` at `first`. |
| `fields_reset`, `entities_dropped`, `tasks_dropped` | With a changed layout, counts of fields reset to defaults, entities omitted and waiting tasks discarded during conversion. |
:::

:::godot-csharp
`Session.SetTimeTravel(seconds)` sets how many seconds of the latest ticks are kept, 0 for none: call it once the
match runs, as pausing needs it.

| Call | What it does |
|---|---|
| `Session.Pause()`, `Session.Resume()` | pauses and resumes solo play or replay. With other machines connected, freezes this machine's view while the match continues |
| `Session.Step()` | one tick on |
| `Session.ShowTick(tick)` | shows the world after `tick` ticks |
| `Session.ContinueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `Session.Recording()`, `Session.SaveRecording(path)` | the match's recording as bytes, or written to a `.purrrec` file |
| `Session.Replay(bytes)` | shows a recording from its first tick, paused; the match waits |
| `Session.EndReplay()` | back to the match, paused where it was |

Each but `Recording()` and `EndReplay()` returns `false` when it can't be done. `Session.Travel()` (a `TravelInfo`)
says where it is: `State`, `First`, `Kept`, `Last`, `Shown`, `Paused`, `Replaying`, `Hash` (the selected snapshot), and while replaying `Checked`, `Differs` (with `Expected` and `Got`),
`Unreadable` and `OtherBuild`. `Why` says why the match can't pause, and `Refused` why the last recording wasn't
taken.
:::

:::web
| Call | What it does |
|---|---|
| `sim.setTimeTravel(seconds)` | how many seconds of the latest ticks are kept, 0 for none |
| `sim.pause()`, `sim.resume()` | stops the match at its latest tick, and lets it go on. While a recording shows: stops and plays it |
| `sim.step()` | one tick on |
| `sim.showTick(tick)` | selects the world after `tick` ticks for the next frame |
| `sim.continueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `sim.recording()` | the match's recording (`.purrrec`) as bytes, `null` with nothing recorded |
| `sim.replay(bytes)` | shows a recording from its first tick, paused; the match waits |
| `sim.endReplay()` | back to the match, paused where it was |

Each that returns a `boolean` returns `false` when it can't be done. `sim.travel` says where it is: `state` (`"off"`,
`"none"`, `"live"`, `"paused"` or `"replay"`), `first`, `kept`, `last`, `shown`, `hash` (the selected snapshot), and while replaying `checked`, `differs` (with `expected` and `got`), `unreadable`
and `otherBuild`. `why` says why the match can't pause, and `refused` why the last recording wasn't taken.

After `sim.showTick(tick)` succeeds, you can read `sim.travel.shown` and `sim.travel.hash` immediately.
Fields on objects returned by `sim.entities(...)` still describe the previous frame. Keep the match paused
and let the page run its next `sim.frame()` before checking those fields. If your test drives the frame
loop itself, call `sim.frame()` once. In a browser test, waiting only for `sim.travel.shown === tick`
can return before the page displays the selected state.
:::

### Continue from an earlier tick

Continuing cuts off later history and resumes play from the selected world. The server keeps counting
ticks it has already processed. The verified tick can therefore be ahead of the latest tick in the
history, even in a solo test. Use the history's own range when selecting a snapshot.

When the host continues from an earlier tick, guests receive the replacement world and start a new
history there. If both machines see the whole world, compare hashes at the same history tick after
the jump, once both machines have confirmed it.

For a two-peer race test, have the host cut back to before the finish. Wait for the connected
guest to show the unfinished race before finishing again. Check that each peer shows one trophy
even if its verified handler has run twice. Rejoin from a fresh client and check the trophy in
match state without waiting for a past event. If the players have different visibility, compare
the public result and check each player's private fields separately.

To test this without exporting a recording, start a solo match with history enabled from the start.
Use a section with no player input or commands.

1. Pause at history tick 295. Show tick 270, wait for that snapshot and save its nonzero hash.
2. Show tick 175, wait for it to appear and continue from there. Check that the old future is gone.
3. When the history reaches 295 again, pause and compare the hash at 270. With identical inputs and
   no intervening edits it should match. The server can now report verified tick 415 because it also
   processed the 120 discarded ticks.

With players of other machines in the match, pausing stops only what this machine shows: the match goes on behind it,
and resuming shows its latest tick.

:::unity
While it does, `background` is 1.
:::

:::godot web
While it does, `background` is true.
:::

:::godot-csharp
While it does, `Background` is true.
:::

:::godot
## Change a script while playing

Save a simulated script while the game runs, and the running match goes on with the new code, keeping its state. A field
you just added can be read by plain scripts after the next Play.

Save the main scene, and a simulated node or a body you added to it joins the running match, and one you took out leaves
it. One that is tied to others, by a joint, a field or a simulated parent, comes at the next Play. So does a new position
or Inspector value of a node that was already there.
:::

:::godot godot-csharp
## Change a value while playing

While the game runs, open **Remote** in the Scene dock and select a simulated node. The Inspector shows its values in the
match. Change a field of its script there, and the match goes on with the new value.
:::

:::godot
The field's `#@on_changed` functions run too.
:::

:::godot-csharp
The field's `[OnChanged]` methods run too. Godot shows a C# field there if it's an `[Export]`.
:::

:::godot godot-csharp
- It works in a match your machine runs, and in a [Consensus room](consensus.md#change-a-value-while-you-play) while
  everyone in it plays in the editor. Otherwise the match's fields are read only, and the Inspector says why.
- The match takes no change of Godot's own properties, such as `position` or a body's `mass`.
:::

:::unity
## Change a script while playing

Change the code inside a `[Simulate]` method while the game plays, and save. A moment later the match runs the new code,
keeping its state. This works for all the code the match runs: `[Simulate]` and `[On<T>]` methods, commands, and the
methods they call. You can add a new `[Simulate]` method too.

Everything else waits until you stop Play, and the Console tells you:

- A new field, command, class or script file.
- Code that isn't part of the match: `Update`, `[View]` and `[Local]` methods, and ordinary scripts.

Playing with others? They can take your changes too: see [Shared Play](shared-play.md). If you want all code to wait
until you stop Play, turn off **Apply simulated C#** in **Project Settings > PurrNet Cheetah**.

## Running them

In the editor: Window > General > Test Runner, PlayMode. From a command line, after the editor has built the game
(saving a script does; `-executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch` builds it in batch mode):

```
Unity -batchmode -nographics -projectPath . -runTests -testPlatform PlayMode -testResults results.xml
```

`-runTests` builds the game first where it is out of date, as Play does. What that build writes of the game's C#
(a simulated field or class added) is compiled only when Unity next opens, so after changing simulated scripts run
`Unity -batchmode -nographics -quit -projectPath . -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch` first, then
the tests. `PurrBuild.Batch` ends with 1 where the game has errors, and prints them.
Opening the editor alone can return 0 even when Cheetah reports a missing prefab. If an editor
script creates your scenes or prefabs, run it before this build and check the build's exit code.

On a fresh project, run that separate build before the first PlayMode test too. If the Test Runner says
`Files generated by test without cleanup`, check the paths. Files under
`Packages/dev.purrnet.cheetah.generated` belong to the game build. Keep them so Unity can compile them
when it opens for the tests. Check other paths separately for files the test should clean up.

## Two machines, headless

The editor's test hosts, and a built player of the same project, started from the test with `-batchmode -nographics`,
joins it on this machine. Put this plain script on its **own root GameObject** in the game's first scene.
Joining a host in another scene replaces this one. Keep the bot alive through that and have a new copy skip the join.
Keep simulated identities off the bot's root and its children, or a scene search can find an old solo copy.
The example uses a scene without a transport. For Lion's UDP Transport, use the changes below.
With `-report`, the guest waits for its owned player, holds D and writes a verified tick and hash.

```csharp unity file=CommandLineJoin.cs
using System;
using System.Collections;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class CommandLineJoin : MonoBehaviour
{
    static bool attempted;

    static void Drive(ref PurrEmbedInput input) { input = default; input.Hold("d"); }

    IEnumerator Start()
    {
        var args = Environment.GetCommandLineArgs();
        var at = Array.IndexOf(args, "-join");
        if (attempted || at < 0 || at + 1 >= args.Length) yield break;
        attempted = true;
        DontDestroyOnLoad(gameObject);
        Session.Connect("127.0.0.1", int.Parse(args[at + 1]));
        var report = Array.IndexOf(args, "-report");
        if (report < 0 || report + 1 >= args.Length) yield break;

        var deadline = Time.realtimeSinceStartup + 45;
        while (Time.realtimeSinceStartup < deadline)
        {
            yield return null;
            var runner = PurrRunner.current;
            if (runner == null || runner.status.server != 0) continue;
            var players = FindObjectsByType<Player>(FindObjectsSortMode.None);
            if (players.Length != 2 || !Array.Exists(players, p => p.isOwner)) continue;

            runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
            runner.KeepTicks();
            uint tick = runner.status.verifiedTick + 60;
            runner.editInput += Drive;
            while (runner.status.verifiedTick < tick && Time.realtimeSinceStartup < deadline)
                yield return null;
            runner.editInput -= Drive;
            if (runner.status.verifiedTick < tick || !runner.Pause()) break;
            yield return null;
            if (!runner.ShowTick(tick) || runner.travel.shown != tick || runner.travel.hash == 0) break;
            System.IO.File.WriteAllText(args[report + 1], $"{tick} {runner.travel.hash:X16}");
            Application.Quit(0);
            yield break;
        }
        Debug.LogError($"Guest failed to join or inspect the tick. {PurrRunner.current?.message}");
        Application.Quit(1);
    }
}
```

The host records from the start. The guest chooses a tick after joining, so a slow launch can't miss a fixed target.
The host reads the report after the guest exits and selects that same tick. Use this comparison for a match
where both players see the full world.

```csharp unity file=TwoMachineTests.cs
using System.Collections;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class TwoMachineTests
{
    const int Port = 47613;
    PurrRunner runner;
    Process player;

    static string ReadShared(string path)
    {
        using var file = new System.IO.FileStream(path, System.IO.FileMode.Open,
            System.IO.FileAccess.Read, System.IO.FileShare.ReadWrite | System.IO.FileShare.Delete);
        using var reader = new System.IO.StreamReader(file);
        return reader.ReadToEnd();
    }

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Assert.IsTrue(runner.running, $"the game loads: {runner.message}");
        Session.Start(); // a match of this machine's own, which the test opens
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        if (player != null)
        {
            if (!player.HasExited) player.Kill();
            player.Dispose();
            player = null;
        }
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator ABuiltPlayerJoins()
    {
        runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
        runner.KeepTicks();
        Session.Open(Port); // listens on the port: no transport to add
        var exe = System.IO.Path.GetFullPath("Builds/Arena/Arena.exe");
        Assert.IsTrue(System.IO.File.Exists(exe), $"build the player into {exe} first");
        var report = System.IO.Path.GetFullPath($"peer-{System.Guid.NewGuid():N}.txt");
        var args = $"-batchmode -nographics -join {Port} -report \"{report}\" -logFile \"{report}.log\"";
        player = Process.Start(new ProcessStartInfo(exe, args)
        {
            UseShellExecute = false,
            CreateNoWindow = true,
        });

        var until = Time.realtimeSinceStartup + 60;
        while (Object.FindObjectsByType<Player>(FindObjectsSortMode.None).Length < 2)
        {
            Assert.IsFalse(player.HasExited, $"the player ended: see {report}.log");
            Assert.Less(Time.realtimeSinceStartup, until, $"a second player joined: {runner.message}");
            yield return null;
        }
        while (!player.HasExited)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"guest timed out: see {report}.log");
            yield return null;
        }
        Assert.AreEqual(0, player.ExitCode, $"see {report}.log");
        Assert.IsTrue(System.IO.File.Exists(report), $"Guest wrote no report. See {report}.log");
        var parts = ReadShared(report).Split(' ');
        var tick = uint.Parse(parts[0]);
        Assert.IsTrue(runner.status.verifiedTick >= tick && runner.travel.first <= tick);
        Assert.IsTrue(runner.Pause(), runner.travel.why);
        yield return null;
        Assert.IsTrue(runner.ShowTick(tick));
        Assert.AreEqual(tick, runner.travel.shown);
        Assert.AreEqual(parts[1], runner.travel.hash.ToString("X16"), $"world at tick {tick}");
    }
}
```

- **The player is built from the same scripts and scenes** as the editor plays, or its join is refused with a sentence
  that says so ([When a join is refused](refused-join.md)): build it again after a change (File > Build Profiles, or
  `BuildPipeline.BuildPlayer` in an editor script), with the scene that has `CommandLineJoin` in its list.
  `BuildPipeline.BuildPlayer` builds the target's simulation too. It checks that the C# bindings Unity
  already compiled match that build. On a clean project or after changing the game, run
  `PurrNet.Cheetah.Editor.PurrBuild.Batch` in a separate editor invocation first so Unity can compile
  the generated bindings before building the player. Opening the editor alone can exit successfully
  even when the simulation has build errors. Check the exit code of `PurrBuild.Batch`.
  If the player build reports warnings in `report.summary.totalWarnings` but the editor log omits them,
  iterate over `report.steps` and print each warning in `step.messages` from the returned `BuildReport`.
  Then run the two-process test.
- **`Session.Open(port)` needs no transport**: with nothing else in the scene it listens on that port, and
  `Session.Connect("127.0.0.1", port)` joins it with no relay.
- **With Lion's UDP Transport**, set `Port` to the transport's Server Port (default 5000).
  Use `Session.Open()` on the host. In the bot replace the `Session.Connect` line with
  `Session.Join("127.0.0.1:" + args[at + 1]);` so both machines use the same transport.
  See [Where a match is played](network.md).
- **Check the join on both machines.** `runner.running` only tells you the game is loaded. It stays true
  after a refusal. Wait with a deadline for the host to see the second player and for the guest to see its
  owned player in that match. Wait for the expected list entries before indexing them on the guest.
  If the connection fails before the request reaches the host, the host has no join to report.
  Capture exceptions from the guest's connection call as well as disconnect reasons.
  On failure, include the guest's `runner.message` in its test output. A refusal reason can appear there
  without Unity writing it to `-logFile`. Use a fresh log path for each run. On Windows, open it with
  `FileAccess.Read` and `FileShare.ReadWrite | FileShare.Delete` in case a writer still holds the file.
  `ReadShared` above does this for the report. It allows a concurrent writer, so wait
  for the guest to exit before treating the file as complete.
- **Confirm the last action before leaving.** A guest can see its own predicted delivery before the
  host has accepted it. Wait for a verified delivery event or for the host to report the new total
  before calling `Session.Leave()`. Give the wait a deadline and report the last `runner.status.verifiedTick`.
- **Compare the same verified tick.** Enable time travel on both machines before the action. In a built
  test player, set `runner.timeTravel = PurrTimeTravel.EditorAndPlayers` and call `runner.KeepTicks()`.
  After a checkpoint restore, share a future history tick such as `runner.status.verifiedTick + 260`
  from the reopened host. The game clock can have a different origin.
  In a fresh match, if the peers can't share a file, save `Match.tick` in the simulated join handler when the second player joins. Both tests
  can then choose that field plus the same offset. For example, a join at tick 27 and an offset of 260
  give tick 287 on both machines, regardless of when each test first sees the join. Keep enough history
  for both peers to inspect that tick.
  Wait with a deadline until `runner.status.verifiedTick` reaches the agreed tick on each peer.
  Call `runner.Pause()`, yield a frame and call
  `runner.ShowTick(agreed)`. Require both calls to succeed and `runner.travel.shown == agreed` before
  comparing `runner.travel.hash` for full worlds. After `runner.Step()`, yield a frame before reading views.
- In teardown, clean up any persistent objects the test created outside the runner. A surviving object
  can still hold the previous match's values.
:::
