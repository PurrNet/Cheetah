class_name Hatcher
extends SimulatedIdentity

# Makes a scene beside itself, one of Godot's two ways, and says where that is

const SHARD := preload("res://scripts/shard.tscn")

@export var beside := false
var made: Shard
var at := Vector3.ZERO
var on := Vector3.ZERO
var its_at := Vector3.ZERO
var its_on := Vector3.ZERO
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if made != null:
		at = made.global_position
		on = made.position
		if made.splinter != null:
			its_at = made.splinter.global_position
			its_on = made.splinter.position
	if ticks == 3:
		var one := SHARD.instantiate() as Shard
		one.position = Vector3(0.5, 0.2, 0)
		if beside:
			add_sibling(one)
		else:
			get_parent().add_child(one)
		made = one
