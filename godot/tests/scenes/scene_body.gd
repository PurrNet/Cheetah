class_name SceneBody
extends SimulatedIdentity

# Test-only: a player's body, made by SceneSpawner as they join a scene.

var steps := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(Simulated.player_left, _left)


func _left(player: int) -> void:
	if owner_id == player:
		queue_free()


func _step(_delta: float) -> void:
	steps += 1
