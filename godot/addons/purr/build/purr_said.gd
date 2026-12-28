## What purr says, run by the addon: purr and purr-cs write what they find as JSON, one object a line
## (`--messages json`), so no text of theirs is read for its words.
@tool
extends RefCounted

const Program := preload("res://addons/purr/build/purr_program.gd")


## Runs one of them (purrc too) and waits: {code, messages, reads, output, why}. `code` is -1 where it couldn't start, and
## `why` the system's reason. `messages` holds each error and warning as it was said, `reads` what a change to makes the result
## old, and `output` is all of it as a terminal shows it. No Godot scene or editor call: safe on a worker thread.
static func run(exe: String, args: PackedStringArray) -> Dictionary:
	var ran := Program.run(exe, args + PackedStringArray(["--messages", "json"]))
	var said := read(ran.code, ran.output)
	said.why = ran.why
	return said


## " (<why>)" where a program couldn't start and the system said why, to go after its name
static func because(why: String) -> String:
	return " (%s)" % why if why != "" else ""


static func read(code: int, text: String) -> Dictionary:
	var messages: Array[Dictionary] = []
	var reads := []
	var output := ""
	for raw in text.split("\n"):
		var line := raw.trim_suffix("\r")
		var said: Variant = JSON.parse_string(line) if line.begins_with("{\"event\":") else null
		if not said is Dictionary:
			output += line + "\n"   # its answer, or what a crash or `dotnet` itself printed
		elif said.event == "message":
			output += str(said.get("shown", "")) + "\n"
			if said.severity != "info":
				messages.append(said)
		elif said.event == "end":
			reads = said.get("reads", [])
	return {"code": code, "messages": messages, "reads": reads, "output": output.strip_edges(false, true)}


## A message as every diagnostic of the addon is (PurrBuild.diagnostics). `gdscript`: of a game lowered from scripts, whose
## lines no script has are of a setting or a scene
static func problem(said: Dictionary, gdscript: bool) -> Dictionary:
	var file := str(said.get("file", ""))
	var d := {"file": PurrLineMap.res_path(file), "line": int(said.get("line", 0)), "col": int(said.get("column", 0)),
		"severity": said.severity, "code": str(said.get("code", "")), "message": str(said.text),
		"notes": Array(said.get("notes", []))}
	if file == "":
		d.message = "Purr: " + d.message
	if said.has("purr"):
		d.notes.append("in the generated Purr (%s:%d:%d)" % [PurrLineMap.res_path(said.purr.file), int(said.purr.get("line", 0)), int(said.purr.get("column", 0))])
	elif d.file == PurrBuild.SOURCE.path_join(PurrBuild.GAME) and gdscript:
		if d.line == 2 or "hostMigration" in d.message or "settings" in d.message:
			d.notes.append("in Project Settings > Cheetah. Fix the setting and build again.")
		else:
			d.notes.append("in code generated from the main scene or the Input Map. Change them and build again. If it stays, report it as an addon bug.")
	return d
