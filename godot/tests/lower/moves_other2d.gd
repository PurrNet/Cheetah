class_name Marionette
extends SimulatedCharacterBody2D

# The same in 2D, of bodies

var puppet: Marionette
var near := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	near = to_local(Vector2.ZERO) + to_global(near)
	if puppet != null:
		puppet.translate(Vector2(delta, 0))
		puppet.rotate(delta)
		puppet.look_at(global_position)
		near = puppet.to_local(global_position) + puppet.to_global(Vector2.RIGHT)
