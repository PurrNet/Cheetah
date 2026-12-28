## ask.gd of a C# game (Asks.cs.in, which asks): plays the scene until it is done, and holds what was said as each change
## of the match's animator by plain C# was refused: once each.
##   godot --headless --path <project> --script res://tests/animator/ask_csharp.gd
extends SceneTree

var heard := Heard.new()
var frames := 0


class Heard extends Logger:
	var errors: Array[String] = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		errors.append(code + rationale)


func _initialize() -> void:
	OS.add_logger(heard)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var asks := current_scene.get_node_or_null("Asks") if current_scene else null
	if asks == null:
		return false
	frames += 1
	var wrong: String = asks.get("Wrong")
	if wrong == "" and not asks.get("Done"):
		if frames < 3000:
			return false
		wrong = "it never came to run"
	if wrong == "" and int(asks.get("Blended")) <= 5:
		wrong = "blended for %d frames" % int(asks.get("Blended"))
	var said := heard.errors.filter(func(e: String) -> bool: return e.contains("PurrAnimator"))
	if wrong == "" and (said.size() != 3 or not said[0].contains("can't call SetFloat on Asked's PurrAnimator") or not said[0].contains("[Command]")):
		wrong = "each change is said once: %s" % [said]
	if wrong != "":
		printerr("FAIL: " + wrong)
	else:
		print("passed: a match's animator answers plain C#")
	quit(0 if wrong == "" else 1)
	return false
