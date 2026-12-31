<!-- Written by the framework's docs tool from its shared page testing.md: edit that page and write it again, not this file. -->

# Testing your game

A test plays the match as a player would: it starts the match, presses keys, lets ticks run and reads what the match
did. The match runs the same way in a test as in Play, so what a test reads is what a player gets.
The web examples use the starter's `Runner`. The other examples play [the arena shooter](shooter.md).

## Tests without a window

A test is a script Godot runs with `--script`, with no window and no editor: it opens the main scene, presses keys,
waits for ticks and reads what the match did.

The script is GDScript, as `godot --script` runs a GDScript, and it reads your C# nodes' fields with `get("Field")`.
The keys it presses reach your C# code as a player's, so a C# game is tested as a GDScript one is.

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

### Two machines

Two Godots on one machine play one match over Godot's own UDP (`godot_network` on `Purr`), bound to `127.0.0.1` so
nothing leaves the machine. The host opens the match and starts the second one, each a script of its own:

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

Run the same script twice, passing `guest` to the second process on readiness.

```
godot --headless --path . --script res://tests/host.gd
godot --headless --path . --script res://tests/host.gd -- guest
```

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

## Find what doesn't agree: the desync check

Two machines that disagree are corrected by the server, which a player sees as a jump. The desync check runs every
tick twice and names the field that came out otherwise. A game whose simulated code is right has none. It costs time,
so turn it on to look for something, or in a test: code that isn't the same on every machine shows up there
before it shows up between two.

```csharp
Session.SetDesyncCheck(true);
```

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

## Save and restore the match

A checkpoint saves the host's world as bytes. Loading it starts a new session on this machine with that
world and the player who saved it. **Session ticks start at zero.** For example, a timer stored in the
world keeps its saved value, even if the session has only run for two ticks since loading.

```csharp
byte[] saved = Session.SaveCheckpoint();     // null on a guest or if saving failed
// ... the match goes on ...
bool restored = Session.LoadCheckpoint(saved);
```

After a code change, the loader matches fields by name. Check the return value before testing the restored world.

Loading rebuilds the scene. A successful call can still show the old frame. During the rebuild,
the tick can read zero and a search can
return no simulated nodes. Discard old references. Wait with a deadline for the new node and a field
you saved, then check that the restored match advances.

For a direct connection, loading on the host ends the old connection. Test that the guest disconnects,
open the restored match again, then reconnect the guest. Compare a saved field on both machines after
the guest joins.

**One boat per player number**

Save with two players and one boat each. Load on the host and check **before reopening**.
Only the saving player is in the new session, but both boats and their owner numbers are
still in the world. The load sends no `PlayerLeft` for the absent guest. Counting boats
cannot tell you who is connected.

A new guest can get the old number, and their join has `e.Rejoined` true whoever they are
([Who comes back to a saved match](saved.md#who-comes-back-to-a-saved-match)). If every join spawns a boat, both
peers can now see three boats with owners 1, 2 and 2. For shared boats that anyone in the same slot may
use, check for that slot's boat before spawning. If the guest gets a different number,
the old boat stays in the world until your game retires or reassigns it.

In a dock's simulated join handler, count the join even when the boat already exists.
Here `Joined` counts joins, `Port` selects the starting row and
`BoatScene` is the dock's exported boat scene.

```csharp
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

When number 2 joins again, check on both peers that there are two boats, one per owner,
and that boat 2 kept its saved seat. For private characters or inventory, keep the match
closed until you have removed guest control of saved objects. Verify a stable account ID
before granting control again. A reused player number cannot identify a returning person.

In a GDScript driver, `Match.tick` continues from the saved world. After loading a save from tick
17 and advancing two ticks, `Match.tick` can read 19 while `purr.status.verified_tick` reads 2.
To inspect that tick, call `purr.set_time_travel(10.0)` once the original match is running,
before you save. The setting survives the load, but the history starts over. Check that the
new window from `purr.travel().first` through `purr.travel().last` includes 2 before calling
`purr.show_tick(2)`. Without recording, `last` can stay at zero while the match advances.
Reacquire the scene nodes before comparing their fields.

## Go on where you stopped

Play starts the match from its start. While you tune one place in the game, turn on **Project Settings > Cheetah >
Debug > Resume Match**: the next Play goes on from where you stopped the last one, with your code as it is now. The game saves
its match once a second, so up to a second of it can be missing.

- It starts from the start once you change a scene or a value set in one, and says so in the editor.
- To start over yourself, choose **Project > Tools > Cheetah: Discard Saved Match**.
- Only a match of this machine's own is kept, not one that others could join: set **Hosting Mode** to **Single Player**
  while you use it.
- If the match starts from a menu, it goes on once you start it there.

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

The debugger's **Time Travel** tab pauses the match, steps it, drags it back and goes on from an earlier tick, and
saves or opens a recording. Its **Cheetah** tab shows where each tick's time goes, at your script's lines. A test does
the same from code:

```csharp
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

While it does, `Background` is true.

## Change a value while playing

While the game runs, open **Remote** in the Scene dock and select a simulated node. The Inspector shows its values in the
match. Change a field of its script there, and the match goes on with the new value.

The field's `[OnChanged]` methods run too. Godot shows a C# field there if it's an `[Export]`.

- It works in a match your machine runs, and in a [Consensus room](consensus.md#change-a-value-while-you-play) while
  everyone in it plays in the editor. Otherwise the match's fields are read only, and the Inspector says why.
- The match takes no change of Godot's own properties, such as `position` or a body's `mass`.
