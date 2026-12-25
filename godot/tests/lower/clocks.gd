class_name ClockReader
extends SimulatedIdentity

var step := 0.0
var fixed_step := 0.0
var now := 0.0
var fixed_now := 0.0
var scale := 0.0
var raw_dt := 0.0
var raw_t := 0.0
var unscaled_step := 0.0
var unscaled_now := 0.0
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _sample)


func _sample(_delta: float) -> void:
	step = Match.delta_time
	fixed_step = Match.fixed_delta_time
	now = Match.time
	fixed_now = Match.fixed_time
	scale = Match.time_scale
	raw_dt = Match.dt
	raw_t = Match.t
	unscaled_step = Match.unscaled_delta_time   # The ticks' own, in a game that never sets the scale too
	unscaled_now = Match.unscaled_time
	ticks = Match.tick
