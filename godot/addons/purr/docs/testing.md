<!-- Written by the framework's docs tool from its shared page testing.md: edit that page and write it again, not this file. -->

# Testing your game

A test plays the match as a player would: it starts the match, presses keys, lets ticks run and reads what the match
did. The match runs the same way in a test as in Play, so what a test reads is what a player gets.
The web examples use the starter's `Runner`. The other examples play [the arena shooter](shooter.md).

## Tests without a window

A test is a script Godot runs with `--script`, with no window and no editor: it opens the main scene, presses keys,
waits for ticks and reads what the match did.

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

### Two machines

Two Godots on one machine play one match over Godot's own UDP (`godot_network` on `Purr`), bound to `127.0.0.1` so
nothing leaves the machine. The host opens the match and starts the second one, each a script of its own:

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

Run the host first, then the client on readiness.

```
godot --headless --path . --script res://tests/host.gd
godot --headless --path . --script res://tests/client.gd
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

```gdscript
Purr.set_desync_check(true)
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

```gdscript
var saved := Purr.save_checkpoint()          # empty on a guest or if saving failed
# ... the match goes on ...
var restored := Purr.load_checkpoint(saved)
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

A new guest can get the old number, and their join has `rejoined`, the second parameter of a `player_joined` handler, true whoever they are
([Who comes back to a saved match](saved.md#who-comes-back-to-a-saved-match)). If every join spawns a boat, both
peers can now see three boats with owners 1, 2 and 2. For shared boats that anyone in the same slot may
use, check for that slot's boat before spawning. If the guest gets a different number,
the old boat stays in the world until your game retires or reassigns it.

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

```gdscript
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

While it does, `background` is true.

## Change a script while playing

Save a simulated script while the game runs, and the running match goes on with the new code, keeping its state. A field
you just added can be read by plain scripts after the next Play.

Save the main scene, and a simulated node or a body you added to it joins the running match, and one you took out leaves
it. One that is tied to others, by a joint, a field or a simulated parent, comes at the next Play. So does a new position
or Inspector value of a node that was already there.

## Change a value while playing

While the game runs, open **Remote** in the Scene dock and select a simulated node. The Inspector shows its values in the
match. Change a field of its script there, and the match goes on with the new value.

The field's `#@on_changed` functions run too.

- It works in a match your machine runs, and in a [Consensus room](consensus.md#change-a-value-while-you-play) while
  everyone in it plays in the editor. Otherwise the match's fields are read only, and the Inspector says why.
- The match takes no change of Godot's own properties, such as `position` or a body's `mass`.
