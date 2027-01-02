## Blend spaces beside Godot's own: each figure that make.gd made, whose animations go on by its Sync Mode and its Blend Mode,
## and a twin that Godot's AnimationTree plays with the same parameters, tick after tick.
##   godot --headless --fixed-fps 240 --path <project> --script res://tests/spaces/play.gd
extends SceneTree

const TICKS := 1500
const LATEST := 3   # How many ticks Godot may leave a state before or after the match does


class Twin:
	var node: Node3D
	var tree: AnimationTree
	var ours: Node3D
	var state := ""
	var next := ""
	var was := PackedFloat32Array()
	var now := PackedFloat32Array()
	var apart := 0
	var left := [[], []]   # The ticks the match, and Godot, left a state by itself

	func _init(of: Node3D, scene: Node, root: Node) -> void:
		ours = of
		node = scene.get_node(NodePath(of.name)) as Node3D
		node.owner = null
		node.get_parent().remove_child(node)
		node.set_script(null)
		node.get_node("PurrAnimator").free()
		tree = node.get_node("AnimationTree")
		tree.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
		root.add_child(node)
		tree.active = true

	func follow(tick: int, x: float, y: float) -> void:
		for of: Dictionary in tree.get_property_list():
			if of.name.ends_with("/blend_position"):
				tree.set(of.name, Vector2(x, y) if of.type == TYPE_VECTOR2 else y if of.name.count("/") > 2 else x)
		var playback := tree["parameters/playback"] as AnimationNodeStateMachinePlayback
		var anim := ours.get_node("PurrAnimator") as PurrAnimator
		var is_ := named(anim.get_current_state_info(0))
		var to := named(anim.get_next_state_info(0)) if anim.is_in_transition(0) else ""
		if ours.ends:
			var before := str(playback.get_current_node())
			tree["parameters/conditions/again"] = ours.again
			tree.advance(1.0 / 60.0)
			if state != "" and is_ != state:
				left[0].append(tick)
			if before in ["Move", "Rest"] and str(playback.get_current_node()) != before:
				left[1].append(tick)
			state = is_
			return
		was = now
		var cut := is_ != state and next != is_
		if cut or (to != "" and to != next):
			if to != "":
				var machine := tree.tree_root as AnimationNodeStateMachine
				for i in machine.get_transition_count():
					if machine.get_transition_from(i) == is_ and machine.get_transition_to(i) == to:
						machine.get_transition(i).xfade_time = anim.get_transition_info(0).duration
				playback.travel(to)
				# (Godot goes there as it's next played, and the step after that shows where it starts, as the match's first does)
				for i in 3:
					if str(playback.get_current_node()) != to:
						tree.advance(0.0)
			else:
				playback.start(is_)
				if state == "":   # (the one it begins in goes on in its first tick)
					tree.advance(0.0)
		var begins := pose(node)
		tree.advance(1.0 / 60.0)
		next = to
		now = pose(node)
		if cut:   # (nothing is drawn from what it left)
			was = now if state != "" else begins
		state = is_

	static func named(info: PurrAnimator._StateInfo) -> String:
		return "Move" if info.is_name("Move") else "Rest" if info.is_name("Rest") else ""

	static func pose(of: Node3D) -> PackedFloat32Array:
		var out := PackedFloat32Array()
		for bone in 4:
			var at := (of.get_node("Rig") as Skeleton3D).get_bone_pose_position(bone)
			out.append_array([at.x, at.y])
		return out

	# How far what the match shows is from Godot's pose at this tick, or from the way there from the last
	func off() -> float:
		var shown := pose(ours)
		var along := 0.0
		var far := 0.0
		for i in now.size():
			along += (shown[i] - was[i]) * (now[i] - was[i])
			far += (now[i] - was[i]) * (now[i] - was[i])
		var part := clampf(along / far, 0.0, 1.0) if far > 0.0 else 1.0
		var most := 0.0
		for i in now.size():
			most = maxf(most, absf(shown[i] - lerpf(was[i], now[i], part)))
		return most


var twins: Array[Twin] = []
var tick := 0
var x := 0.0
var y := 0.0
var frames := 0
var said: PackedStringArray = []


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if current_scene == null or runner == null or runner.packet == null:
		return false
	if twins.is_empty():
		var scene := (load(ProjectSettings.get_setting("application/run/main_scene")) as PackedScene).instantiate()
		for figure: Node in current_scene.get_children():
			if figure.get_node_or_null("PurrAnimator") != null:
				twins.append(Twin.new(figure, scene, root))
		scene.free()
	var at: int = twins[0].ours.ticks
	if at != tick:
		if at != tick + 1:
			return fail("tick %d was never shown, which the twins need" % (tick + 1))
		tick = at
		x = SpacedFigure.x_at(tick, x)
		y = SpacedFigure.y_at(tick, y)
		for twin in twins:
			twin.follow(tick, x, y)
	if tick == 0:
		return false
	frames += 1
	for twin in twins:
		if twin.ours.ends:
			continue
		var off := twin.off()
		if off > 0.004:
			twin.apart += 1
			if twin.apart <= 2:
				said.append("%s, tick %d at %.4f, %.4f, in %s %s: %.4f from Godot's. It shows %s, and Godot %s, then %s" % [
					twin.ours.name, tick, x, y, twin.state, twin.next, off, Twin.pose(twin.ours), twin.was, twin.now])
	return tick >= TICKS and ended()


func ended() -> bool:
	for twin in twins:
		if twin.ours.ends:
			print("%s: the match left a state at %s, and Godot at %s" % [twin.ours.name, twin.left[0], twin.left[1]])
			if twin.left[0].size() < 8 or twin.left[0].size() != twin.left[1].size():
				said.append("%s left a state %d times, and Godot %d" % [twin.ours.name, twin.left[0].size(), twin.left[1].size()])
				continue
			for i: int in twin.left[0].size():
				if absi(twin.left[0][i] - twin.left[1][i]) > LATEST:
					said.append("%s left a state at tick %d, and Godot at %d" % [twin.ours.name, twin.left[0][i], twin.left[1][i]])
		elif twin.apart:
			print("%s: %d of %d frames apart" % [twin.ours.name, twin.apart, frames])
	if not said.is_empty():
		return fail("the blend spaces aren't as Godot's AnimationTree has them:\n" + "\n".join(said))
	print("ok: %d frames of %d blend spaces are as Godot's AnimationTree has them" % [frames, twins.size()])
	quit(0)
	return true
