## Plays the rig whose code makes scenes by paths worked out as the game runs (rig.tscn, the main scene of purr_godot_found's
## copy of the demo): each is the scene its path names, with what the Inspector set, a path with no scene is null, and a scene
## of the project that no code has made isn't loaded. Then a scene is added and the game built as the match plays: code finds
## it, and what is shown stays the nodes it was.
extends SceneTree

const AT := 60
const ITEMS := "res://tests/found/items/"

var failures := PackedStringArray()
var kept := []   # What was shown as the scene was added, once it was
var until := 0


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
	if not kept.is_empty():
		return _after(maker)
	var made := {}
	for node in maker.get_children():
		made[node.scene_file_path] = node
	_check("whether the sword and the bow are under Maker", made.size() == 2 and made.has_all([ITEMS + "sword.tscn", ITEMS + "more/bow.tscn"]), true)
	if failures.is_empty():
		var sword: Node3D = made[ITEMS + "sword.tscn"]
		var bow: Node3D = made[ITEMS + "more/bow.tscn"]
		_check("the sword's damage", _of(sword, "damage"), 5)
		_check("the bow's arrows", _of(bow, "arrows"), 12)
		_check("the bow's place", bow.position, Vector3(2, 0, 0))
		_check("whether the bow is simulated", _of(bow, "age") > 0, true)
		_check("what the sword shows", sword.get_node("Shown") is MeshInstance3D, true)
	_check("the damage Maker read of both", _of(maker, "hurt"), 8)
	_check("whether a path with no scene is null", _of(maker, "none"), true)
	_check("whether a scene nobody made is loaded", ResourceLoader.has_cached(ITEMS + "shield.tscn"), false)
	_check("how many scenes with an item code counts", _of(maker, "listed"), 3)
	_check("how many with a bow", _of(maker, "bows"), 1)
	_check("the last by their paths", _of(maker, "last"), "sword")
	_check("what this machine's code lists", _listed(maker), ["more/bow", "shield", "sword"])
	if not failures.is_empty():
		return _done()
	kept = maker.get_children()
	var file := FileAccess.open(ITEMS + "added.tscn", FileAccess.WRITE)
	file.store_string(FileAccess.get_file_as_string(ITEMS + "sword.tscn").replace("amage = 5", "amage = 7"))
	file.close()
	var build := PurrBuild.new()
	if not build.run(true):
		failures.append("the build while the game ran failed: %s\n%s" % [build.diagnostics, build.output])
		return _done()
	until = Time.get_ticks_msec() + 30000
	return false


func _csharp() -> bool:
	return not ResourceLoader.exists("res://tests/found/item.gd")


# A node's field, in either language's spelling
func _of(node: Node, field: String) -> Variant:
	return node.get(field.to_pascal_case() if _csharp() else field)


func _listed(maker: Node) -> Array:
	var paths: Array = Array(maker.call("Lists")) if _csharp() else Simulated.scenes(load("res://tests/found/item.gd")).map(func(s: PackedScene) -> String: return s.resource_path)
	return paths.map(func(path: String) -> String: return path.trim_prefix(ITEMS).trim_suffix(".tscn"))


# The build is taken in, and the added scene made
func _after(maker: Node) -> bool:
	var added := maker.get_children().filter(func(n: Node) -> bool: return n.scene_file_path == ITEMS + "added.tscn")
	if added.is_empty() and Time.get_ticks_msec() < until:
		return false
	_check("how many of the added scene there are", added.size(), 1)
	if not added.is_empty():
		_check("the added one's damage", _of(added[0], "damage"), 7)
	_check("whether the others stayed the nodes they were", kept.all(func(n: Variant) -> bool: return is_instance_valid(n) and n.get_parent() == maker), true)
	_check("how many are under Maker", maker.get_child_count(), 3)
	_check("what this machine's code lists then", _listed(maker), ["added", "more/bow", "shield", "sword"])
	return _done()


func _done() -> bool:
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   code makes the project's scenes by paths worked out as the game runs")
	quit(1 if not failures.is_empty() else 0)
	return true
