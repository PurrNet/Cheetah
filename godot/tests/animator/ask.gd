## What this machine's own code asks of a match's animator (PurrAnimator, runtime/animator_shown.gd): it reads what the
## match shows this frame, which the extension and the web's GDScript give alike, and what it would change is left as the
## match has it and said once.
##   godot --headless --path <project> --script res://tests/animator/ask.gd
extends SceneTree

const FIELDS := ["speed", "applyRootMotion", "values", "weights", "shownStates", "shownTransitions", "parameterHashes",
	"layerNames", "states"]


# Replay the live packet through the HTML5 view adapter without a JavaScriptBridge.
class Web extends PurrWebSimulation:
	var raw: PackedByteArray

	func view() -> PackedByteArray:
		return raw

	func status() -> Dictionary:
		return {}


class Heard extends Logger:
	var errors: Array[String] = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		errors.append(code + rationale)


var heard := Heard.new()
var failed := false
var last_tick := -1
var changed := false
var blended := 0


func check(good: bool, what: String) -> void:
	if not good:
		printerr("FAIL: " + what)
		failed = true


func _initialize() -> void:
	OS.add_logger(heard)
	# Outside a match the settings are what they were set to
	var alone := PurrAnimator.new()
	alone.speed = 3.0
	alone.set_float("Speed", 1.0)
	check(alone.speed == 3.0 and not alone.is_initialized and alone.layer_count == 0 and alone.get_float("Speed") == 0.0,
		"an animator no match has holds its own settings, and nothing plays")
	alone.free()
	check(heard.errors.is_empty(), "an animator no match has refuses nothing: %s" % [heard.errors])
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func same_on_web(runner: PurrRunner, asked: Asked) -> void:
	var web := Web.new()
	web._running = true
	web._schema = runner.schema
	web.raw = runner.simulation.view()
	web.view_step()
	var type := runner.schema.type_named("Animator.Animated")
	for field in FIELDS:
		var here = runner.simulation._shown_field(asked.entity.birth, asked.entity.lineage, type, field)
		var there = web._shown_field(asked.entity.birth, asked.entity.lineage, type, field)
		check(here.size() == 1 and here == there, "%s is %s on the web and %s here" % [field, there, here])
	check(web._shown_field(1, 1, type, "speed").is_empty(), "the web shows an entity that isn't there")
	check(runner.simulation._shown_field(1, 1, type, "speed").is_empty(), "the extension shows an entity that isn't there")
	web.free()


func ask(anim: PurrAnimator) -> void:
	check(anim.is_initialized, "the match shows it")
	check(anim.layer_count == 1 and anim.get_layer_index(anim.get_layer_name(0)) == 0 and anim.get_layer_name(0) != ""
		and anim.get_layer_index("Nothing") == -1 and anim.get_layer_name(1) == "", "its layer, by number and by name")
	check(anim.get_layer_weight(0) == 1.0 and anim.get_layer_weight(1) == 0.0, "its layer's weight")
	check(anim.parameter_count == 1 and anim.get_float("Speed") == 2.5 and anim.get_integer("Speed") == 2 and anim.get_bool("Speed")
		and anim.get_float(PurrAnimator.string_to_hash("Speed")) == 2.5 and anim.get_float("Nothing") == 0.0, "its parameter")
	check(anim.speed == 0.5 and not anim.apply_root_motion, "its settings as the match has them, not speed %s and apply_root_motion %s" % [anim.speed, anim.apply_root_motion])
	check(anim.has_state(0, "Walk") and anim.has_state(0, "Base.Run") and anim.has_state(0, PurrAnimator.string_to_hash("Run"))
		and not anim.has_state(0, "Fly") and not anim.has_state(1, "Walk"), "its states")


func change(anim: PurrAnimator) -> void:
	heard.errors.clear()
	for i in 2:
		anim.set_float("Speed", 9.0)
		anim.speed = 9.0
		anim.play("Walk")
		anim.set_ik_position("Hand", Vector3.ONE)
	check(heard.errors.size() == 4, "each change is said once: %s" % [heard.errors])
	for i in heard.errors.size():
		var what: String = ["call set_float", "set speed", "call play", "call set_ik_position"][i]
		check(heard.errors[i].contains("can't %s on Asked's PurrAnimator" % what) and heard.errors[i].contains("send a command" if i < 3 else "skeleton modifier"), heard.errors[i])
	check(anim.speed == 0.5 and anim.get_float("Speed") == 2.5, "what was refused changed nothing")


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet or runner.packet.tick <= last_tick:
		return false
	last_tick = runner.packet.tick
	var asked := current_scene.get_node("Asked") as Asked
	# At its first tick a frame is still between the scene's speed and the one the match set
	if asked == null or not asked.alive or asked.ticks < 2:
		if last_tick >= 200:
			check(false, "the match never showed Asked")
			quit(1)
		return false
	var anim := asked.get_node("PurrAnimator") as PurrAnimator
	ask(anim)
	same_on_web(runner, asked)
	var now := anim.get_current_state_info()
	var next := anim.get_next_state_info()
	var going := anim.get_transition_info()
	if asked.ticks < 30:
		check(now.is_name("Walk") and now.is_name("Base.Walk") and not anim.is_in_transition() and next.short_name_hash == 0
			and going.duration == 0.0, "walks at tick %d" % asked.ticks)
		check(is_equal_approx(now.length, 1.0) and now.normalized_time > 0.0 and now.normalized_time < 0.3, "...%f through it" % now.normalized_time)
		if asked.ticks > 10 and not changed:
			changed = true
			change(anim)
	elif anim.is_in_transition():
		blended += 1
		check(now.is_name("Walk") and next.is_name("Run") and is_equal_approx(going.duration, 0.5) and going.normalized_time < 1.0,
			"blends from one to the other at tick %d" % asked.ticks)
	elif now.is_name("Run"):
		check(changed and blended > 5, "blended for %d frames" % blended)
		if not failed:
			print("passed: a match's animator answers this machine's code, %d frames of it blending" % blended)
			quit(0)
	check(asked.ticks < 150, "it never came to run")
	if failed:
		quit(1)
	return false
