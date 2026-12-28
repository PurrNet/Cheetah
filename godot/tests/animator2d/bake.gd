## What the bake takes of a 2D rig, and what it refuses: a track that would move nothing in the match is an error, which says
## what to do instead.
extends SceneTree

var failed := false


func check(ok: bool, what: String) -> void:
	if not ok:
		failed = true
		printerr("FAIL: " + what)


func value(anim: Animation, path: NodePath, from: Variant, to: Variant) -> int:
	var t := anim.add_track(Animation.TYPE_VALUE)
	anim.track_set_path(t, path)
	anim.track_insert_key(t, 0.0, from)
	anim.track_insert_key(t, 1.0, to)
	return t


# A 2D object whose only state plays `anim`: Leg (Node2D) > Foot (Sprite2D); Bar (Control) > Knob (Node2D)
func object(anim: Animation) -> Node2D:
	var it := Node2D.new()
	it.name = "Guard"
	var at: Node = it
	for made: Array in [[Node2D.new(), "Leg"], [Sprite2D.new(), "Foot"]]:
		made[0].name = made[1]
		at.add_child(made[0])
		at = made[0]
	(it.get_node("Leg") as Node2D).position = Vector2(3, 4)
	at = it
	for made: Array in [[Control.new(), "Bar"], [Node2D.new(), "Knob"]]:
		made[0].name = made[1]
		at.add_child(made[0])
		at = made[0]
	it.add_child(PurrAnimator.new())
	var player := AnimationPlayer.new()
	player.name = "AnimationPlayer"
	var library := AnimationLibrary.new()
	library.add_animation("walk", anim)
	player.add_animation_library("", library)
	it.add_child(player)
	var tree := AnimationTree.new()
	var sm := AnimationNodeStateMachine.new()
	var walk := AnimationNodeAnimation.new()
	walk.animation = "walk"
	sm.add_node("Walk", walk)
	var start := AnimationNodeStateMachineTransition.new()
	start.advance_mode = AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO
	sm.add_transition("Start", "Walk", start)
	tree.tree_root = sm
	tree.anim_player = ^"../AnimationPlayer"
	it.add_child(tree)
	return it


func faults(guard: Node2D, words: Array) -> void:
	var said := ""
	for f: Array in PurrBuildAnimator.describe(guard).faults:
		said += f[1] + "\n"
	for word: String in words:
		check(word in said, "the bake was to say %s, and said: %s" % [word, said])
	guard.free()


func _initialize() -> void:
	var anim := Animation.new()
	anim.length = 1.0
	value(anim, ^"Leg/Foot:rotation_degrees", 0.0, 90.0)
	value(anim, ^"Leg/Foot:scale:x", 1.0, -1.0)
	value(anim, ^"Leg/Foot:frame", 0, 0)   # (Godot's own, no place of the match's)
	anim.track_set_enabled(value(anim, ^"Leg:position", Vector2.ZERO, Vector2.ONE), false)
	var guard := object(anim)
	var d := PurrBuildAnimator.describe(guard)
	check(d.faults.is_empty(), "it's taken: %s" % str(d.faults))
	check(d.bones.map(func(b: Dictionary) -> Array: return [b.name, b.parent]) == [["Leg", -1], ["Leg/Foot", 0]], "its bones: %s" % str(d.bones))
	check(d.bones[0].position == [3.0, 4.0, 0.0], "...as they rest: %s" % str(d.bones))
	var clip: Dictionary = d.clips[0]
	check(clip.tracks == 1 and clip.trackOf == [-1, 0], "the leg's track is off: %s" % str(clip.trackOf))
	var last: int = 24 + (clip.frames - 1) * 40
	for i in 10:
		check(absf(clip.bytes.decode_float(last + i * 4) - [0.0, 0.0, 0.0, 0.0, 0.0, sqrt(0.5), sqrt(0.5), -1.0, 1.0, 1.0][i]) < 0.00001, "its last frame, %d" % i)
	guard.free()

	# What would move nothing is said
	for wrong: Array in [[^".:position", ["`walk` of `Guard`", "is what the match places itself", "simulated code"]],
			[^"Bar/Knob:position", ["`Bar/Knob:position`", "is under `Bar`, a Control", "Make that a Node2D"]],
			[^"Leg:skew", ["`Leg:skew`", "Key its `position`, `rotation` and `scale`"]],
			[^"Leg:global_position", ["no `global_position` in the match"]]]:
		anim = Animation.new()
		anim.length = 1.0
		value(anim, wrong[0], Vector2.ZERO if "position" in str(wrong[0]) else 0.0, Vector2.ONE if "position" in str(wrong[0]) else 1.0)
		faults(object(anim), wrong[1])
	anim = Animation.new()
	anim.length = 1.0
	value(anim, ^"Leg/Foot:position", Vector2.ZERO, Vector2.ONE)
	guard = object(anim)
	(guard.get_node("Leg/Foot") as Node2D).top_level = true
	faults(guard, ["has Top Level on", "Turn it off"])
	guard = object(anim)
	(guard.get_node("Leg") as Node2D).skew = 0.3
	faults(guard, ["`Leg`", "has a Skew", "Transform > Skew"])
	guard = object(anim)
	guard.get_children().filter(func(n: Node) -> bool: return n is PurrAnimator)[0].apply_root_motion = true
	faults(guard, ["Apply Root Motion on", "3D alone"])
	if not failed:
		print("passed: what the bake takes of a 2D rig, and what it refuses")
	quit(1 if failed else 0)
