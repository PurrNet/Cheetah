extends SimulatedIdentity

# Reading the scene as this machine holds it, which simulated code can't, and keeping a node given too much


func _ready() -> void:
	Simulated.on(Simulated.tick, _step)


func _step(_delta: float) -> void:
	var scene := get_tree().current_scene
	var under := get_tree().current_scene.get_child_count()
	get_tree().current_scene.scene_file_path = "res://level_2.tscn"
	print(get_tree().current_scene.position)
	reparent(get_tree().root, true, false)
