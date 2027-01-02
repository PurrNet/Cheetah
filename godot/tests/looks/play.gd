## What a PurrAnimator's animations change that the match doesn't have (a sprite, a colour, a light, a blend shape, a script's
## own fields), against Godot itself: each figure of rig.tscn beside a twin that Godot's AnimationTree plays, through cuts and
## blends, with a tree that's Deterministic and not, with a RESET and without, in each Discrete mode. Then what was left of a
## state that's taken back, what one shows that no camera sees, and one whose animations have nothing of the kind.
##   godot --headless --fixed-fps 240 --path <project> --script res://tests/looks/play.gd
extends SceneTree

const Looks := preload("res://addons/purr/runtime/animator_looks.gd")
const STATES: Array[String] = ["Rest", "Jab", "Glow", "Still", "Mix"]
const STEPS := [["Jab", 0.3], ["Glow", 0.3], ["Rest", 0.0], ["Mix", 0.3], ["Still", 0.0], ["Jab", 0.0], ["Glow", 0.2], ["Still", 0.3], ["Jab", 0.3], ["Rest", 0.3], ["Glow", 0.0]]
const TICKS := 46   # How long each is shown, with the 15 after it: a tick more than an animation takes
const TIED := 2     # ...but this one a tick less, so that it comes round in the tick that shows the first of what's after it


# A figure's twin, which goes where the match's has gone
class Twin:
	var node: Node3D
	var tree: AnimationTree
	var ours: Node
	var was := ["", ""]
	var tick := 0
	var after := {}
	var spans := []   # From what to what it went in the last tick
	var at := {}      # A tick: those
	var place := 0.0
	var started := 0  # When it went to where it is
	var blended := 0  # How long ago its last blend ended
	var its_own := {} # The ticks in which the match shows the texture of the state it's in, and Godot still that of the one before
	var apart := {}   # What was wrong: how many frames

	func _init(of: Node, scene: Node, root: Node) -> void:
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

	# Whether the match stepped since
	func follow(now: int) -> bool:
		if now == tick:
			return false
		var anim := ours.get_node("PurrAnimator") as PurrAnimator
		var state := named(anim.get_current_state_info(0))
		var next := named(anim.get_next_state_info(0)) if anim.is_in_transition(0) else ""
		if tick == 0:
			tree.advance(0.0)
		var had := was
		was = [state, next]
		blended = 0 if had[1] != "" else blended + 1
		var before := after
		var playback := tree["parameters/playback"] as AnimationNodeStateMachinePlayback
		var goes: bool = had[0] != "" and had != was and not (next == "" and had[1] == state)
		var starts := {}
		if goes:
			if next != "":
				var machine := tree.tree_root as AnimationNodeStateMachine
				for i in machine.get_transition_count():
					if machine.get_transition_from(i) == state and machine.get_transition_to(i) == next:
						machine.get_transition(i).xfade_time = anim.get_transition_info(0).duration
				playback.travel(next)
				# (Godot goes there as it's next played, and the step after that shows where it starts, as the match's first does)
				for i in 3:
					if str(playback.get_current_node()) != next:
						tree.advance(0.0)
			else:
				playback.start(state)
			tree.advance(1.0 / 60.0)
			starts = looks(node)
		for i in now - tick - (1 if goes else 0):
			tree.advance(1.0 / 60.0)
		tick = now
		after = looks(node)
		if spans.is_empty() and before.is_empty():
			return true
		var on := {}   # As it would have gone on, where a loop ended since
		if (playback.get_current_play_position() < place) if not goes else (next != "" and place > 0.98):
			for what: String in before:
				on[what] = 2 * before[what] - spans[0][0][what] if before[what] is float else before[what]
		place = playback.get_current_play_position()
		started = now if goes else started
		spans = [[before, after]] if next != "" or not goes else []   # (nothing goes from what a cut leaves to there)
		if goes:
			spans.append([starts, after])
		if not on.is_empty():
			spans.append([before, on])
		at[now] = spans
		return true

	# Whether something is as it is here, or was at another tick
	func has(what: String, value: Variant, when: int) -> bool:
		return at.get(when, []).any(func(span: Array) -> bool: return between(value, span[0][what], span[1][what]))

	static func named(info: PurrAnimator._StateInfo) -> String:
		for state in STATES:
			if info.is_name(state):
				return state
		return ""

	static func looks(of: Node3D) -> Dictionary:
		var art := of.get_node("Art") as Sprite3D
		var face := of.get_node("Face") as MeshInstance3D
		var heat := of.get_node("Heat")
		return {"texture": art.texture.resource_name if art.texture != null else "none", "red": art.modulate.r, "green": art.modulate.g, "blue": art.modulate.b, "flash": (of.get_node("Flash") as Node3D).visible,
			"smile": face.get_blend_shape_value(0), "skin": (face.material_override as StandardMaterial3D).albedo_color.r, "lamp": (of.get_node("Lamp") as OmniLight3D).light_energy,
			"heat": heat.heat, "level": heat.level, "lit": heat.lit, "bone": (of.get_node("Rig") as Skeleton3D).get_bone_pose_position(0).x}

	# As Godot has it at one of two ticks, or between them
	static func between(value: Variant, a: Variant, b: Variant) -> bool:
		if value is float or value is int:
			var near := 0.02 if value is float else 1.0   # (what's rounded is a whole step apart)
			return value >= minf(a, b) - near and value <= maxf(a, b) + near
		return value == a or value == b


