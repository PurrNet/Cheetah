## The Godot side of hosts/gdscript.mjs: reads a list of programs, runs each as the plain GDScript it is, or lowers each
## to Purr, and writes what came of it.
##   godot --headless --path <project with the addon> --script res://gdscript.gd -- <run|lower> <in.json> <out.json>
## in: [{name, source}]; out of `run`: {name: [line, ...] or {error}}; out of `lower`: {said: {name: {refused} or {crash}},
## purr, map, order}, the Purr one game of all that were accepted.
extends SceneTree


# What Godot prints and what it says went wrong, kept instead of read from its output
class Heard extends Logger:
	var lines := PackedStringArray()
	var wrong := PackedStringArray()

	func _log_message(message: String, error: bool) -> void:
		if not error:
			lines.append(message.trim_suffix("\n"))

	func _log_error(_function: String, file: String, line: int, code: String, rationale: String, _notify: bool, type: int, _traces: Array[ScriptBacktrace]) -> void:
		if type != ERROR_TYPE_WARNING:
			wrong.append("%s (%s:%d)" % [rationale if rationale != "" else code, file.get_file(), line])

	func take() -> Array:
		var had := [Array(lines), Array(wrong)]
		lines.clear()
		wrong.clear()
		return had


var heard := Heard.new()


func _initialize() -> void:
	await process_frame   # the root is in the tree from here on
	set_meta(&"_purr_looked", true)   # (this project has no plugin on purpose, which the first simulated node in the tree would say)
	var args := OS.get_cmdline_user_args()
	var list: Array = JSON.parse_string(FileAccess.get_file_as_string(args[1]))
	OS.add_logger(heard)
	var out: Dictionary = await _run(list) if args[0] == "run" else _lower(list)
	OS.remove_logger(heard)
	var f := FileAccess.open(args[2], FileAccess.WRITE)
	f.store_string(JSON.stringify(out))
	f.close()
	quit()


# How many ticks a program answers in: its own, and two more for one that waits
func _turns(program: Dictionary) -> int:
	return 3 if program.source.contains("await ") else 1


# A program as a simulated script. Each has ticks of its own to answer in, so no two write at once
func _script(program: Dictionary, turn: int) -> String:
	var source: String = program.source
	if not source.contains("func go("):
		source = "func go() -> void:\n" + "\n".join(Array(source.strip_edges(false).split("\n")).map(func(l: String) -> String: return "\t" + l)) + "\n"
	return "class_name %s\nextends SimulatedIdentity\nvar same_answers_turn := 0\n%s\n#@simulate\nfunc _same_answers(_delta: float) -> void:\n\tsame_answers_turn += 1\n\tif same_answers_turn == %d:\n\t\tprint(\"@@%s\")\n\t\tgo()\n" % [program.name, source, turn, program.name]


func _run(list: Array) -> Dictionary:
	var out := {}
	for program: Dictionary in list:
		var script := GDScript.new()
		script.source_code = _script(program, 1).replace("class_name %s\n" % program.name, "\n")
		heard.take()
		if script.reload() == OK:
			var node: Node = script.new()
			if _turns(program) > 1:
				root.add_child(node)
			node.call("go")
			for turn in _turns(program) - 1:
				await physics_frame
			node.free()
		var said := heard.take()
		out[program.name] = {"error": "; ".join(said[1])} if not said[1].is_empty() else said[0]
	return out


func _lower(list: Array) -> Dictionary:
	var out := {"said": {}, "purr": "", "map": "", "order": []}
	var scripts := []
	var turn := 1
	for program: Dictionary in list:
		var one := {"path": "res://%s.gd" % program.name, "text": _script(program, turn)}
		var lower := PurrLower.new()
		heard.take()
		lower.lower([one], [], {}, "Same")
		var said := heard.take()
		if not said[1].is_empty():
			out.said[program.name] = {"crash": "; ".join(said[1])}
		elif not lower.errors.is_empty():
			out.said[program.name] = {"refused": lower.errors.map(func(e: Dictionary) -> Dictionary: return {"code": e.code, "message": "%d:%d %s" % [e.line, e.col, e.message]})}
		else:
			scripts.append(one)
			turn += _turns(program)
			out.order.append(program.name)
	var game := PurrLower.new()
	game.lower(scripts, [], {}, "Same")
	var wrong: Array = heard.take()[1] + game.errors.map(func(e: Dictionary) -> String: return "%s:%d %s %s" % [e.file, e.line, e.code, e.message])
	if not wrong.is_empty():
		out["together"] = wrong
	# What the file says about its plain values is its last line, after what is added here too
	var end := game.text.rfind("\n// plain values: ")
	var last := game.text.substr(end) if end >= 0 else ""
	out.purr = game.text.trim_suffix(last) + "\nevent(EarlySpawned) Same_answers(with Main)\n{\n%s}\n" % "".join(out.order.map(func(name: String) -> String: return "    Spawn(%s { });\n" % name)) + last
	out.map = PurrLineMap.text(game.lines, game.host_names())
	return out
