class_name Waves
extends SimulatedIdentity

# The match's time since it last changed scene (Match.time_since_level_load), in a game
# that never changes scene: read in a tick, in a helper the tick calls, and captured by a view at its line; it is the
# match's time since it began, kept by Godot.Levels

var wave := 1
var since := 0.0


func _ready() -> void:
	Simulated.on(Simulated.tick, _step)


func _step(_delta: float) -> void:
	since = Match.time_since_level_load
	wave = 1 + wave_of()
	if wave > 3:
		Simulated.view(func(): (get_node("Label") as Label).text = "%.1f" % Match.time_since_level_load)


func wave_of() -> int:
	return int(Match.time_since_level_load / 30.0)
