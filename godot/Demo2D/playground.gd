class_name Playground
extends SimulatedAnimatableBody2D

# Spawns a Player for each player who joins and removes it when they leave. Restart is a command that resets every body.

@export var player_scene: PackedScene
var joined := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _player_joined)
	Simulated.on(Simulated.player_left, _player_left)
	Simulated.command(restart).with_sender()


func _player_joined(player: int) -> void:
	for theirs: Player in Simulated.find_all(Player):
		if theirs.owner_id == player:
			return   # They came back, and still have it

	var at := start(joined)
	var body := player_scene.instantiate() as Player
	body.position = at
	body.number = joined
	body.home = at
	body.give_ownership(player)
	add_sibling(body)
	joined += 1


func _player_left(player: int) -> void:
	for body: Player in Simulated.find_all(Player):
		if body.owner_id == player:
			body.queue_free()


func restart(_sender: int) -> void:
	for body: Player in Simulated.find_all(Player):
		body.restarted.emit()


# Start positions in join order: the first on the floating tiles, the others on the floor
func start(i: int) -> Vector2:
	match i % 4:
		0: return Vector2(416.0, 260.0)
		1: return Vector2(560.0, 440.0)
		2: return Vector2(320.0, 440.0)
	return Vector2(980.0, 440.0)
