## Plays the rig whose code makes scenes by paths worked out as the game runs (rig.tscn, the main scene of purr_godot_found's
## copy of the demo): each is the scene its path names, with what the Inspector set, a path with no scene is null, and a scene
## of the project that no code has made isn't loaded.
extends SceneTree

const AT := 60
const ITEMS := "res://tests/found/items/"

var failures := PackedStringArray()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _check(what: String, got: Variant, want: Variant) -> void:
	if got != want:
		failures.append("%s is %s, and should be %s" % [what, got, want])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		failures.append("PurrRunner failed: " + runner.error)
		return _done()
	if runner.packet.tick < AT:
		return false
	var maker := current_scene.get_node("Maker")
	var made := {}
	for node in maker.get_children():
		made[node.scene_file_path] = node
	_check("whether the sword and the bow are under Maker", made.size() == 2 and made.has_all([ITEMS + "sword.tscn", ITEMS + "more/bow.tscn"]), true)
	if failures.is_empty():
		var sword: Node3D = made[ITEMS + "sword.tscn"]
		var bow: Node3D = made[ITEMS + "more/bow.tscn"]
		_check("the sword's damage", sword.damage, 5)
		_check("the bow's arrows", bow.arrows, 12)
		_check("the bow's place", bow.position, Vector3(2, 0, 0))
		_check("whether the bow is simulated", bow.age > 0, true)
		_check("what the sword shows", sword.get_node("Shown") is MeshInstance3D, true)
	_check("the damage Maker read of both", maker.hurt, 8)
	_check("whether a path with no scene is null", maker.none, true)
	_check("whether a scene nobody made is loaded", ResourceLoader.has_cached(ITEMS + "shield.tscn"), false)
	return _done()


func _done() -> bool:
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   code makes the project's scenes by paths worked out as the game runs")
	quit(1 if not failures.is_empty() else 0)
	return true
