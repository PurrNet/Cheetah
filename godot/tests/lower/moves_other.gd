class_name Puppeteer
extends SimulatedIdentity

# Node3D's moving methods on another node, and places taken to a node's own axes and back

var puppet: Puppeteer
var near := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	near = to_local(Vector3.ZERO) + to_global(near)
	if puppet != null:
		puppet.translate(Vector3(0, 0, -delta))
		puppet.global_translate(Vector3.UP * delta)
		puppet.rotate_y(delta)
		puppet.rotate_object_local(Vector3.UP, delta)
		puppet.look_at(global_position)
		near = puppet.to_local(global_position) + puppet.to_global(Vector3.FORWARD)
