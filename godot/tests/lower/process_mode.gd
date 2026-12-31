class_name Lantern
extends SimulatedIdentity

@export var other: Lantern
@export var crate: RigidBody3D
var ticks := 0
var lit := false


#@on(spawned)
func _begin() -> void:
	process_mode = PROCESS_MODE_ALWAYS


#@simulate
func _burn(_delta: float) -> void:
	ticks += 1
	lit = can_process() and other.can_process()
	if other.process_mode == Node.PROCESS_MODE_DISABLED:
		other.process_mode = Node.PROCESS_MODE_INHERIT
	other.process_mode = Node.PROCESS_MODE_DISABLED if ticks > 9 else Node.PROCESS_MODE_INHERIT
	crate.set_deferred("process_mode", Node.PROCESS_MODE_DISABLED)
	if ticks == 20:
		set_deferred("process_mode", Node.PROCESS_MODE_DISABLED)
		other.reparent(self)
		near(ticks).reparent(self)
	if ticks == 30:
		var made := preload("res://lantern.tscn").instantiate() as Lantern
		made.process_mode = Node.PROCESS_MODE_DISABLED
		add_child(made)
	for one: Lantern in Simulated.find_all(Lantern):
		if one.process_mode == PROCESS_MODE_DISABLED:
			one.process_mode = PROCESS_MODE_INHERIT


func near(at: int) -> Lantern:
	ticks = at + 1
	return other
