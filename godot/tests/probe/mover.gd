class_name Mover
extends SimulatedIdentity

# Test-only, in purr_godot_demo's arena with a Rider nested under it: it slides along x, and the Rider rides along.

# What the player's input last said (hot_reload.gd sets it once)
var turned := 0.0
var swayed := 0.0 # ...and the other input
var nudged := 0   # Every nudge the input had, added up


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(tick, _sway)


func _step(delta: float, steer: Steer) -> void:
	turned = steer.turn
	nudged += steer.nudge
	position.x += delta


func _sway(_delta: float, sway: Sway) -> void:
	swayed = sway.by
