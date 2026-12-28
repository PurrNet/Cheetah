## The game's schedule as purr writes it with each build and each check (res://.godot/purr/schedule.json), in the
## script's own names, each with its place: what the Schedule window lists, where the profiler's rows are, and the hints
## of what a line costs its function.
class_name PurrSchedule
extends RefCounted

const FILE := "res://.godot/purr/schedule.json"
const FORMAT := 1
## What the C# analyzer is handed of the last build, in an IDE and in each compile (csharp/PurrNet.Cheetah.Godot.props)
const IDE := "res://.godot/purr/ide/PurrNet.Cheetah.schedule.txt"


## The systems a tick runs, in order, each {stage, name (its script's: `Player._step`), purr (purr's name), how ("(per
## entity)"), package (a package's or the build's own, not the game's), path, line (res://, or "" and 0), lines}; and
## what follows them (views, event handlers, loops), each {title, lines}. A line is {text, path, line}: the place of the
## first name or line it says. {} with no build.
static func of(file := FILE) -> Dictionary:
	var made := read(file)
	if made.is_empty():
		return {}
	var out := {"summary": "", "systems": [], "sections": []}
	var into: Array = []
	for line: Dictionary in made.lines:
		var text := "".join(line.spans.map(func(s: Dictionary) -> String: return s.text)).strip_edges(false, true)
		if text == "":
			continue
		if line.has("system"):
			var system: Dictionary = made.systems[int(line.system)]
			into = []
			out.systems.append({"stage": int(line.stage), "name": system.name, "purr": system.purr, "how": system.kind,
				"package": not system.has("file"), "path": path(system), "line": int(system.get("line", 0)), "lines": into})
		elif text.begins_with(" "):
			var placed: Array = line.spans.filter(func(s: Dictionary) -> bool: return s.has("file"))
			into.append({"text": text.strip_edges(), "path": path(placed[0]) if placed else "", "line": int(placed[0].line) if placed else 0})
		elif out.summary == "":
			out.summary = text
		elif text.ends_with(":"):
			into = []
			out.sections.append({"title": text.trim_suffix(":"), "lines": into})
		# what's left explains the list: the window says it in its tooltip
	return out


## Where each system and view is written now, by its name: {path, line}
static func places(file := FILE) -> Dictionary:
	var out := {}
	for system: Dictionary in read(file).get("systems", []):
		if system.has("file"):
			out[system.name] = {"path": path(system), "line": int(system.line)}
	return out


## What the schedule read as `made` keeps on one thread for a line of a script, as PurrBuild has it (`hints`)
static func hints(made: Dictionary) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	for hint: Dictionary in made.get("hints", []):
		if hint.asked:   # the others the compile of the C# said already
			out.append({"file": path(hint), "line": int(hint.get("line", 0)), "col": int(hint.get("column", 1)), "severity": "hint",
				"code": hint.id, "message": hint.message, "notes": []})
	return out


## Writes the C# analyzer's file from the schedule read as `made`, as Unity's package does (Editor/PurrIde.cs): a line a
## system with what keeps it on one thread, and one a use of a reference nothing tested, as purr wrote it. Left alone
## where it says the same
static func write_ide(made: Dictionary) -> void:
	if made.is_empty():
		return
	var text := ""
	for system: Dictionary in made.systems:
		if system.kind != "(a view)":
			text += "%s\t%s\n" % [system.purr, system.threads]
	for use: Dictionary in made.get("untested", []):
		if use.has("ide"):
			text += str(use.ide) + "\n"
	if FileAccess.file_exists(IDE) and FileAccess.get_file_as_string(IDE) == text:
		return
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(IDE.get_base_dir()))
	var out := FileAccess.open(IDE, FileAccess.WRITE)
	if out:
		out.store_string(text)


## The file as it is, or {} for none, or one of another purr than this addon's
static func read(file := FILE) -> Dictionary:
	if not FileAccess.file_exists(file):
		return {}
	var made = JSON.parse_string(FileAccess.get_file_as_string(file))
	return made if made is Dictionary and int(made.get("format", 0)) == FORMAT else {}


## A place's file by its res:// path where it's the project's
static func path(place: Dictionary) -> String:
	return PurrLineMap.res_path(place.file) if place.has("file") else ""
