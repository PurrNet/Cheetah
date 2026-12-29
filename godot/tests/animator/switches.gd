## When a match goes from one state of an AnimationTree to the next, against Godot itself: the Combo of rig.tscn, and the
## same tree played by an AnimationTree here. At End with a fade and without, of an animation that's played once, that
## loops and that goes back and forth, and Auto with nothing to wait for.
##   godot --headless --path <project> --script res://tests/animator/switches.gd
extends SceneTree


class Heard extends Node3D:
	var at := 0
	var hits := []

	func hit() -> void:
		hits.append(at)

	func ComboHit() -> void:   # (as C# names it)
		hit()


var godot: Array   # [when it came to each state, by name, and when its key was met], in ticks from its start


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func in_godot(combo: Node) -> Array:
	var node := Heard.new()
	var player := AnimationPlayer.new()
	player.name = "Player"
	var theirs := combo.get_node("AnimationPlayer") as AnimationPlayer
	player.add_animation_library("", theirs.get_animation_library(""))
	node.add_child(player)
	var tree := AnimationTree.new()
	tree.tree_root = (combo.get_node("AnimationTree") as AnimationTree).tree_root
	tree.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	tree.callback_mode_method = AnimationMixer.ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE
	node.add_child(tree)
	tree.anim_player = ^"../Player"
	root.add_child(node)
	tree.active = true
	var entered := []
	var was := ""
	for tick in 200:
		node.at = tick
		tree.advance(1.0 / 60.0)   # The first is where it starts
		var now := str((tree["parameters/playback"] as AnimationNodeStateMachinePlayback).get_current_node())
		if now != was:
			was = now
			entered.append([now, tick])
	var hits := node.hits
	node.free()
	return [entered, hits]


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet or runner.packet.tick < 2:
		return false
	var combo := current_scene.get_node("Combo")
	if godot.is_empty():
		godot = in_godot(combo)
	var ticks: int = combo.get("ticks") if "ticks" in combo else combo.get("Ticks")
	if ticks < 200 and runner.packet.tick < 400:
		return false
	var names := ["Idle", "Jab", "Spin", "Sway", "Pass", "Rest"]
	var asks := current_scene.get_node_or_null("Asks")   # C#'s
	var entered = combo.get("entered") if asks == null else asks.get("Entered")
	var hits = combo.get("hits") if asks == null else asks.get("Hits")
	print("Godot: %s, its key at %s. The match: %s, at %s" % [godot[0], godot[1], entered, hits])
	# (Pass goes on at once, so Godot is never in it and the match for a tick)
	var good: bool = entered.size() == names.size() and hits.size() == godot[1].size() and ticks >= 200
	for i in (godot[0].size() if good else 0):
		good = good and absi(entered[names.find(godot[0][i][0])] - godot[0][i][1]) <= i + 1   # (a tick a state, by which of two ticks a time between them is)
	for i in (hits.size() if good else 0):
		good = good and absi(hits[i] - godot[1][i]) <= 3
	if not good:
		printerr("FAIL: the match doesn't go through the states when Godot does")
	else:
		print("passed: the match goes from state to state when Godot does")
	quit(0 if good else 1)
	return false
