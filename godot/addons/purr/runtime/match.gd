## The match clock, the same on every machine:
##   Match.time_scale = 0.0          # pauses the match (0 to 1, set in simulated code)
##   var step := Match.delta_time    # the tick's length, scaled by Match.time_scale
##   var now := Match.time           # the match's scaled time in seconds
##   var since := Match.time_since_level_load   # ...since the match last changed scene
##   var tick := Match.tick          # the current tick number
##   Match.finish()                  # ends the match for everyone after this tick (simulated code)
class_name Match
extends Object

## The match's time scale: 0 pauses, 1 is full speed. Only simulated code can set it.
static var time_scale: float:
	get:
		return float(_clock().get("time_scale", 1.0))
	set(_value):
		push_error("Match.time_scale is set in simulated code only (#@simulate, #@on or #@command): move this line into a #@command function, and call that here.")


## Ends the match for everyone: this tick is its last, and what is left of the tick still runs. Only simulated code can
## call it. Say what the match came to in static variables with `#@match_result` above them.
static func finish() -> void:
	push_error("Purr: Match.finish() ends the match for everyone, so only simulated code can call it: a function with #@simulate, #@on(...) or #@command above it, or one those call. To leave this machine's match, use Session.leave().")


# What the match said of its clock last (Purr's Time.Scale), kept by the runner: a static var here, read by this script's
# own functions, would tie the script to itself and leak it at exit. {} with no runner.
static func _clock() -> Dictionary:
	var runner: Variant = _runner()
	return runner.clock if runner else {}


static func _runner() -> Node:
	var tree := Engine.get_main_loop() as SceneTree
	return tree.root.get_node_or_null("Purr") if tree else null


static func _tick_dt() -> float:
	var runner: Variant = _runner()
	var rate := 0
	if runner:
		if runner.tick_rate > 0:
			rate = runner.tick_rate
		elif runner.schema and runner.schema.tick_rate > 0:
			rate = runner.schema.tick_rate
	if rate <= 0:
		rate = Engine.physics_ticks_per_second
	return 1.0 / float(rate) if rate > 0 else 1.0 / 60.0


## The tick's length in seconds, scaled by `Match.time_scale`.
static var delta_time: float:
	get:
		return _tick_dt() * time_scale

## The length of a tick and fixed step in seconds, without `Match.time_scale`.
static var fixed_delta_time: float:
	get:
		return _tick_dt()

## The match's time in seconds since it started, scaled by `Match.time_scale`.
static var time: float:
	get:
		return (float(tick) - float(_clock().get("lost", 0.0))) * _tick_dt()

## The match's time in seconds since it last changed scene (`change_scene_to_file`, `change_scene_to_packed`,
## `reload_current_scene` in simulated code), and since it started before the first change. Unity's
## `Time.timeSinceLevelLoad`, in the match's time.
static var time_since_level_load: float:
	get:
		return time - float(_clock().get("level_at", 0.0))

## The match's time at the last fixed step in seconds.
static var fixed_time: float:
	get:
		return float(tick - int(_clock().get("missed", 0))) * _tick_dt()

## The tick's length in seconds, without `Match.time_scale`.
static var unscaled_delta_time: float:
	get:
		return _tick_dt()

## Seconds since the match started, without `Match.time_scale`.
static var unscaled_time: float:
	get:
		return float(tick) * _tick_dt()

## The current tick number, counting from 0.
static var tick: int:
	get:
		var runner: Variant = _runner()
		return runner.packet.tick if runner and runner.packet else 0

## The length of a tick in seconds.
static var dt: float:
	get:
		return _tick_dt()

## Seconds since the match started.
static var t: float:
	get:
		return float(tick) * _tick_dt()
