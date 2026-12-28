## Where the match's time goes: what the embed says of the last seconds (purr/embed.h, purr_embed_profile_window), read,
## and the profiler Godot's debugger turns on and off while the game plays (the Cheetah tab, purr_profile_tab.gd).
class_name PurrProfile
extends RefCounted

## The debugger's name for it: EngineDebugger's profiler, and the messages it sends ("purr:profile")
const NAME := "purr"
const SECONDS := 0.25   # how often the numbers go to the editor while it records
const SPANS: Array[float] = [1.0, 5.0, 0.0]   # the seconds a tab can show, each sent; 0: since Clear
const CLEAR := "clear"   # what the tab's Clear says to the game
## Debugger > Monitors: what a tick took and its systems, while the profiler records (0 when it doesn't)
const TICK_MONITOR := "Purr/Tick (ms)"
const SYSTEMS_MONITOR := "Purr/Systems (ms)"
## ...and the milliseconds a second a client's rollbacks take, restoring the world included
const AGAIN_MONITOR := "Purr/Rerun (ms a second)"
const Monitors = _Monitors   # inner classes start with _ so no project class_name can clash with one
const Profiler = _Profiler


## What a window shows of a span of the match, or {} for none or bytes that aren't one: number (another whenever the rest
## is), state (0, 1 while no tick runs, 2 while nothing is timed), ticks, ticks_again, rollbacks, frames, seconds,
## systems_ms, after_ms (what follows a tick's systems: structural changes, handlers and tasks), again_ms, rollback_ms;
## the window's sentences, summary, cost (what rollbacks cost, "" where no tick ran) and highest; bars (a tick's milliseconds in each quarter second kept); and systems and views, each an Array of rows, the
## slowest first: {name, file, line, column, ms (a tick's, a view's a frame's), share (0 to 1), words (the columns: that,
## percent, milliseconds a run, the last run's, runs a tick or a frame)}.
static func read(bytes: PackedByteArray) -> Dictionary:
	return _Reader.new().read(bytes)


# read's work, in a class of its own as Monitors can't name PurrProfile: an inner class naming its outer one ties the
# script to itself, and leaks it at exit
class _Reader:
	var _from := StreamPeerBuffer.new()

	func read(bytes: PackedByteArray) -> Dictionary:
		_from.data_array = bytes
		if bytes.size() < 4 or _from.get_u32() != 1:
			return {}
		var out := {"number": _from.get_u32(), "state": _from.get_u32(), "ticks": _from.get_u32(), "ticks_again": _from.get_u32(),
			"rollbacks": _from.get_u32(), "frames": _from.get_u32(), "seconds": _from.get_double(), "systems_ms": _from.get_double(),
			"after_ms": _from.get_double(), "again_ms": _from.get_double(), "rollback_ms": _from.get_double(), "summary": _text(),
			"cost": _text(), "highest": _text()}
		var bars := PackedFloat64Array()
		for i in _from.get_u32():
			bars.append(_from.get_double())
		out.bars = bars
		for part in ["systems", "views"]:
			var rows := []
			for i in _from.get_u32():
				var row := {"ms": _from.get_double(), "share": _from.get_double(), "line": _from.get_u32(), "column": _from.get_u32(),
					"name": _text(), "file": _text(), "words": []}
				for c in 5:
					row.words.append(_text())
				rows.append(row)
			out[part] = rows
		return out

	func _text() -> String:
		var n := _from.get_u16()
		return _from.get_data(n)[1].get_string_from_utf8() if n else ""


