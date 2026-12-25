## The Schedule window's data (purr_schedule.gd), of the built playground: every system of the schedule purr wrote, the
## Player's tick named as its script has it and placed at its line, and the packages' told apart from the game's. And the
## hint of a line that keeps a function on one thread, said by a check.
extends SceneTree


func _initialize() -> void:
	var failure := _check()
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)


func _check() -> String:
	if not PurrSchedule.of("res://no_such_build/schedule.json").is_empty():
		return "FAIL: a project with no build has a schedule"
	var schedule := PurrSchedule.of()
	var made := PurrSchedule.read()
	var texts: Array = made.get("lines", []).map(func(l: Dictionary) -> String: return "".join(l.spans.map(func(s: Dictionary) -> String: return s.text)))
	var stages := 0
	for line: String in texts:
		stages += int(line.begins_with("stage "))
	if stages == 0 or schedule.get("systems", []).size() != stages:
		return "FAIL: %d systems read of the schedule's %d" % [schedule.get("systems", []).size(), stages]
	var line := 0
	var lines := FileAccess.get_file_as_string("res://player.gd").split("\n")
	for i in lines.size():
		if lines[i].begins_with("func _step("):
			line = i + 1
	var mine: Array = schedule.systems.filter(func(s: Dictionary) -> bool: return s.name == "Player._step")
	if mine.size() != 1 or mine[0].path != "res://player.gd" or mine[0].line != line or mine[0].package:
		return "FAIL: Player._step should be the game's, at res://player.gd:%d: %s" % [line, mine]
	if not mine[0].lines.any(func(l: Dictionary) -> bool: return l.text.begins_with("writes ")):
		return "FAIL: Player._step says nothing it writes: %s" % [mine[0].lines]
	for s in schedule.systems:
		if s.purr.begins_with("Box2D.") and not s.package:
			return "FAIL: %s is a package's, not the game's" % s.purr
	if not schedule.sections.any(func(s: Dictionary) -> bool: return s.title.begins_with("Event handlers") and not s.lines.is_empty()):
		return "FAIL: no event handlers among %s" % [schedule.sections.map(func(s: Dictionary) -> String: return s.title)]
	var headings := 0
	for l: String in texts:
		headings += int(l.strip_edges(false, true).ends_with(":") and not l.begins_with(" "))
	if schedule.sections.size() != headings:
		return "FAIL: %d sections read of the schedule's %d" % [schedule.sections.size(), headings]
	# In the scripts' names throughout, as Unity has C#'s, and a line opens what it names
	for l: String in texts:
		if l.contains("Player__step"):
			return "FAIL: the schedule has purr's name of Player._step: %s" % l
	if not mine[0].lines.any(func(l: Dictionary) -> bool: return l.path.begins_with("res://") and l.line > 0):
		return "FAIL: no line of Player._step's opens anything: %s" % [mine[0].lines]
	if PurrSchedule.places().get("Player._step", {}) != {"path": "res://player.gd", "line": line}:
		return "FAIL: Player._step isn't placed at player.gd:%d: %s" % [line, PurrSchedule.places().get("Player._step")]
	var wrong := _hinted()
	if wrong != "":
		return wrong
	print("--- schedule: %d systems, %d of the game's, Player._step at player.gd:%d" % [
		stages, schedule.systems.filter(func(s: Dictionary) -> bool: return not s.package).size(), line])
	return ""


# A line that keeps its function on one thread is a hint at it, in GDScript's words, as the script is saved, and no
# diagnostic: nothing is wrong. Here a player changes another's list
func _hinted() -> String:
	var was := FileAccess.get_file_as_string("res://player.gd")
	var text := was.replace("var home := Vector2.ZERO", "var home := Vector2.ZERO\nvar rival: Player\nvar bumps: Array[int] = []") \
		.replace("\tmove_and_slide()", "\tmove_and_slide()\n\tif rival:\n\t\trival.bumped(number)") \
		+ "\n\nfunc bumped(by: int) -> void:\n\tbumps.append(by)\n"
	_write(text)
	var build := PurrBuild.new()
	var built := build.run(false)
	var schedule := PurrSchedule.of()
	_write(was)
	var said := (build.diagnostics + build.hints).map(PurrDock.line_of)
	if not built or not build.diagnostics.is_empty() or build.hints.size() != 1:
		return "FAIL: a check of a player that changes another's list should give one hint alone: %s" % [said]
	var hint: Dictionary = build.hints[0]
	var line := text.substr(0, text.find("rival.bumped(")).count("\n") + 1
	if hint.code != "PGD0186" or hint.severity != "hint" or hint.file != "res://player.gd" or hint.line != line:
		return "FAIL: the hint should be PGD0186 at player.gd:%d: %s" % [line, said]
	if not hint.message.contains("Player._step") or not hint.message.contains("signal"):
		return "FAIL: the hint should name Player._step and what to write: %s" % hint.message
	if not schedule.systems.any(func(s: Dictionary) -> bool: return s.name == "Player._step" and not s.lines.is_empty()):
		return "FAIL: the check left no schedule"
	return ""


func _write(text: String) -> void:
	var file := FileAccess.open("res://player.gd", FileAccess.WRITE)
	file.store_string(text)
	file.close()
