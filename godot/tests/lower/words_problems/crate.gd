class_name Crate
extends SimulatedRigidBody3D

# Arithmetic and ordering on a player are refused, in a whole match's handler that sets the node's layers

var opened := false


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_joined)


func _on_joined(player: int) -> void:
	var newest := 0
	newest = player
	newest += 1
	if player == 1:
		collision_layer = 2
	if player > 2:
		collision_layer = 4
