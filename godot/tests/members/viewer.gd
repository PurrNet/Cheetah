class_name Viewer
extends SimulatedIdentity

# Test-only: a member (member.gd) with a one-line view of its own, which in GDScript is Godot's `_process`

var number := 0
var walking := false
var steps := 0
var health := 100.0
var _seen := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if not walking:
		return
	steps += 1
	position += Vector3(0.0, 0.0, 0.01)


func _process(_delta: float) -> void:
	_seen = health
