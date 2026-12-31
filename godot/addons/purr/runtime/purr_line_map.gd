## game.purr.map: where each line of the lowered game came from in the scripts, written beside game.purr. purr reads it
## for all it says itself; this writes the GDScript lowering's, and reads one for a problem
## the addon finds in the lowered game on its own.
class_name PurrLineMap
extends RefCounted

var _at := PackedInt32Array()   # game.purr's lines that have an entry, in order
var _from: Array[Dictionary] = []


## The map's text: a line for each line of game.purr a script's line became, `purr line<TAB>path<TAB>line<TAB>column`
## (the script's path as this machine has it; the column 1 but for a lost call's), one with no path where the lowering's own code begins, and a
## `name<TAB>Purr's<TAB>GDScript's` line for each function purr may name, then `nothing<TAB>path<TAB>line<TAB>column<TAB>why`
## for each statement that gave no Purr (PurrLower.nothing)
static func text(lines: Array, names := {}, nothing: Array = []) -> String:
	var out := PackedStringArray(["host\tgodot"])
	var paths := {}
	var scripts := false   # whether the line before came from one
	for i in lines.size():
		var from: Dictionary = lines[i]
		var file: String = from.get("file", "")
		var line: int = from.get("line", 0)
		if file == "" or line <= 0:
			if scripts:
				out.append("%d\t\t0\t0" % (i + 1))
			scripts = false
			continue
		scripts = true
		if not paths.has(file):
			paths[file] = ProjectSettings.globalize_path(file).replace("\\", "/")
		out.append("%d\t%s\t%d\t%d" % [i + 1, paths[file], line, from.get("col", 1)])
	for purr: String in names:
		out.append("name\t%s\t%s" % [purr, names[purr]])
	var said := {}   # a function copied for a child class is lowered again
	for s: Dictionary in nothing:
		var row := "nothing\t%s\t%d\t%d\t%s" % [ProjectSettings.globalize_path(s.file).replace("\\", "/"), s.line, s.col, s.why]
		if not said.has(row):
			said[row] = true
			out.append(row)
	return "\n".join(out) + "\n"


## The map in `file`: one that places nothing where there is none
static func read(file: String) -> PurrLineMap:
	var map := PurrLineMap.new()
	if not FileAccess.file_exists(file):
		return map
	for entry in FileAccess.get_file_as_string(file).split("\n", false):
		var parts := entry.split("\t")
		if parts.size() < 4 or not parts[0].is_valid_int():   # a `host` or a `name` line places nothing
			continue
		map._at.append(int(parts[0]))
		map._from.append({"file": res_path(parts[1]), "line": int(parts[2]), "col": int(parts[3])})
	return map


## Where a line of game.purr came from, {file, line, col}: its own entry, or the nearest before it, as purr has it. {}
## where no script wrote it
func at(line: int) -> Dictionary:
	var i := _at.bsearch(line, false) - 1   # after the last of its line
	return _from[i] if i >= 0 and _from[i].file != "" else {}


## A file as every diagnostic names one: `res://ball.gd` for a file of the project, whether purr said it from the folder
## it ran in (`ball.gd`) or whole (`D:/game/ball.gd`); a file outside it, whole
static func res_path(file: String) -> String:
	var f := file.replace("\\", "/")
	if f == "" or f.begins_with("res://"):
		return f
	var root := ProjectSettings.globalize_path("res://").replace("\\", "/")
	if not root.ends_with("/"):
		root += "/"
	var windows := OS.get_name() == "Windows"
	if (f.to_lower() if windows else f).begins_with(root.to_lower() if windows else root):
		return "res://" + f.substr(root.length())
	# Godot runs a project in its folder, purr in Godot's
	if f.is_relative_path() and FileAccess.file_exists("res://" + f.simplify_path()):
		return "res://" + f.simplify_path()
	return f
