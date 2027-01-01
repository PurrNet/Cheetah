## The scene of play.gd: a figure for each Sync Mode (Sync, before Godot 4.7) with each Blend Mode, of a blend space along one
## axis and along two, and some with one in another, with a length of their own, and with transitions At End. Each of the four
## animations moves a bone of its own, as far along x as it's been played, and up by 1: a bone's height is its animation's weight
##   godot --headless --path <project> --script res://tests/spaces/make.gd
extends SceneTree

const LENGTHS := [1.013, 0.571, 1.747, 0.823]   # Walk, Run, Slide and Fall, which plays once
const NAMES := ["Walk", "Run", "Slide", "Fall"]
const LINE: Array[Vector2] = [Vector2(0, 0), Vector2(1, 0), Vector2(2, 0)]
const SQUARE: Array[Vector2] = [Vector2(0, 0), Vector2(2, 0), Vector2(0, 1), Vector2(2, 1)]

var world := Node3D.new()
var script_: Script = load("res://tests/spaces/figure.gd")


func _initialize() -> void:
	set_meta(&"purr_initial_build", true)   # No match opens: the scene is made, and the game built after it
	world.name = "World"
	var has_mode := "sync_mode" in AnimationNodeBlendSpace1D.new()
	for sync in (4 if has_mode else 2):
		for blend in 3:
			var settings := {"sync_mode": sync, "blend_mode": blend, "cyclic_length": 1.37} if has_mode else {"sync": sync == 1, "blend_mode": blend}
			_figure("Line%d%d" % [sync, blend], _space(false, [0, 1, 3], LINE, settings), {"Move": "x"})
			_figure("Square%d%d" % [sync, blend], _space(true, [0, 1, 2, 3], SQUARE, settings), {"Move": "x,y"})
			if sync < 2:
				var line := _space(false, [0, 1], LINE, settings)
				_add(line, _space(false, [2, 3], LINE, settings), 2.0)
				_figure("Within%d%d" % [sync, blend], line, {"Move": "x", "Move_2": "y"})
	# The first's time is the last of two that show as much, where they aren't in order
	_figure("Back", _space(false, [3, 1, 0], [Vector2(2, 0), Vector2(1, 0), Vector2(0, 0)], {}), {"Move": "x"})
	_figure("Still", _space(false, [0, 1], LINE, {"sync_mode": 3, "cyclic_length": 0.0} if has_mode else {}), {"Move": "x"})
	_figure("Ends", _space(false, [0, 3], [Vector2(0, 0), Vector2(1, 0)], {}), {"Move": "x"}, true)
	_figure("EndsAnyway", _space(false, [0, 3], [Vector2(0, 0), Vector2(1, 0)], {}), {"Move": "x"}, true, true)
	var scene := PackedScene.new()
	scene.pack(world)
	ResourceSaver.save(scene, "res://tests/spaces/rig.tscn")
	world.free()
	quit(0)


func _space(flat: bool, clips: Array, places: Array[Vector2], settings: Dictionary) -> AnimationRootNode:
	var space: AnimationRootNode = AnimationNodeBlendSpace2D.new() if flat else AnimationNodeBlendSpace1D.new()
	for i in clips.size():
		_add(space, _plays(NAMES[clips[i]]), places[i] if flat else places[i].x)
	for name: String in settings:
		space.set(name, settings[name])
	return space


# Godot 4.7 wants a point's name too
func _add(space: AnimationRootNode, node: AnimationRootNode, place: Variant) -> void:
	var count: int = space.call("get_blend_point_count")
	space.callv("add_blend_point", [node, place, -1, str(count)] if "sync_mode" in space else [node, place])


func _plays(animation: String) -> AnimationNodeAnimation:
	var node := AnimationNodeAnimation.new()
	node.animation = animation
	return node


func _player() -> AnimationPlayer:
	var library := AnimationLibrary.new()
	for i in 5:
		var anim := Animation.new()
		anim.length = LENGTHS[i] if i < 4 else 1.0
		anim.loop_mode = Animation.LOOP_LINEAR if i < 3 else Animation.LOOP_NONE
		for bone in 4:
			var t := anim.add_track(Animation.TYPE_POSITION_3D)
			anim.track_set_path(t, NodePath("Rig:%s" % NAMES[bone]))
			anim.position_track_insert_key(t, 0.0, Vector3(0, 1 if bone == i else 0, 0))
			if bone == i:
				anim.position_track_insert_key(t, anim.length, Vector3(anim.length, 1, 0))
		library.add_animation(NAMES[i] if i < 4 else "Rest", anim)
	var player := AnimationPlayer.new()
	player.add_animation_library("", library)
	return player


func _figure(called: String, space: AnimationRootNode, blend: Dictionary, ends := false, breaks := false) -> void:
	var figure := Node3D.new()
	figure.name = called
	figure.set_script(script_)
	figure.set("ends", ends)
	var rig := Skeleton3D.new()
	rig.name = "Rig"
	for bone in 4:
		rig.add_bone(NAMES[bone])
	var player := _player()
	player.name = "AnimationPlayer"
	var machine := AnimationNodeStateMachine.new()
	machine.add_node("Move", space)
	machine.add_node("Rest", _plays("Rest"))
	machine.add_node("Never", _space(false, [0, 1], LINE, {}))   # (by y, which figure.gd sets of every one)
	blend["Never"] = "y"
	for way: Array in [["Start", "Move"], ["Move", "Rest"], ["Rest", "Move"]]:
		var goes := AnimationNodeStateMachineTransition.new()
		goes.advance_mode = AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO if ends or way[0] != "Move" else AnimationNodeStateMachineTransition.ADVANCE_MODE_ENABLED
		if ends and way[0] == "Move":
			goes.switch_mode = AnimationNodeStateMachineTransition.SWITCH_MODE_AT_END
			goes.break_loop_at_end = breaks
		elif way[0] == "Rest":
			goes.advance_condition = "again"
		machine.add_transition(way[0], way[1], goes)
	var tree := AnimationTree.new()
	tree.name = "AnimationTree"
	tree.tree_root = machine
	tree.anim_player = NodePath("../AnimationPlayer")
	tree.active = false
	var purr := PurrAnimator.new()
	purr.name = "PurrAnimator"
	purr.blend_parameters = blend
	world.add_child(figure)
	figure.owner = world
	for node: Node in [rig, player, tree, purr]:
		figure.add_child(node)
		node.owner = world