var twins: Array[Twin] = []
var step := -1
var until := 0
var said: PackedStringArray = []
var frames := 0
var between_ticks := 0   # In how many frames with no new tick the bone moved
var bone := 0.0
var first := {}
var at_glow := 0
var back: Array[int] = []   # The ticks to be shown again
var bare: Array = []


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true


func told(figure: Node) -> int:
	return figure.get("told") if "told" in figure else figure.get("Told")


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if current_scene == null or runner == null or runner.packet == null:
		return false
	var tick := runner.packet.tick
	if twins.is_empty():
		Session.set_time_travel(60.0)
		var scene := (load(ProjectSettings.get_setting("application/run/main_scene")) as PackedScene).instantiate()
		for name: String in ["Rested", "Plain", "Forced", "Loose"]:
			twins.append(Twin.new(current_scene.get_node(name), scene, root))
		scene.free()
		first = Twin.looks(current_scene.get_node("Loose"))
	if tick < 2:
		return false
	if step >= STEPS.size():
		return ended(runner, tick)
	frames += 1
	for twin in twins:
		var stepped := twin.follow(tick)
		var now := Twin.looks(twin.ours)
		if twin == twins[0]:
			if not stepped and now.bone != bone:
				between_ticks += 1
			bone = now.bone
		if step < 0 or twin.at.is_empty():
			continue
		for what: String in now:
			# (Rest has the green of Art alone and Jab all its colour. Godot shows the one over the other a tick longer than they blend)
			if twin.has(what, now[what], tick) or (what == "green" and twin.blended < 2):
				continue
			# (Rest's texture comes with Mix's first, and Godot plays what's left after what it goes to. It keeps that once they've
			# blended, till Mix has another, where the match shows Mix's. In the frames before that tick is over only Mix's came)
			if what == "texture" and step == TIED + 1 and now.texture == "00ff00" and twin.place < 0.51 and (twin.was[1] == "" or twin.started == tick):
				twin.its_own[tick] = true
				continue
			twin.apart[what] = twin.apart.get(what, 0) + 1
			if twin.apart[what] <= 4:
				var anim := twin.ours.get_node("PurrAnimator") as PurrAnimator
				said.append("%s, to %s, tick %d: its %s is %s, Godot's %s; %s at %.3f, %s" % [twin.ours.name, STEPS[step], tick, what, now[what],
					twin.spans.map(func(span: Array) -> Array: return [span[0][what], span[1][what]]), twin.was, anim.get_current_state_info(0).normalized_time, twin.place])
	if until == 0 or tick >= until:
		step += 1
		until = tick + TICKS + 15 - (1 if step == TIED else 0)
		if step == 1:
			at_glow = tick
		if step > 0:
			back.append_array([tick - TICKS + 2, tick - TICKS / 2, tick - 1])
		if step < STEPS.size():
			for twin in twins:
				if twin.ours.has_method("go"):
					Simulated.send_command(Callable(twin.ours, "go"), STEPS[step])
				else:
					twin.ours.callv("Ask", STEPS[step])
	return false


