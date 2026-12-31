class_name Hatcher
extends SimulatedIdentity2D

# Makes a scene beside itself, one of Godot's two ways, and says where that is

const SHARD := preload("res://scripts/shard.tscn")

@export var beside := false
var made: Shard
var at := Vector2.ZERO
var on := Vector2.ZERO
var its_at := Vector2.ZERO
var its_on := Vector2.ZERO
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
		one.position = Vector2(30, 20)
		if beside:
			add_sibling(one)
		else:
			get_parent().add_child(one)
		made = one
