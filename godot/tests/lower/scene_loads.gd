class_name Arena
extends SimulatedIdentity

# Scene changes in simulated GDScript: the level again, the next level by its path, one
# worked out as the game runs, and a PackedScene, each the match's; a player who joins the new scene again is heard by
# its nodes alone

@export var next_level: PackedScene
var joined := 0


#@on(Simulated.player_joined)
func _on_joined(_player: int) -> void:
	joined += 1


#@command @sender
func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


#@command @sender
func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://level_2.tscn")


#@command @sender
func go(_sender: int, path: String) -> void:
	get_tree().change_scene_to_file(path)


#@command @sender
func go_packed(_sender: int) -> void:
	get_tree().change_scene_to_packed(next_level)


#@command @sender
func home(_sender: int) -> void:
	get_tree().change_scene_to_packed(preload("res://arena.tscn"))