## Debugger > Monitors (Performance.add_custom_monitor), for a debug build: what a tick took and its systems over the last
## quarter second, while the profiler records (0 when it doesn't: nothing here turns timing on), and the match's own counts
## from its status, which read no clock: ticks ahead of the server's, ping, resyncs, repairs, bytes a second.
class _Monitors extends RefCounted:
	const AGAIN := 0.25   # a look sooner than this gives the last one's numbers: Godot asks for each monitor apart
	var _runner: Node
	var _ids: Array[String] = []   # the monitors this runner added
	var _at := -1.0
	var _values := {}

	func _init(runner: Node) -> void:
		_runner = runner

	func add() -> void:
		# Before Godot 4.6 a monitor is a plain number, and add_custom_monitor takes no type
		var typed := ClassDB.class_has_integer_constant(&"Performance", &"MONITOR_TYPE_MEMORY")
		var bytes := ClassDB.class_get_integer_constant(&"Performance", &"MONITOR_TYPE_MEMORY") if typed else 0
		var quantity := ClassDB.class_get_integer_constant(&"Performance", &"MONITOR_TYPE_QUANTITY") if typed else 0
		for entry in [[TICK_MONITOR, quantity], [SYSTEMS_MONITOR, quantity], [AGAIN_MONITOR, quantity],
				["Purr/Ticks ahead", quantity],
				["Purr/Ping (ms)", quantity], ["Purr/Resyncs", quantity], ["Purr/Repairs", quantity],
				["Purr/Sent a second", bytes], ["Purr/Received a second", bytes]]:
			var id: String = entry[0]
			if Performance.has_custom_monitor(id):   # another runner's
				continue
			var given := [id, value.bind(id), []]
			if typed:
				given.append(entry[1])
			Performance.callv(&"add_custom_monitor", given)
			_ids.append(id)

	func remove() -> void:
		for id in _ids:
			if Performance.has_custom_monitor(id):
				Performance.remove_custom_monitor(id)
		_ids.clear()

	func value(id: String) -> float:
		_look()
		return float(_values.get(id, 0.0))

	func _look() -> void:
		var now := Time.get_ticks_usec() / 1000000.0
		if _at >= 0.0 and now - _at < AGAIN:
			return
		var simulation: Object = _runner.get("simulation") if is_instance_valid(_runner) else null
		if simulation == null:
			_values = {}
			return
		var read := _Reader.new().read(simulation.profile_window(AGAIN))
		var status: Dictionary = simulation.status()
		var tick_ms := 0.0
		var systems_ms := 0.0
		var rollback_ms := 0.0
		if read.get("state", 2) == 0 and read.ticks > 0:
			systems_ms = read.systems_ms / read.ticks
			tick_ms = systems_ms + read.after_ms / read.ticks
			rollback_ms = read.rollback_ms / read.seconds
		_values = {
			TICK_MONITOR: tick_ms,
			SYSTEMS_MONITOR: systems_ms,
			AGAIN_MONITOR: rollback_ms,
			"Purr/Ticks ahead": int(status.get("ahead_ticks", 0)),
			"Purr/Ping (ms)": int(status.get("ping_ms", 0)),
			"Purr/Resyncs": int(status.get("resyncs", 0)),
			"Purr/Repairs": int(status.get("repairs", 0)),
			"Purr/Sent a second": int(status.get("sent_rate", 0)),
			"Purr/Received a second": int(status.get("received_rate", 0)),
		}
		_at = now


## The profiler Godot's debugger toggles (EngineDebugger.register_profiler): on, the embed times each system and view,
## and four times a second what it measured goes to the editor. Off, nothing reads the clock.
class _Profiler extends EngineProfiler:
	var _runner: Node
	var _on := false
	var _since := 0.0

	func _init(runner: Node) -> void:
		_runner = runner

	# The tab's Clear, which the game hears while it's stopped in the debugger too
	func hear(message: String, _data: Array) -> bool:
		var simulation: Object = _runner.get("simulation") if is_instance_valid(_runner) else null
		if message != CLEAR or simulation == null:
			return false
		simulation.profile_clear()
		return true

	func _toggle(enable: bool, _options: Array) -> void:
		_on = enable
		_since = 0.0
		var simulation: Object = _runner.get("simulation") if is_instance_valid(_runner) else null
		if simulation:
			simulation.profile(enable)

	func _tick(frame_time: float, _process_time: float, _physics_time: float, _physics_frame_time: float) -> void:
		if not _on:
			return
		_since += frame_time
		if _since < SECONDS:
			return
		_since = 0.0
		var simulation: Object = _runner.get("simulation") if is_instance_valid(_runner) else null
		if simulation:
			simulation.profile(true)   # a match started again (another simulation) is timed too
			var spans := SPANS.map(func(seconds: float) -> PackedByteArray: return simulation.profile_window(seconds))
			if not spans[0].is_empty():
				EngineDebugger.send_message(NAME + ":profile", spans)
