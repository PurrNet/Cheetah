class_name Arena
extends SimulatedIdentity

# Scene changes in simulated GDScript: the level again, the next level by its path, one
# worked out as the game runs, and a PackedScene, each the match's; a player who joins the new scene again is heard by
# its nodes alone

@export var next_level: PackedScene
var joined := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_joined)
	Simulated.command(restart).with_sender()
	Simulated.command(next).with_sender()
	Simulated.command(go).with_sender()
	Simulated.command(go_packed).with_sender()
	Simulated.command(home).with_sender()


func _on_joined(_player: int) -> void:
	joined += 1


func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://level_2.tscn")


func go(_sender: int, path: String) -> void:
	get_tree().change_scene_to_file(path)


func go_packed(_sender: int) -> void:
	get_tree().change_scene_to_packed(next_level)


func home(_sender: int) -> void:
	get_tree().change_scene_to_packed(preload("res://arena.tscn"))
