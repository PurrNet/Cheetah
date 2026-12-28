## The match worked out on a thread of its own, as the editor does it when a script or a scene is saved (plugin.gd): it is
## the same as on the editor's thread, whether the editor's frames go on meanwhile or it waits for the thread, as Play does;
## and the scenes' nodes are made, read and freed on the editor's thread (PurrBuild.EditorThread). Run by purr_godot_lower.
extends SceneTree

const LEVEL := "res://beside_level.tscn"
const NOTES := "res://beside_notes.gd"   # on a node of the level: which threads made it and freed it
const LIMIT_MS := 60000

var _notes: GDScript
var _want := ""
var _thread: Thread
var _build: PurrBuild


func _initialize() -> void:
	_notes = GDScript.new()
	_notes.source_code = "extends Node\nstatic var made := {}\nstatic var freed := {}\nfunc _init() -> void:\n\tmade[OS.get_thread_caller_id()] = true\n" \
		+ "func _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE:\n\t\tfreed[OS.get_thread_caller_id()] = true\n"
	ResourceSaver.save(_notes, NOTES)
	_notes = load(NOTES)
	_level()
	ProjectSettings.set_setting("application/run/main_scene", LEVEL)
	_build = PurrBuild.new()
	_want = _written(_build.bake(false))
	if not _want.contains("// Wall49") or _notes.made.keys() != [OS.get_main_thread_id()]:
		_finish("FAIL: the level baked on the editor's thread should have its walls, and its nodes made there: %s, %s" % [_build.diagnostics, _notes.made])
		return
	# Play right after a save: the editor waits, and answers meanwhile
	_start()
	var plan: Dictionary = PurrBuild.EditorThread.finish(_thread)
	if not _same("the editor waits for it", plan):
		return
	_start()


func _process(_delta: float) -> bool:
	if Time.get_ticks_msec() > LIMIT_MS:
		printerr("FAIL: a bake on a thread of its own didn't end in %d ms" % LIMIT_MS)
		OS.kill(OS.get_process_id())   # quitting would wait for it
	PurrBuild.EditorThread.serve()
	if _thread != null and not _thread.is_alive() and _same("the editor's frames go on", _thread.wait_to_finish()):
		_finish("ok: the match worked out beside the editor is the same, its scenes' nodes made on the editor's thread")
	return false


func _start() -> void:
	_notes.made.clear()
	_notes.freed.clear()
	DirAccess.remove_absolute(ProjectSettings.globalize_path(PurrBuild.SOURCE.path_join("game.purr")))
	_build = PurrBuild.new()
	_thread = Thread.new()
	_thread.start(_build.bake.bind(false))


func _same(how: String, plan: Dictionary) -> bool:
	_thread = null
	if _written(plan) != _want:
		_finish("FAIL: while %s, the match is another one:\n%s\n%s" % [how, _build.diagnostics, _written(plan)])
		return false
	var there := [OS.get_main_thread_id()]
	if _notes.made.keys() != there or _notes.freed.keys() != there:
		_finish("FAIL: while %s, the level's nodes were made on the threads %s and freed on %s: the editor's is %s" % [
			how, _notes.made.keys(), _notes.freed.keys(), there[0]])
		return false
	return true


func _written(plan: Dictionary) -> String:
	return FileAccess.get_file_as_string(PurrBuild.SOURCE.path_join("game.purr")) if plan.ok else ""


# The demo's scene with walls, and with what Godot's rendering server is asked about as it's loaded: shaders and the values
# of their uniforms
func _level() -> void:
	var root := (load(PurrLower.main_scene_path()) as PackedScene).instantiate()
	var added: Array[Node] = []
	var note := Node.new()
	note.name = "Notes"
	note.set_script(_notes)
	root.add_child(note)
	added.append(note)
	for i in 50:
		var wall := StaticBody3D.new()
		wall.name = "Wall%d" % i
		wall.position.x = i * 2.0
		root.add_child(wall)
		var collision := CollisionShape3D.new()
		collision.shape = BoxShape3D.new()
		wall.add_child(collision)
		var shader := Shader.new()
		shader.code = "shader_type spatial;\nuniform float much%d = 0.5;\nvoid fragment() { ROUGHNESS = much%d; }" % [i, i]
		var look := ShaderMaterial.new()
		look.shader = shader
		look.set_shader_parameter("much%d" % i, 0.25)
		var mesh := MeshInstance3D.new()
		mesh.mesh = BoxMesh.new()
		mesh.material_override = look
		wall.add_child(mesh)
		added.append_array([wall, collision, mesh])
	for node in added:
		node.owner = root
	var packed := PackedScene.new()
	packed.pack(root)
	root.free()
	ResourceSaver.save(packed, LEVEL)


func _finish(said: String) -> void:
	_thread = null
	if said.begins_with("ok"):
		print(said)
	else:
		printerr(said)
	quit(0 if said.begins_with("ok") else 1)
