class_name Level
extends SimulatedIdentity

# Match.time_since_level_load where the match sets a time scale and changes scene: the
# change keeps the match's scaled time, which the read takes from the scaled time now

var since := 0.0


func _ready() -> void:
	Simulated.on(Simulated.tick, _step)
	Simulated.command(slow).with_sender()
	Simulated.command(restart).with_sender()
	Simulated.command(next).with_sender()


func _step(_delta: float) -> void:
	since = Match.time_since_level_load


func slow(_sender: int, value: float) -> void:
	Match.time_scale = value


func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://level_2.tscn")
