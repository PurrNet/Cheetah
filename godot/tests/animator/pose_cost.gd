## What a frame costs that shows a hundred animated skeletons of sixty bones: from the match's packet to the bones
## (tests/view_times.gd's `read`, the extension's, and `show`, the runner's).
##   -- make           the crowd's scene (crowd.tscn), for the project's main one; build the game after it
##   -- run [frames]
extends SceneTree

const COUNT := 100
const BONES := 60

var runner: PurrRunner
var frames := 300


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args[0] == "make":
		set_meta(&"purr_initial_build", true) # No match opens: the scene is made, and the game built after it
		var crowd := Node3D.new()
		crowd.name = "Crowd"
		var player := _player()
		for i in COUNT:
			_character(crowd, player, i)
		var scene := PackedScene.new()
		scene.pack(crowd)
		ResourceSaver.save(scene, "res://tests/animator/crowd.tscn")
		crowd.free()
		player.free()
		quit(0)
		return
	if args.size() > 1:
		frames = int(args[1])
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# The animations all of them share: every bone turns
func _player() -> AnimationPlayer:
	var raise := Animation.new()
	raise.length = 1.0
	raise.loop_mode = Animation.LOOP_LINEAR
	for b in BONES:
		var track := raise.add_track(Animation.TYPE_ROTATION_3D)
		raise.track_set_path(track, NodePath("Rig:Bone_%d" % b))
		raise.rotation_track_insert_key(track, 0.0, Quaternion.IDENTITY)
		raise.rotation_track_insert_key(track, 0.5, Quaternion(Vector3.UP, 0.1 + b * 0.01))
		raise.rotation_track_insert_key(track, 1.0, Quaternion.IDENTITY)
	var library := AnimationLibrary.new()
	library.add_animation("Raise", raise)
	var player := AnimationPlayer.new()
	player.add_animation_library("", library)
	return player


func _character(crowd: Node3D, shared: AnimationPlayer, i: int) -> void:
	var actor := Node3D.new()
	actor.name = "Actor%d" % i
	actor.position = Vector3(i % 10, 0, i / 10)
	actor.set_script(load("res://tests/animator/actor.gd"))
	crowd.add_child(actor)
	actor.owner = crowd
	var rig := Skeleton3D.new()
	rig.name = "Rig"
	for b in BONES:
		rig.add_bone("Bone_%d" % b)
		if b > 0:
			rig.set_bone_parent(b, b - 1)
		rig.set_bone_rest(b, Transform3D(Basis.IDENTITY, Vector3(0, 0.1, 0)))
		rig.reset_bone_pose(b)
	var player := shared.duplicate() as AnimationPlayer
	player.name = "AnimationPlayer"
	var reach := AnimationNodeAnimation.new()
	reach.animation = "Raise"
	var start := AnimationNodeStateMachineTransition.new()
	start.advance_mode = AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO
	var machine := AnimationNodeStateMachine.new()
	machine.add_node("Reach", reach)
	machine.add_transition("Start", "Reach", start)
	var tree := AnimationTree.new()
	tree.name = "AnimationTree"
	tree.tree_root = machine
	tree.anim_player = NodePath("../AnimationPlayer")
	var anim := Node.new()
	anim.name = "PurrAnimator"
	anim.set_script(load("res://addons/purr/runtime/purr_animator.gd"))
	for child: Node in [rig, player, tree, anim]:
		actor.add_child(child)
		child.owner = crowd


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		printerr("FAIL the match stopped: " + runner.error)
		quit(1)
		return true
	if runner.packet == null or runner.packet.tick < 30:
		return false
	var rig := current_scene.get_node("Actor%d/Rig" % (COUNT - 1)) as Skeleton3D
	var at := rig.get_bone_pose_rotation(BONES - 1)
	var metrics := preload("res://tests/view_times.gd").measure(runner, frames)
	if metrics.is_empty() or rig.get_bone_pose_rotation(BONES - 1) == at:
		printerr("FAIL: the poses weren't shown: " + runner.error)
		quit(1)
		return true
	print("pose cost: %d skeletons of %d bones, a frame: read %d us, show %d us (the median of %d; 95%% under %d and %d)" % [
		COUNT, BONES, metrics.readP50Us, metrics.showP50Us, frames, metrics.readP95Us, metrics.showP95Us])
	quit(0)
	return true
