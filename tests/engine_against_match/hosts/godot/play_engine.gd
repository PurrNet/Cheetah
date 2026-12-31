## Makes the scenarios of cases/ (their scenes saved to scenes/), and plays each as a plain Godot game does: a project
## with no Cheetah in it, Godot's own physics and animation, and the scripts' functions called by _physics_process.
##   godot --headless --fixed-fps 60 --script res://harness/play_engine.gd -- <what it writes> <"make", or "">
## only.json has the names of those asked for, where a * is any letters.
## One scene after another. What a tick left is read as the next one begins, before any script of it runs.
extends SceneTree

const Record := preload("res://harness/record.gd")
const APART := 2   # physics frames between two scenes, with none in the world

var scenarios: Array[Dictionary] = []
var traces := {}
var at := -1
var ticks := 0
var wait := 0
var scene: Node


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var only: PackedStringArray = JSON.parse_string(FileAccess.get_file_as_string("res://only.json"))
	var make := args[1] == "make"
	if make:
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://scenes"))
	for file in DirAccess.get_files_at("res://cases"):
		if file.get_extension() != "gd":
			continue
		var cases: RefCounted = load("res://cases/" + file).new()
		cases.folder = ProjectSettings.get_setting("application/config/folder")
		cases.cases()
		for one: Dictionary in cases.made:
			var root: Node = one.root
			one.erase("root")
			one.scene = "res://scenes/%s.tscn" % (one.name as String).get_file()
			if Array(only).any(func(wanted: String) -> bool: return (one.name as String).match(wanted)):
				scenarios.append(one)
				if make:
					_save(root, one.scene)
			root.free()
	physics_frame.connect(_frame)


func _save(root: Node, path: String) -> void:
	_own(root, root)
	var packed := PackedScene.new()
	var error := packed.pack(root)
	if error == OK:
		error = ResourceSaver.save(packed, path)
	if error != OK:
		printerr("FAIL: can't save %s: %s" % [path, error_string(error)])
		quit(1)


func _own(node: Node, root: Node) -> void:
	for child in node.get_children():
		child.owner = root
		_own(child, root)


func _frame() -> void:
	if scene != null:
		ticks += 1
		Record.tick(scene, scenarios[at], traces[scenarios[at].name])
		if ticks < scenarios[at].ticks:
			return
		scene.free()
		scene = null
		wait = APART
	if wait > 0:
		wait -= 1
		return
	at += 1
	if at == scenarios.size():
		Record.write(OS.get_cmdline_user_args()[0], {"scenarios": scenarios, "traces": traces})
		quit(0)
		at -= 1
		physics_frame.disconnect(_frame)
		return
	ticks = 0
	traces[scenarios[at].name] = Record.start(scenarios[at])
	scene = (load(scenarios[at].scene) as PackedScene).instantiate()
	root.add_child(scene)
	current_scene = scene
