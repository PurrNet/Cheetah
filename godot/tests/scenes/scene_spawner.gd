class_name SceneSpawner
extends SimulatedIdentity

# Test-only: gives each player who joins a body of their own beside it, in its scene: after a scene change each player
# joins the new scene again and gets one there.

@export var body: PackedScene
@export var unassigned: PackedScene
var command_saw_body := false


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_player_joined)
	Simulated.command(inspect_scene).with_sender()


func inspect_scene(_sender: int) -> void:
	command_saw_body = null != body and unassigned == null


func _on_player_joined(player: int) -> void:
	if body == null or null != unassigned:
		return
	var made := body.instantiate() as SceneBody
	made.give_ownership(player)
	made.position = position + Vector3.UP
	add_sibling(made)
