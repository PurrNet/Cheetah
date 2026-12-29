class_name SceneSpawner
extends SimulatedIdentity

# Test-only: gives each player who joins a body of their own beside it, in its scene: after a scene change each player
# joins the new scene again and gets one there.

@export var body: PackedScene
@export var unassigned: PackedScene
var command_saw_body := false


#@command @sender
func inspect_scene(_sender: int) -> void:
	command_saw_body = null != body and unassigned == null


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	if body == null or null != unassigned:
		return
	var made := body.instantiate() as SceneBody
	made.position = position + Vector3.UP
	add_sibling(made)
	made.give_ownership(player)   # (after it's added, as it may be before)
