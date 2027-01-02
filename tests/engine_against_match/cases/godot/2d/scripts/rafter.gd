class_name Rafter
extends SimulatedIdentity2D

# Makes a raft, and says where its barrel is and how far that has turned

const RAFT := preload("res://scripts/raft.tscn")
var made: Raft
var at := Vector2.ZERO
var turned := 0.0
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if made != null and made.barrel != null:
		at = made.barrel.global_position
		turned = made.barrel.rotation
	if ticks == 3:
		var raft := RAFT.instantiate() as Raft
		add_child(raft)
		made = raft
