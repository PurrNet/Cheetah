class_name SceneBody
extends SimulatedIdentity

# Test-only: a player's body, made by SceneSpawner as they join a scene.

var steps := 0


#@on(Simulated.player_left)
func _left(player: int) -> void:
	if owner_id == player:
		queue_free()


#@simulate
func _step(_delta: float) -> void:
	steps += 1
