class_name Gate
extends SimulatedAnimatableBody3D

# A body's place and collision layer, changed by a whole match's handler


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_joined)


func _on_joined(player: int) -> void:
	if player == owner_id:
		collision_layer = 2
		position.y += 1.0
