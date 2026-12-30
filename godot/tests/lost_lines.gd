extends SceneTree
## No line of simulated GDScript is lost without a word: the lowering is broken on purpose, a way at a time, and lowers
## lost_lines/gate.gd, whose comments say which break does what to a line. purrc says each line the match would be without
## (`# lost: early`, PUR0001) and each written as Purr that doesn't compile (`# wrong: misnames`, PUR0002), at that line, and
## nothing of any other. The other front ends' tests of it share tools/lost_lines.mjs.
##
## Run in a copy of the demo by tests/run.cmake (MODE=lower), headless, with `-- <lost_lines folder> <folder for what came out>
## <purrc executable> <packages folder>`.

# Each: what is wrong with the lowering, as an edit of purr_lower_ctx.gd
const BREAKS := {
	"nothing": [],
	# A kind of statement that is given up on, with no error said: a line of its own, and with all that's in it
	"early": ["\t\t\t\"while\":\n", "\t\t\t\"while\":\n\t\t\t\tcontinue\n"],
	# A list of statements that isn't gone through whole
	"skips": ["\tfor i in stmts.size():\n\t\tframe.at = i\n", "\tfor i in stmts.size() - (1 if depth == 2 and stmts.size() == 2 else 0):\n\t\tframe.at = i\n"],
	# A part of a statement that is left out of it
	"half": ["\t\t\t\tif s.else_body != null:\n", "\t\t\t\tif false:\n"],
	# A call that comes to nothing, and nobody said why
	"refused": ["\t\t\t\"expr\":\n", "\t\t\t\"expr\":\n\t\t\t\tif s.e.k == \"call\" and s.e.callee.get(\"id\", \"\") == \"fire\":\n\t\t\t\t\tcontinue\n"],
	# ...inside a line
	"gives_up": ["func _expr(e: Dictionary, target := false) -> Array:\n",
		"func _expr(e: Dictionary, target := false) -> Array:\n\tif e.k == \"call\" and e.callee.k == \"name\" and e.callee.id == \"int\":\n\t\treturn [\"\", \"\"]\n"],
	# A side of an `and` that is worked out and then left out of the line, with a call in it that does something
	"one_side": ["\t\tr = _truth(expr(e.r), true)\n", "\t\tr = _truth(expr(e.r), true)\n\t\tif op == \"&&\":\n\t\t\treturn l\n"],
	# A scene that is made and added, whose Spawn isn't written
	"unspawned": ["\t\tPurrLowerMade.after(self, s, pad, out)\n", "\t\tpass\n"],
	# Purr that doesn't compile
	"misnames": ["\"absf\": \"Abs\"", "\"absf\": \"Abz\""],
}


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 4:
		printerr("lost_lines.gd -- <lost_lines folder> <folder for what came out> <purrc executable> <packages folder>")
		quit(2)
		return
	var game := FileAccess.get_file_as_string(args[0].path_join("gate.gd")).replace("\r\n", "\n")
	var lowering: GDScript = load("res://addons/purr/build/purr_lower_ctx.gd")
	var whole := lowering.source_code.replace("\r\n", "\n")
	var failed := 0
	for name: String in BREAKS:
		var edit: Array = BREAKS[name]
		if not edit.is_empty() and whole.count(edit[0]) != 1:
			failed += 1
			printerr("FAIL %s breaks the lowering at `%s`, which is there %d times. Name another place in the test." % [name, edit[0].strip_edges(), whole.count(edit[0])])
			continue
		lowering.source_code = whole if edit.is_empty() else whole.replace(edit[0], edit[1])
		if lowering.reload() != OK:
			failed += 1
			printerr("FAIL %s: the lowering doesn't compile with that edit" % name)
			continue
		var want := _wanted(game, name)
		var said := _said(game, args[1].path_join(name), args[2], args[3], want)
		if said == want and want.is_empty() == edit.is_empty():
			print("ok   %s: %s" % [name, "no error" if want.is_empty() else ", ".join(want)])
		else:
			failed += 1
			printerr("FAIL %s: purrc should say %s, and says %s" % [name, want, said])
	quit(1 if failed else 0)


# What the game's comments say of `name`: `PUR0001 gate.gd:12`, or `gate.gd:12:9` where one says a column (`one_side:9`)
func _wanted(game: String, name: String) -> PackedStringArray:
	var out := PackedStringArray()
	var lines := game.split("\n")
	for i in lines.size():
		for of in [["# lost: ", "PUR0001"], ["# wrong: ", "PUR0002"]]:
			for said in (lines[i].get_slice(of[0], 1).split(", ") if of[0] in lines[i] else PackedStringArray()):
				if said.get_slice(":", 0) == name:
					out.append("%s gate.gd:%d%s" % [of[1], i + 1, said.trim_prefix(name)])
	out.sort()
	return out


# ...and what purrc says of the game as it's lowered now, with the column where `want` has the place with one
func _said(game: String, folder: String, purrc: String, packages: String, want: PackedStringArray) -> PackedStringArray:
	var out := PackedStringArray()
	var lower := PurrLower.new()
	lower.scene_reader = func(_path: String) -> Dictionary: return {"class": "Gate", "scale": Vector3.ONE}
	lower.lower([{"path": "res://gate.gd", "text": game}], [], {}, "Gate")
	for e in lower.errors:
		out.append("%s gate.gd:%d (%s)" % [e.code, e.line, e.message])
	DirAccess.make_dir_recursive_absolute(folder)
	var purr := folder.path_join("game.purr")
	_write(purr, lower.text)
	_write(purr + ".map", PurrLineMap.text(lower.lines, lower.host_names(), lower.nothing))
	var output := []
	OS.execute(purrc, ["--schedule", purr, "--packages", packages, "--messages", "json"], output, true)
	for line in str(output[0]).replace("\r", "").split("\n"):
		if not line.begins_with("{\"event\""):
			continue
		var event: Dictionary = JSON.parse_string(line)
		if event.event == "message" and event.severity == "error":
			var place := "%s %s:%d" % [event.get("code", "no code"), str(event.get("file", "")).get_file(), event.get("line", 0)]
			var exact := "%s:%d" % [place, event.get("column", 0)]
			out.append(exact if exact in want else place)
	out.sort()
	return out


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
