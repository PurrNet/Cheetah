## The rig (rig2d.tscn) on Godot's own 2D physics, for play_physics2d.gd to hold the match's run against: the Purr
## autoload is freed before the scene loads, so its bodies are Godot's, and the character's simulated _tick is called
## each physics frame, its move_and_slide Godot's. Each body's place after each step is written to the file given,
## as JSON {name: [[x, y], ...]}, the first after the first step; the character's after each of its ticks.
extends SceneTree

const BODIES := ["Crate", "Ball", "TileBox", "Bob", "Slider", "Weight", "Drop", "Riser", "PressBall"]
const CHARACTERS := ["Hero", "Jumper", "Cart", "Lift", "Rider", "LiftRider", "Bouncer", "Drifter", "PressLeft", "PressRight", "Climber", "Pushed", "Pusher", "Ducker", "Press", "Slipper", "Faller"]   # what its own code moves
const TICKS := 360
var out := ""
var steps := 0
var record := {}


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	var purr := root.get_node_or_null("Purr")
	if purr:
		purr.free()
	# This reference run deliberately uses native physics without the match.
	set_meta(&"_purr_looked", true)
	for b in BODIES + CHARACTERS:
		record[b] = []
	change_scene_to_file("res://tests/physics2d/rig2d.tscn")
	Session.start()


func _physics_process(delta: float) -> bool:
	var scene := current_scene
	if scene == null:
		return false
	# What the last step left (none before the first)
	if scene.has_meta(&"stepped"):
		for b in BODIES:
			var at := (scene.get_node(b) as Node2D).global_position
			record[b].append([at.x, at.y])
		steps += 1
	scene.set_meta(&"stepped", true)
	for c in CHARACTERS:
		var hero := scene.get_node(c)
		if hero is RigidBody2D:
			hero.freeze = false   # (its base holds it still, for the match to move)
		hero._step(delta)
		var h := (hero as Node2D).global_position
		record[c].append([h.x, h.y])
	if steps >= TICKS:
		var f := FileAccess.open(out, FileAccess.WRITE)
		f.store_string(JSON.stringify(record))
		f.close()
		print("twin: Godot's own 2D physics, %d steps written to %s" % [steps, out])
		quit(0)
	return false