# All of them were shown
func ended(runner: PurrRunner, tick: int) -> bool:
	var loose := current_scene.get_node("Loose") as Node3D
	if bare.is_empty():
		for twin in twins:
			print("%s: %d frames, apart %s" % [twin.ours.name, frames, twin.apart])
			if told(twin.ours) != STEPS.size():
				return fail("%s was told %d times, not %d" % [twin.ours.name, told(twin.ours), STEPS.size()])
		if not said.is_empty():
			return fail("the figures aren't as Godot's AnimationTree has them:\n" + "\n".join(said))
		if between_ticks < frames / 2:
			return fail("the bones moved in %d of %d frames that had no new tick" % [between_ticks, frames])
		# Nothing for what has nothing of the kind, and nothing shown of what no camera sees, which is every one here
		if current_scene.get_node("Bare").get_node_or_null("PurrLooks") != null:
			return fail("Bare has a tree for the looks it hasn't")
		var sign_ := current_scene.get_node("Sign") as Node3D
		if sign_.get_node_or_null("PurrLooks") == null:
			return fail("Sign has no tree for its looks")
		bare = [(sign_.get_node("Art") as Sprite3D).modulate, tick, 0, (sign_.get_node("Rig") as Skeleton3D).get_bone_pose_position(0).x]
		return false
	if not bare.back() is String:
		return unseen(runner, tick)
	return taken_back(loose, tick)


func unseen(runner: PurrRunner, tick: int) -> bool:
	var sign_ := current_scene.get_node("Sign") as Node3D
	var shown := (sign_.get_node("Art") as Sprite3D).modulate
	var at := (sign_.get_node("Rig") as Skeleton3D).get_bone_pose_position(0).x
	bare[2] += 1
	if not Looks.shows_unseen:
		if shown != bare[0]:
			return fail("Sign, which no camera sees, had its colours played")
		if tick == bare[1] and at != bare[3]:
			return fail("Sign, which no camera sees, had its bones moved between ticks")
		bare[1] = tick
		bare[3] = at
		if bare[2] > 60:
			Looks.shows_unseen = true
			for figure: Variant in runner._looks._figures.values():
				figure.screen.on = true   # It's asked again
			bare[2] = 0
	elif bare[2] > 30:
		if shown == bare[0] or absf(1 - shown.r - at) > 0.02:
			return fail("Sign is seen, and has %s where its bone is at %f" % [shown, at])
		bare.append("seen")
		Session.pause()
		seed(7)
		back.shuffle()
		back.append(at_glow - 5)
		until = 0
	return false


# Back at other ticks, what it shows is what it did there, with what was left of the states before. Before the first Glow
# what none had set yet is as the scene has it
func taken_back(loose: Node3D, _tick: int) -> bool:
	until += 1
	if until % 10 != 0:
		return false
	var at: int = back[mini(until / 10 - 1, back.size() - 1)]
	if until / 10 <= back.size():
		Session.show_tick(at)
	if until == 10:
		return false
	at = back[until / 10 - 2]
	for twin in twins:
		var now := Twin.looks(twin.ours)
		for what: String in now:
			# (in a Deterministic tree, which of Art's two tracks puts its green at rest goes by which was left last)
			if not twin.has(what, now[what], at) and not (what == "green" and twin.tree.deterministic) and not (what == "texture" and twin.its_own.has(at)):
				return fail("%s, back at tick %d: its %s is %s, and was %s" % [twin.ours.name, at, what, now[what], twin.at[at].map(func(span: Array) -> Array: return [span[0][what], span[1][what]])])
	if until / 10 <= back.size():
		return false
	var now := Twin.looks(loose)
	if not is_equal_approx(now.heat, first.heat) or not is_equal_approx(now.lamp, first.lamp) or now.lit != first.lit or now.level != first.level:
		return fail("before Glow was played it's %s, and the scene has %s" % [now, first])
	print("ok: %d frames of four figures, %d of them between ticks, are as Godot's AnimationTree has them, and %d ticks that are shown again" % [frames, between_ticks, back.size()])
	quit(0)
	return true
