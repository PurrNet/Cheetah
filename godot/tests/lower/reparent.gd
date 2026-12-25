class_name Pod
extends SimulatedIdentity

@export var rig: Pod
@export var payload: Pod
var mode := 0
var docked := false
var child_count := 0
var seen_x := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if mode == 1 and rig != null and get_parent() == null:
		reparent(rig)
	elif mode == 2 and rig != null and get_parent() == rig:
		reparent(null)
	elif mode == 3 and rig != null:
		snap_under(rig)
	elif mode == 4 and rig != null:
		keep_under(rig)
	elif mode == 5:
		detach_local()
	if payload != null:
		payload.reparent(self, false)
		payload.position = Vector3(1.0, 0.0, 0.0)
	child_count = get_child_count()
	if child_count > 0:
		var first := get_child(0)
		if first != null:
			seen_x = first.global_position.x
	var parent := get_parent()
	docked = parent != null


func snap_under(target: Pod) -> void:
	reparent(target, false)
	position = Vector3(2.0, 0.0, 0.0)
	quaternion = Quaternion.IDENTITY


func keep_under(target: Pod) -> void:
	reparent(target, true)


func detach_local() -> void:
	reparent(null, false)
