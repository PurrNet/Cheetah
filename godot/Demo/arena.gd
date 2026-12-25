class_name Arena
extends SimulatedIdentity

# Spawns a body for each player who joins and removes it when they leave. Restart is a command that resets everything.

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

	var at := corner(joined)
	var body := player_scene.instantiate() as Player
	body.position = at
	body.quaternion = Quaternion(Basis.looking_at(Vector3(-at.x, 0.0, -at.z)))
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
	for target: Target in Simulated.find_all(Target):
		target.restarted.emit()
	for crate: Crate in Simulated.find_all(Crate):
		crate.restarted.emit()


# The four start corners, in join order
func corner(i: int) -> Vector3:
	var x := -9.0 if i % 2 == 0 else 9.0
	var z := -5.0 if i % 4 < 2 else 5.0
	return Vector3(x, 1.0, z)
