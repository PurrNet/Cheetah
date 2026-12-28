## The process exit code matters here. A result printed before teardown misses a finalizer crash.
extends SceneTree


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	root.add_child(load("res://tests/csharp/StatusExit.cs").new())
