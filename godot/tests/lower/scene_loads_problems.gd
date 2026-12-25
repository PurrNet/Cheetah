extends SimulatedIdentity

# Scene changes the match can't make: a scene that isn't there, one in a view, one in this machine's own code, and a
# change given something other than a scene


func _ready() -> void:
	Simulated.on(Simulated.tick, _step)


func _step(_delta: float) -> void:
	get_tree().change_scene_to_file("res://missing_level.tscn")
	Simulated.view(func() -> void: get_tree().reload_current_scene())
	get_tree().change_scene_to_file("res://level_2.gd")
	get_tree().change_scene_to_packed(3)


func _process(_delta: float) -> void:
	if Input.is_action_just_pressed("ui_accept"):
		get_tree().reload_current_scene()
