## Make Simulated: turns ordinary GDScript into simulated scripts, as text. It writes no file: `port` leaves what each script
## would be in `texts`, what to look at in `notes`, and what it left for the developer in `left`.
##
## What a script still needs is the build's own answer: the scripts are lowered as they stand, each problem that has one
## certain fix is fixed, and they are lowered again until nothing changes. Nothing is guessed: a problem with no certain fix
## is left, in the build's words.
@tool
extends RefCounted

## What a script extends, and the simulated class in its place
const BASES := {"Node3D": "SimulatedIdentity", "Node2D": "SimulatedIdentity2D", "RigidBody3D": "SimulatedRigidBody3D",
	"RigidBody2D": "SimulatedRigidBody2D", "CharacterBody3D": "SimulatedCharacterBody3D", "CharacterBody2D": "SimulatedCharacterBody2D",
	"AnimatableBody3D": "SimulatedAnimatableBody3D", "AnimatableBody2D": "SimulatedAnimatableBody2D",
	"VehicleBody3D": "SimulatedVehicleBody3D", "Area3D": "SimulatedArea3D", "Area2D": "SimulatedArea2D"}
const BODY_SIGNALS := ["body_entered", "body_exited", "area_entered", "area_exited"]
## The `@onready` nodes the match has, so their fields keep their names: Godot's own agent too, which the match's is put in the place of
const MATCH_NODES := ["VehicleWheel3D", "PurrCar", "CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "RayCast3D", "RayCast2D", "PurrNavigationAgent3D", "NavigationAgent3D",
	"NavigationObstacle3D", "NavigationRegion3D", "NavigationLink3D", "TileMapLayer"]
## ...and those of them that need no type, as their scene says what they are
const MATCH_KINDS := ["RayCast3D", "RayCast2D", "NavigationObstacle3D", "NavigationRegion3D", "NavigationLink3D", "TileMapLayer"]
## Godot's calls that move the node they are on
const MOVES := ["rotate", "rotate_x", "rotate_y", "rotate_z", "rotate_object_local", "translate", "translate_object_local", "global_translate",
	"global_rotate", "look_at", "look_at_from_position", "move_local_x", "move_local_y", "set_position", "set_rotation", "set_global_position"]
const ASSIGNS := ["=", "+=", "-=", "*=", "/=", "%=", "**=", "&=", "|=", "^=", "<<=", ">>="]
const PASSES := 60   # More than any script needs: each pass fixes something, or the port is done

## Every script of the project by its path, as it would be
var texts := {}
## The scenes' texts by path: what a signal connected in the editor calls isn't renamed
var scenes := {}
## What a node that a script names is in the scenes (PurrBuild._kind_in_scenes)
var kind_finder: Callable
## Given every script's text by path, lowers them: a PurrLower (PurrBuild.lower_texts)
var lowering: Callable
## The scripts the port took in, by path: why each is there, "" for one that was chosen
var ported := {}
## [{path, why}]: what was chosen and stays as it is
var skipped: Array[Dictionary] = []
## [{path, line, text}]: what now runs elsewhere, or under another name
var notes: Array[Dictionary] = []
## [{path, line, code, text}]: what is still to do by hand
var left: Array[Dictionary] = []

var _before := {}
var _crlf := {}
var _headers := {}
var _names := {}       # class name: path
var _tokens := {}      # as PurrGDParser.read keeps them
var _read := {}        # a text's parts (_parts)
var _refused := {}     # "old>new": why a name stayed
var _nodes := {}       # a field that got its `_` here: its type
var _said := {}


## `chosen`: the scripts the developer named, by path. `found`: those found in a folder, of which one that only shows things
## stays plain
func port(all: Dictionary, chosen: PackedStringArray, found := PackedStringArray()) -> void:
	_before = all.duplicate()
	for path: String in all:
		var text: String = all[path]
		_crlf[path] = text.contains("\r\n")
		texts[path] = text.replace("\r\n", "\n")
		_headers[path] = PurrGDParser.read_header(texts[path])
		if _headers[path].name != "":
			_names[_headers[path].name] = path
	var known := _problems(lowering.call(texts))
	_choose(chosen, false)
	_choose(found, true)
	if not ported.is_empty():
		_port(known)
	for path in texts:
		if texts[path] == all[path].replace("\r\n", "\n"):
			texts[path] = all[path]
		elif _crlf[path]:
			texts[path] = texts[path].replace("\n", "\r\n")


func _port(known: Array) -> void:
	for path in ported:
		_extend(path)
	for path in ported:
		_own_nodes(path)
	for path in ported:
		_open_ready(path)
	for path in ported:
		_start_places(path)
	for path in ported:
		_physics_process(path)
	var lower: Object = null
	for i in PASSES:
		lower = lowering.call(texts)
		if not _fix(lower):
			break
	_leave(lower, known)


## The scripts that would change, by path
func changed() -> PackedStringArray:
	var out := PackedStringArray()
	for path: String in texts:
		if texts[path] != _before[path]:
			out.append(path)
	return out


func before(path: String) -> String:
	return _before[path]


## A port of the project's scripts and folders at `paths`: read, ported and not written (`write`)
static func of_project(paths: PackedStringArray) -> RefCounted:
	var port := new()
	var build := PurrBuild.new()
	var all := {}
	var files := []
	build._gd_files("res://", files)
	for file: Dictionary in files:
		all[file.path] = file.text
	var found := []
	PurrBuild._scene_files("res://", found)
	for scene: String in found:
		port.scenes[scene] = FileAccess.get_file_as_string(scene).replace("\r\n", "\n")
	if not build.shared.discover().is_empty() and build.begin(false):
		build.check_libraries()   # What the scripts may use of the project's .purr libraries
	port.lowering = build.lower_texts
	port.kind_finder = build._kind_in_scenes
	var chosen := PackedStringArray()
	var in_folders := PackedStringArray()
	for path in paths:
		if DirAccess.dir_exists_absolute(path):
			for script: String in all:
				if script.begins_with(path.trim_suffix("/") + "/"):
					in_folders.append(script)
		elif all.has(path):
			chosen.append(path)
		elif path.get_extension() == "cs":
			port.skipped.append({"path": path, "why": "Make Simulated reads GDScript. In C#, see the page on moving a game to Cheetah."})
		elif path.get_extension() == "gd":
			port.skipped.append({"path": path, "why": "It isn't a script of the project's own."})
	port.port(all, chosen, in_folders)
	return port


## Writes what changed. A script that is another on the disk than the one that was ported isn't written: those are given back
func write() -> PackedStringArray:
	var other := PackedStringArray()
	for path in changed():
		if not FileAccess.file_exists(path) or FileAccess.get_file_as_string(path) != _before[path]:
			other.append(path)
			continue
		var file := FileAccess.open(path, FileAccess.WRITE)
		if file == null or not file.store_string(texts[path]):
			other.append(path)
	return other


## What a script's change is, line by line: [[" ", "-" or "+", the line]], with `around` lines about each change and ["@", its
## line's number] where some are left out
func diff(path: String, around := 2) -> Array:
	var old: PackedStringArray = (_before[path] as String).replace("\r\n", "\n").split("\n")
	var new: PackedStringArray = (texts[path] as String).replace("\r\n", "\n").split("\n")
	var top := 0
	while top < old.size() and top < new.size() and old[top] == new[top]:
		top += 1
	var end := 0
	while end < old.size() - top and end < new.size() - top and old[old.size() - 1 - end] == new[new.size() - 1 - end]:
		end += 1
	var rows := old.size() - top - end
	var cols := new.size() - top - end
	# The longest run of lines both have, from each place on
	var same := PackedInt32Array()
	same.resize((rows + 1) * (cols + 1))
	for i in range(rows - 1, -1, -1):
		for j in range(cols - 1, -1, -1):
			same[i * (cols + 1) + j] = same[(i + 1) * (cols + 1) + j + 1] + 1 if old[top + i] == new[top + j] \
				else maxi(same[(i + 1) * (cols + 1) + j], same[i * (cols + 1) + j + 1])
	var all := []
	for i in top:
		all.append([" ", old[i]])
	var i := 0
	var j := 0
	while i < rows or j < cols:
		if i < rows and j < cols and old[top + i] == new[top + j]:
			all.append([" ", old[top + i]])
			i += 1
			j += 1
		elif i < rows and (j == cols or same[(i + 1) * (cols + 1) + j] >= same[i * (cols + 1) + j + 1]):
			all.append(["-", old[top + i]])
			i += 1
		else:
			all.append(["+", new[top + j]])
			j += 1
	for k in end:
		all.append([" ", old[old.size() - end + k]])
	var out := []
	var line := 0   # of the script as it would be
	var shown := -1
	for k in all.size():
		if all[k][0] != "-":
			line += 1
		var near := false
		for n in range(maxi(0, k - around), mini(all.size(), k + around + 1)):
			near = near or all[n][0] != " "
		if near:
			if k != shown + 1 or out.is_empty():
				out.append(["@", str(maxi(line, 1))])
			out.append(all[k])
			shown = k
	return out


# ---------------------------------------------------------------------------
# Which scripts

func _parent(path: String) -> String:
	var h: Dictionary = _headers[path]
	return h.extends_path if h.extends_path != "" else _names.get(h.extends, "")


# The scripts it extends, the nearest first
func _above(path: String) -> Array:
	var out := []
	var at := _parent(path)
	while at != "" and _headers.has(at) and not out.has(at):
		out.append(at)
		at = _parent(at)
	return out


func _root(path: String) -> String:
	var above := _above(path)
	return above.back() if not above.is_empty() else path


# The scripts of one line of classes: what one declares, the others may use
func _family(path: String) -> Array:
	var root := _root(path)
	return _headers.keys().filter(func(p: String) -> bool: return _root(p) == root)


func _choose(chosen: PackedStringArray, found: bool) -> void:
	for path in chosen:
		if not _headers.has(path) or ported.has(path):
			continue
		var native: String = _headers[_root(path)].extends
		if PurrBuild.is_simulated_base(native) or native == "SimulatedEvents":
			if not found:
				skipped.append({"path": path, "why": "It is simulated already."})
			continue
		if not BASES.has(native):
			if not found or native == "Node":
				skipped.append({"path": path, "why": _not_one(native)})
			continue
		if found and native in ["Node3D", "Node2D"] and _only_shows(path):
			skipped.append({"path": path, "why": "It holds a camera, so it stays this machine's. Choose it by name to make it simulated."})
			continue
		for each: String in _family(path):
			if not ported.has(each):
				ported[each] = ""
				if not chosen.has(each):
					ported[each] = "It is in one line of classes with %s, and those are simulated together." % path.get_file()


static func _not_one(native: String) -> String:
	if native == "":
		return "It extends nothing, so it is on no node. Simulated code can use its classes once it extends SimulatedIdentity."
	if native == "Node":
		return "A `Node` has no place in the match. Give the node the type Node3D or Node2D and write that here, or `extends SimulatedComponent` for a child that adds data to the simulated node above it."
	if native in ["StaticBody3D", "StaticBody2D"]:
		return "A `%s` never moves, and is in the match with no script. For a wall or a door that moves, change the node to %s." % [native, native.replace("Static", "Animatable")]
	return "A `%s` shows things on this machine, so it stays plain. It reads the match, and sends a command to change it." % native


func _only_shows(path: String) -> bool:
	return _toks(path).any(func(t: Dictionary) -> bool: return t.k == "ident" and t.text in ["Camera3D", "Camera2D"])


# ---------------------------------------------------------------------------
# A script's text and its parts

func _toks(path: String) -> Array:
	return PurrGDParser.new().read(texts[path], _tokens)


# Puts each [from, to, text] in a script's text. The places are the text's as it is now
func _edit(path: String, edits: Array) -> void:
	edits.sort_custom(func(a: Array, b: Array) -> bool: return a[0] > b[0])
	var text: String = texts[path]
	for e: Array in edits:
		text = text.substr(0, e[0]) + e[2] + text.substr(e[1])
	texts[path] = text


# {funcs: [{name, at (its name's token), from, to (its tokens), body (its body's first token), inline, line, last,
# statements}], vars: [{name, at, type, ready, export, value (its first token), line}], signals: {name: true}, toks}
func _parts(path: String) -> Dictionary:
	var text: String = texts[path]
	if not _read.has(text):
		_read[text] = _read_parts(_toks(path))
	return _read[text]


func _read_parts(toks: Array) -> Dictionary:
	var out := {"funcs": [], "vars": [], "signals": {}, "toks": toks}
	var depth := 0
	var marks := []
	var i := 0
	while i < toks.size():
		var t: Dictionary = toks[i]
		if t.k == "indent":
			depth += 1
		elif t.k == "dedent":
			depth -= 1
		elif depth == 0 and t.k == "annotation":
			marks.append(t.text)
		elif depth == 0 and t.k == "kw" and t.text == "func" and toks[i + 1].k == "ident":
			var f := _function(toks, i)
			out.funcs.append(f)
			marks = []
			i = f.to + (1 if toks[f.to].k == "dedent" else 0)   # its body's end is no block's of the script's
			continue
		elif depth == 0 and t.k == "kw" and t.text == "var":
			var v := {"name": toks[i + 1].text, "at": i + 1, "type": "", "value": -1, "line": t.line,
				"ready": marks.has("@onready"), "export": marks.any(func(m: String) -> bool: return m.begins_with("@export")),
				"static": i > 0 and toks[i - 1].text == "static"}
			var j := i + 2
			if toks[j].text == ":":
				j += 1
				while toks[j].k != "newline" and toks[j].text != "=" and toks[j].text != ":":
					v.type += toks[j].text
					j += 1
			if toks[j].text in ["=", ":="]:
				v.value = j + 1
			out.vars.append(v)
			marks = []
		elif depth == 0 and t.k == "ident" and t.text == "signal" or (depth == 0 and t.k == "kw" and t.text == "signal"):
			out.signals[toks[i + 1].text] = true
		elif not t.k in ["newline", "annotation"] and depth == 0 and t.k == "kw" and t.text in ["const", "enum", "class", "class_name", "extends"]:
			marks = []
		i += 1
	return out


func _function(toks: Array, at: int) -> Dictionary:
	var f := {"name": toks[at + 1].text, "at": at + 1, "from": at, "line": toks[at].line, "inline": false, "statements": []}
	var i := at + 2
	var round := 0
	while toks[i].k != "eof":
		if toks[i].text in ["(", "[", "{"] and toks[i].k == "op":
			round += 1
		elif toks[i].text in [")", "]", "}"] and toks[i].k == "op":
			round -= 1
		elif round == 0 and (toks[i].text == ":" and toks[i].k == "op" or toks[i].k == "newline"):
			break
		i += 1
	f.colon = i
	if toks[i].k != "op":   # `@abstract func speed() -> float`, which has no body
		f.body = i
		f.to = i
		return f
	i += 1
	f.body = i
	if toks[i].k != "newline":
		f.inline = true
		while not toks[i].k in ["newline", "eof"]:
			i += 1
		f.to = i
		return f
	var depth := 0
	var begun := -1
	while toks[i].k != "eof":
		var k: String = toks[i].k
		if k == "indent":
			depth += 1
		elif k == "dedent":
			depth -= 1
			if depth == 0:
				break
		elif k == "newline":
			if begun >= 0:
				f.statements.append({"from": begun, "to": i, "depth": depth, "line": toks[begun].line, "last": toks[i - 1].line,
					"opens": toks[i - 1].text == ":"})
				begun = -1
			elif depth == 0 and i > f.body:
				break
		elif depth == 0:
			break
		elif begun < 0:
			begun = i
		i += 1
	f.to = i
	return f


# The statement `at` of a function with the lines under it: the one after them
static func _end_of(statements: Array, at: int) -> int:
	var to := at + 1
	while to < statements.size() and statements[to].depth > statements[at].depth:
		to += 1
	return to


func _line_start(path: String, pos: int) -> int:
	return texts[path].rfind("\n", pos - 1) + 1 if pos > 0 else 0


func _line_end(path: String, pos: int) -> int:
	var end: int = texts[path].find("\n", pos)
	return end if end >= 0 else texts[path].length()


# What the script indents with
func _tab(path: String) -> String:
	for line: String in texts[path].split("\n"):
		if line.strip_edges() != "" and not line.strip_edges().begins_with("#") and line[0] in ["\t", " "]:
			return line.substr(0, line.length() - line.lstrip(" \t").length())
	return "\t"


func _class(path: String) -> String:
	return _headers[path].name if _headers[path].name != "" else PurrSchema.class_of_file(path)


# Whether a function of `path`'s changes the match, itself or in one it calls, or whether the lines of it between two tokens do
func _changes(lower: Object, path: String, f: Dictionary, from := -1, to := -1, asked := {}) -> bool:
	var toks := _toks(path)
	var whole := from < 0
	if whole:
		if asked.has(path + f.name):
			return false
		asked[path + f.name] = true
	var its: Array = toks.slice(f.body, f.to) if whole else toks.slice(from, to)
	if not lower.first_change(_class(path), toks.slice(f.at + 1, f.colon + 1) + its).is_empty():
		return true
	for i in its.size() - 1:
		if its[i].k != "ident" or its[i].text == f.name:
			continue
		if its[i].text in MOVES and its[i + 1].text == "(" and (i == 0 or its[i - 1].text != "." or its[i - 2].text == "self"):
			return true
		if its[i + 1].text == "." and its[i + 2].text == "emit" and _signals(path).has(its[i].text):
			return true
		if its[i + 1].text != "(":
			continue
		var others: bool = i > 0 and its[i - 1].text == "." and not its[i - 2].text in ["self", "super"]
		for each: String in (ported.keys() if others else [path] + _above(path)):
			for g: Dictionary in _parts(each).funcs:
				if g.name == its[i].text and _changes(lower, each, g, -1, -1, asked):
					return true
	return false


# The signals a script has, its own and those of what it extends
func _signals(path: String) -> Dictionary:
	var out := {}
	for each: String in [path] + _above(path):
		out.merge(_parts(each).signals)
	return out


# `of`: the function or the field it is of, whose line is found once the text is done
func _note(path: String, of: String, text: String) -> void:
	notes.append({"path": path, "of": of, "line": 1, "text": text})


# ---------------------------------------------------------------------------
# What every ported script needs

func _extend(path: String) -> void:
	if path != _root(path):
		return
	var toks := _toks(path)
	for i in toks.size():
		if toks[i].k == "kw" and toks[i].text == "extends":
			_edit(path, [[toks[i + 1].pos, toks[i + 1].end, BASES[toks[i + 1].text]]])
			_headers[path] = PurrGDParser.read_header(texts[path])
			return


# `@onready var label = $Label`: a node of the scene is this machine's, and the match knows that by the `_`
func _own_nodes(path: String) -> void:
	for v: Dictionary in _parts(path).vars:
		var toks := _toks(path)
		if not v.ready or v.name.begins_with("_") or v.type in MATCH_NODES or v.value < 0:
			continue
		if toks[v.value].text in ["$", "%", "get_node", "get_node_or_null", "get_parent", "get_viewport", "get_tree"]:
			if v.type in PurrGDParser.ANY_NODE and kind_finder.is_valid() and kind_finder.call(path, _path_at(toks, v.value)) in MATCH_KINDS:
				continue
			if _rename(path, v.name, "_" + v.name):
				_nodes["_" + v.name] = v.type


# The path of a node written from the token `at` on: `$Rig/Ladder`, `get_node("Ladder")`
static func _path_at(toks: Array, at: int) -> String:
	var path := ""
	for t: Dictionary in toks.slice(at):
		if t.k == "newline" or t.text in [".", ")", "as"]:
			break
		path += t.text if not t.text in ["$", "%", "get_node", "get_node_or_null", "("] else ""
	return path


# `@onready var start = position`: where the match put the node, so the match reads it as the node comes in
func _start_places(path: String) -> void:
	for v: Dictionary in _parts(path).vars:
		var parts := _parts(path)
		if not v.ready or v.value < 0 or parts.toks[v.value + 1].k != "newline" or v.name.begins_with("_"):
			continue
		var place: String = parts.toks[v.value].text
		var flat: bool = _headers[_root(path)].extends.ends_with("2D")
		var type: String = {"position": "Vector2" if flat else "Vector3", "global_position": "Vector2" if flat else "Vector3",
			"rotation": "float" if flat else "Vector3", "global_rotation": "float" if flat else "Vector3"}.get(place, "")
		if type == "":
			continue
		for now: Dictionary in _parts(path).vars:
			if now.name == v.name:
				var toks := _toks(path)
				var start := _line_start(path, toks[now.at].pos)
				_edit(path, [[start, _line_end(path, start), "var %s := %s" % [v.name, "0.0" if type == "float" else type + ".ZERO"]]])
		_add_to_start(path, "%s = %s" % [v.name, place])


func _physics_process(path: String) -> void:
	if _parts(path).funcs.any(func(f: Dictionary) -> bool: return f.name == "_physics_process"):
		_make_tick(path, "_physics_process", "_tick")


# Godot's own function `was` as one the match runs every tick, under a name Godot doesn't call: in every script of the line,
# as one that overrides it is called in its place
func _make_tick(path: String, was: String, name: String) -> void:
	var having := _family(path).filter(func(p: String) -> bool: return _function_named(p, was).size() > 0)
	while _family(path).any(func(p: String) -> bool: return _function_named(p, name).size() > 0):
		name += "_match"
	for each: String in having:
		var toks := _toks(each)
		var f := _function_named(each, was)
		var edits := []
		for i in toks.size():   # `super._physics_process(delta)` too
			if toks[i].k == "ident" and toks[i].text == was:
				edits.append([toks[i].pos, toks[i].end, name])
		if toks[f.at + 2].k == "ident" and toks[f.at + 3].text == ")":
			edits.append([toks[f.at + 2].end, toks[f.at + 2].end, ": float"])
		_edit(each, edits)
		if was == "_process":
			_note(each, name, "`_process` changed the match, so it is `%s` now and runs every tick, not every frame." % name)
	for each: String in having:   # Where the script it extends has it, that one's mark is this one's too
		if not _above(each).any(func(p: String) -> bool: return having.has(p)):
			_mark(each, name, "#@simulate")


func _function_named(path: String, name: String) -> Dictionary:
	for f: Dictionary in _parts(path).funcs:
		if f.name == name:
			return f
	return {}


# Puts `mark` (`#@simulate`) on the line above a function, with the comments that were over what it is in place of
func _mark(path: String, name: String, mark: String, comments := PackedStringArray()) -> void:
	var f := _function_named(path, name)
	if not mark in _marks(path, f):
		comments.append(mark)
	texts[path] = PurrGDUpgrade.edited(texts[path], {PurrGDUpgrade.place(texts[path].split("\n"), f.line - 1): comments}, {})


# The lines of comments right above a function
func _marks(path: String, f: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	var lines: PackedStringArray = texts[path].split("\n")
	var at: int = f.line - 2
	while at >= 0 and lines[at].begins_with("#"):
		out.append(lines[at].strip_edges())
		at -= 1
	return out


# `func _ready(): label.hide()` over two lines: what it does may go elsewhere
func _open_ready(path: String) -> void:
	var f := _function_named(path, "_ready")
	if f.is_empty() or not f.inline:
		return
	var toks := _toks(path)
	if toks[f.body].text != "pass":
		_edit(path, [[toks[f.colon].end, toks[f.body].pos, "\n" + _tab(path)]])


# Where the comments right above a line start
func _above_comments(path: String, start: int) -> int:
	while start > 0:
		var before_it := _line_start(path, start - 1)
		if not texts[path].substr(before_it, start - before_it).strip_edges().begins_with("#"):
			break
		start = before_it
	return start


# ---------------------------------------------------------------------------
# What the build says, one kind of fix a pass

func _fix(lower: Object) -> bool:
	var problems := _problems(lower).filter(func(e: Dictionary) -> bool: return ported.has(e.file))
	for how: Callable in [_type_a_field, _type_a_spawn, _keep_out, _take_in, _mark_signals, _mark_docked, _process_that_changes, _start_of_the_match, _call_across, _type_a_parameter, _show]:
		var fixed := false
		for path: String in ported:
			if how.call(lower, path, problems.filter(func(e: Dictionary) -> bool: return e.file == path)):
				fixed = true
				if how in [_take_in, _keep_out, _call_across]:
					return true   # A name may have changed in every script of the line
		if fixed:
			return true
	return false


# (PGD0063: which scenes the Inspector hands a script is read as the game is built, not here)
static func _problems(lower: Object) -> Array:
	return lower.errors.filter(func(e: Dictionary) -> bool: return e.code != "PGD0063")


# `var hp = 3`: the match's fields have a type, and this one's is its value's
func _type_a_field(_lower: Object, path: String, problems: Array) -> bool:
	var edits := []
	var parts := _parts(path)
	for v: Dictionary in parts.vars:
		if v.value >= 0 and v.type == "" and parts.toks[v.value - 1].text == "=" and not v.name.begins_with("_") \
				and problems.any(func(e: Dictionary) -> bool: return e.code == "PGD0003" and e.line == v.line):
			if _literal(parts.toks, v.value) != "" or _named_value(path, parts.toks, v.value):
				var at: Dictionary = parts.toks[v.value - 1]
				edits.append([at.pos, at.end, ":="])
	_edit(path, edits)
	return not edits.is_empty()


# `State.IDLE`, or a constant written out: `MAX`
func _named_value(path: String, toks: Array, at: int) -> bool:
	if toks[at].k == "ident" and toks[at + 1].k == "newline":
		for i in toks.size() - 3:
			if toks[i].text == "const" and toks[i + 1].text == toks[at].text and toks[i + 2].text in ["=", ":="]:
				return _literal(toks, i + 3) != ""
	if toks[at].k != "ident" or toks[at + 1].text != "." or toks[at + 3].k != "newline":
		return false
	for each: String in [path] + _above(path):
		var its := _toks(each)
		for i in its.size() - 1:
			if its[i].k == "kw" and its[i].text == "enum" and its[i + 1].text == toks[at].text:
				return true
	return false


# The type a value written out has, "" for one that isn't
static func _literal(toks: Array, at: int) -> String:
	if toks[at].text == "-":
		at += 1
	var t: Dictionary = toks[at]
	if t.k == "num":
		return "float" if t.is_float else "int"
	if t.k == "str":
		return "String"
	if t.text in ["true", "false"]:
		return "bool"
	if t.text in PurrLower.TYPES and toks[at + 1].text in ["(", "."]:
		return t.text
	return ""


# A field that holds what only this machine has (a sound, a label) takes a `_`
func _keep_out(_lower: Object, path: String, problems: Array) -> bool:
	for v: Dictionary in _parts(path).vars:
		if v.export or v.name.begins_with("_") or not problems.any(func(e: Dictionary) -> bool:
				return e.line == v.line and e.code in ["PGD0005", "PGD0003"]):
			continue
		if _of_this_machine(v.type) and _rename(path, v.name, "_" + v.name):
			_nodes["_" + v.name] = v.type
			return true
	return false


func _of_this_machine(type: String) -> bool:
	return type != "" and not _names.has(type) and ClassDB.class_exists(type) and type != "PackedScene"


# A `_` field the match works with is the match's: its `_` goes
func _take_in(_lower: Object, path: String, problems: Array) -> bool:
	for e: Dictionary in problems:
		var name: String = e.get("local", "")
		if e.code != "PGD0074" or not name.begins_with("_") or _nodes.has(name):
			continue
		for owner: String in [path] + _above(path):
			var parts := _parts(owner)
			for v: Dictionary in parts.vars:
				if v.name != name or not _held(parts.toks, v):
					continue
				if _set_by_frames(path, name):   # This machine's: `_process` counts it down
					continue
				if _rename(owner, name, name.substr(1)):
					_note(owner, name.substr(1), "`%s` is `%s` now: the match uses it, and a `_` keeps a field on this machine." % [name, name.substr(1)])
					return true
	return false


func _held(toks: Array, v: Dictionary) -> bool:
	var type: String = v.type if v.type != "" else (_literal(toks, v.value) if v.value >= 0 else "")
	var of := RegEx.create_from_string("^(?:Array|Dictionary)\\[(.+)\\]$").search(type)
	for part: String in (of.get_string(1) if of != null else type).split(","):
		if not (PurrLower.TYPES.has(part) or ported.has(_names.get(part, "")) or PurrLower.PACKED_ARRAYS.has(part)):
			return false
	return true


func _set_by_frames(path: String, name: String) -> bool:
	for each: String in _family(path):
		var parts := _parts(each)
		for f: Dictionary in parts.funcs:
			if f.name in ["_process", "_input", "_unhandled_input", "_unhandled_key_input", "_shortcut_input"]:
				for i in range(f.body, f.to):
					if parts.toks[i].text == name and parts.toks[i + 1].text in ASSIGNS:
						return true
	return false


# A body's signal connected to its own function in the editor's Node dock, which the match doesn't hear: a mark does
func _mark_docked(lower: Object, path: String, _problems_here: Array) -> bool:
	if not _headers[_root(path)].extends.begins_with("Simulated"):
		return false
	for scene: String in scenes:
		if not scenes[scene].contains("[connection "):
			continue
		var its := _scene(scene)
		for c: Dictionary in its.connections:
			if c.from != c.to or not c.signal in BODY_SIGNALS or _docked.has(c.signal + path + c.method):
				continue
			for node: Dictionary in its.nodes:
				var f := _function_named(path, c.method)
				if node.path != c.from or f.is_empty() or (node.script if node.script != "" else _root_script(node.instance)) != path:
					continue
				_docked[c.signal + path + c.method] = scene
				_mark(path, c.method, "#@on(%s)" % c.signal + ("" if _changes(lower, path, f) else " @local"))
				return true
	return false


var _docked := {}   # "<signal><script><function>": the scene that connects it


# `died.connect(_on_died)` in `_ready`: the match's own signal, its body's or its agent's, which the match hears by a mark. A function of
# the script it extends is named here still: a mark there would have every other script of the line hear it too
func _mark_signals(lower: Object, path: String, _problems_here: Array) -> bool:
	var parts := _parts(path)
	var toks: Array = parts.toks
	var signals := _signals(path)
	var functions := {}
	for each: String in [path] + _above(path):
		for f: Dictionary in _parts(each).funcs:
			if not functions.has(f.name):
				functions[f.name] = [each, f]
	for f: Dictionary in parts.funcs:
		if f.name != "_ready" or f.inline:
			continue
		for s: Dictionary in f.statements:
			var at: int = s.from + (2 if toks[s.from].text == "self" and toks[s.from + 1].text == "." else 0)
			var words := toks.slice(at, s.to).map(func(t: Dictionary) -> String: return t.text)
			var heard := _connected(words)
			if s.depth != 1 or heard.is_empty() or not functions.has(heard[1]):
				continue
			var its: String = heard[0]
			if not signals.has(its) and not _of_agent(path, its) and not (its in BODY_SIGNALS and _headers[_root(path)].extends.begins_with("Simulated")):
				continue
			var runs := _changes(lower, functions[heard[1]][0], functions[heard[1]][1])
			if functions[heard[1]][0] != path:
				_edit(path, [[toks[s.from].pos, toks[s.to - 1].end, "Simulated.%s(%s, %s)" % ["on" if runs else "local", its, heard[1]]]])
				return true
			var start := _line_start(path, toks[s.from].pos)
			var comments := PackedStringArray()
			for line: String in texts[path].substr(0, start).substr(_above_comments(path, start)).split("\n", false):
				comments.append(line.strip_edges())
			_drop(path, [[s.line - comments.size(), s.last]])
			_mark(path, heard[1], "#@on(%s)" % its + ("" if runs else " @local"), comments)
			return true
	return false


# The signal and the function of `died.connect(_on_died)`, of `agent.velocity_computed.connect(_on_velocity_computed)`, and of
# either with `Callable(...)` round the function, as Godot's docs write it: [] for any other line
static func _connected(words: Array) -> Array:
	var at := words.find("connect")
	if not at in [2, 4] or words.slice(1, at).any(func(word: String) -> bool: return word != "." and not word.is_valid_identifier()):
		return []
	var given := words.slice(at + 1)
	if given.size() == 6 and given[1] == "Callable":
		given = given.slice(2, 5)
	return ["".join(words.slice(0, at - 1)), given[1]] if given.size() == 3 and given[0] == "(" and given[2] == ")" else []


# Whether `agent.velocity_computed` is a signal of a PurrNavigationAgent3D that the script, or one it extends, has in a field,
# or of the NavigationAgent3D that is one before it's made the match's
func _of_agent(path: String, its: String) -> bool:
	return PurrLowerAgent.SIGNALS.has(its.get_slice(".", 1)) and ([path] + _above(path)).any(func(each: String) -> bool:
		return _parts(each).vars.any(func(v: Dictionary) -> bool: return v.name == its.get_slice(".", 0) and v.type in [PurrLowerAgent.TYPE, "NavigationAgent3D"]))


func _process_that_changes(lower: Object, path: String, _problems_here: Array) -> bool:
	for f: Dictionary in _parts(path).funcs:
		if f.name == "_process" and _changes(lower, path, f):
			_make_tick(path, "_process", "_update")
			return true
	return false


# The lines of `_ready` that set up the match run in the match, as the node comes into it
func _start_of_the_match(lower: Object, path: String, _problems_here: Array) -> bool:
	var parts := _parts(path)
	var toks: Array = parts.toks
	for f: Dictionary in parts.funcs:
		if f.name != "_ready" or f.inline or toks.slice(f.body, f.to).any(func(t: Dictionary) -> bool: return t.text == "await"):
			continue
		var tops := []
		for i in f.statements.size():
			if f.statements[i].depth == 1 and toks[f.statements[i].from].text != "Simulated":
				tops.append([f.statements[i].from, f.statements[_end_of(f.statements, i) - 1].to])
		var goes := {}
		for i in tops.size():
			if _changes(lower, path, f, tops[i][0], tops[i][1]):
				goes[i] = true
		if goes.is_empty():
			return false
		var fields := {}
		for each: String in [path] + _above(path):
			for v: Dictionary in _parts(each).vars:
				if not v.name.begins_with("_"):
					fields[v.name] = true
		# ...with those after that read what it set, and those that share a local with it
		var first: int = goes.keys().min()
		var locals := {}
		var more := true
		while more:
			more = false
			for i in tops.size():
				var its: Array = toks.slice(tops[i][0], tops[i][1])
				var declares: String = its[1].text if its[0].text == "var" else ""
				var uses := func(t: Dictionary) -> bool: return t.k == "ident" and (locals.has(t.text) or (i > first and fields.has(t.text)))
				if not goes.has(i) and its.any(uses):
					goes[i] = true
					more = true
				if goes.has(i):
					for j in tops.size():
						var named: Array = toks.slice(tops[j][0], tops[j][1])
						if named[0].text == "var" and not locals.has(named[1].text) and (declares == named[1].text
								or its.any(func(t: Dictionary) -> bool: return t.k == "ident" and t.text == named[1].text)):
							locals[named[1].text] = true
							more = true
		var body := ""
		var lines := []
		for i in tops.size():
			if goes.has(i):
				var from := _above_comments(path, _line_start(path, toks[tops[i][0]].pos))
				var to: int = _line_end(path, toks[tops[i][1] - 1].end) + 1
				body += texts[path].substr(from, to - from).trim_suffix("\n") + "\n"
				lines.append([texts[path].count("\n", 0, from) + 1 if from > 0 else 1, toks[tops[i][1] - 1].line])
		var name := _add_to_start(path, body)   # under `_ready`, whose lines are where they were
		_drop(path, lines)
		_note(path, name, "What `_ready` set of the match is in `%s` now, which the match runs once everything made with the node is there." % name)
		return true
	return false


# Takes [first, last] lines of `_ready` out, and `_ready` where that was all of it
func _drop(path: String, lines: Array) -> void:
	var gone := {}
	for each: Array in lines:
		for line in range(each[0] - 1, each[1]):
			gone[line] = true
	texts[path] = PurrGDUpgrade.edited(texts[path], {}, gone)


var _starts := {}   # the function each script got for what `_ready` set, by path


# Adds lines (indented, or one that isn't) to the function the match runs as the node comes into it, made where there's none
func _add_to_start(path: String, lines: String) -> String:
	if not lines[0] in ["\t", " "]:
		lines = _tab(path) + lines + "\n"
	if _starts.has(path):
		var its := _function_named(path, _starts[path])
		var after: int = _line_end(path, _toks(path)[its.statements.back().to - 1].end)
		_edit(path, [[after, after, "\n" + lines.trim_suffix("\n")]])
		return _starts[path]
	var name := "_on_spawned"
	if _family(path).any(func(p: String) -> bool: return _function_named(p, "_on_spawned").size() > 0):
		name = "_on_%s_spawned" % _class(path).to_snake_case()
	var made := "#@on(spawned)\nfunc %s() -> void:\n%s" % [name, lines]
	var parts := _parts(path)
	var ready := _function_named(path, "_ready")
	if not ready.is_empty():
		var last: Dictionary = parts.toks[ready.body if ready.inline else ready.statements.back().to - 1]
		var end := _line_end(path, last.end)
		_edit(path, [[end, end, "\n\n\n" + made.trim_suffix("\n")]])
	elif parts.funcs.is_empty():
		texts[path] = texts[path].rstrip("\n") + "\n\n\n" + made
	else:
		var i: int = parts.funcs[0].from
		while i > 0 and parts.toks[i - 1].line == parts.toks[i].line:   # `static`, an annotation
			i -= 1
		var start := _above_comments(path, _line_start(path, parts.toks[i].pos))
		_edit(path, [[start, start, made + "\n\n"]])
	_starts[path] = name
	return name


# The match calls `_shoot()`: one that changes the match, or only works something out, is the match's to call without its `_`
func _call_across(lower: Object, path: String, problems: Array) -> bool:
	for e: Dictionary in problems:
		var name: String = e.get("local", "")
		if e.code != "PGD0021" or not name.begins_with("_"):
			continue
		for owner: String in [path] + _above(path):
			for f: Dictionary in _parts(owner).funcs:
				if f.name != name:
					continue
				if _shows(owner, f) and not _changes(lower, owner, f):
					continue
				if _rename(owner, name, name.substr(1)):
					_note(owner, name.substr(1), "`%s` is `%s` now: the match calls it, and a `_` keeps a function on this machine." % [name, name.substr(1)])
					return true
	return false


# `var bullet = bullet_scene.instantiate()`: the match knows what it makes by the class of the scene's root
func _type_a_spawn(_lower: Object, path: String, problems: Array) -> bool:
	var parts := _parts(path)
	var toks: Array = parts.toks
	for f: Dictionary in parts.funcs:
		for s: Dictionary in f.statements:
			if toks[s.from].text != "var" or not toks[s.from + 2].text in ["=", ":="] or toks[s.to - 1].text != ")" or toks[s.to - 3].text != "instantiate" \
					or not problems.any(func(e: Dictionary) -> bool: return e.code == "PGD0064" and e.line == s.line):
				continue
			var script := _spawned(path, toks, s.from + 3, s.to - 4)
			if not _simulated(script) or _headers[script].name == "":
				continue
			_edit(path, [[toks[s.from + 2].pos, toks[s.from + 2].end, ":="], [toks[s.to - 1].end, toks[s.to - 1].end, " as " + _headers[script].name]])
			return true
	return false


func _simulated(path: String) -> bool:
	return _headers.has(path) and PurrBuild.is_simulated_base(_headers[_root(path)].extends)


# The script on the root of the scene that `toks[from..to]` names (a field the Inspector sets, or a preload); "" for a root
# with none, "?" where the scene can't be told
func _spawned(path: String, toks: Array, from: int, to: int) -> String:
	if toks[from].text in ["preload", "load"] and toks[from + 2].k == "str":
		return _root_script(toks[from + 2].text)
	if to - from != 1 or toks[from].k != "ident":
		return "?"
	for each: String in [path] + _above(path):
		var its := _toks(each)
		for i in its.size() - 5:
			if its[i].text in ["var", "const"] and its[i + 1].text == toks[from].text:
				var at := i + 2
				while its[at].k != "newline":
					if its[at].text in ["preload", "load"] and its[at + 2].k == "str":
						return _root_script(its[at + 2].text)
					at += 1
	var found := {}
	var family := _family(path)
	for scene: String in scenes:
		var its := _scene(scene)
		for node: Dictionary in its.nodes:
			if node.sets.has(toks[from].text) and family.has(node.script if node.script != "" else _root_script(node.instance)):
				found[_root_script(node.sets[toks[from].text])] = true
	return found.keys()[0] if found.size() == 1 else "?"


func _root_script(scene: String) -> String:
	if not scenes.has(scene):
		return "?"
	var root: Dictionary = _scene(scene).nodes[0] if not _scene(scene).nodes.is_empty() else {"script": "", "instance": ""}
	return root.script if root.script != "" or root.instance == "" or root.instance == scene else _root_script(root.instance)


var _scenes_read := {}


# A scene's text: {nodes: [{path, script, instance, sets: {property: the file it names}}], connections: [{signal, from,
# to, method}]}, each script and instance the path of its file
func _scene(path: String) -> Dictionary:
	if _scenes_read.has(path):
		return _scenes_read[path]
	var files := {}
	var nodes := []
	var connections := []
	var out := {"nodes": nodes, "connections": connections}
	_scenes_read[path] = out
	var named := RegEx.create_from_string("ExtResource\\(\"([^\"]+)\"\\)")
	var set_to := RegEx.create_from_string("^(\\w+) = ExtResource\\(\"([^\"]+)\"\\)")
	var in_node := false
	for line: String in scenes[path].split("\n"):
		if line.begins_with("[ext_resource "):
			files[line.get_slice(" id=\"", 1).get_slice("\"", 0)] = line.get_slice(" path=\"", 1).get_slice("\"", 0)
		elif line.begins_with("["):
			in_node = line.begins_with("[node ")
			if in_node:
				var instance := named.search(line.get_slice(" instance=", 1)) if line.contains(" instance=") else null
				var name := line.get_slice(" name=\"", 1).get_slice("\"", 0)
				var above := line.get_slice(" parent=\"", 1).get_slice("\"", 0) if line.contains(" parent=\"") else ""
				nodes.append({"path": "." if above == "" else name if above == "." else above + "/" + name, "script": "", "instance": files.get(instance.get_string(1), "") if instance != null else "", "sets": {}})
			elif line.begins_with("[connection "):
				var c := {}
				for key: String in ["signal", "from", "to", "method"]:
					c[key] = line.get_slice(" %s=\"" % key, 1).get_slice("\"", 0)
				connections.append(c)
		elif in_node:
			var said := set_to.search(line)
			if said != null and said.get_string(1) == "script":
				nodes.back().script = files.get(said.get_string(2), "")
			elif said != null:
				nodes.back().sets[said.get_string(1)] = files.get(said.get_string(2), "")
	return out


# Whether a function uses what only this machine has
func _shows(path: String, f: Dictionary) -> bool:
	var toks := _toks(path)
	for i in range(f.body, f.to):
		if _on_screen(toks, i):
			return true
	return false


func _on_screen(toks: Array, i: int) -> bool:
	return toks[i].text == "$" or (toks[i].k == "ident" and (_nodes.has(toks[i].text)
		or toks[i].text in ["get_node", "create_tween", "get_viewport"]))


# `func take_damage(amount)`: what the match runs has types, and this one's is what every call hands it
func _type_a_parameter(_lower: Object, path: String, problems: Array) -> bool:
	var parts := _parts(path)
	for e: Dictionary in problems:
		if not e.code in ["PGD0055", "PGD0056"]:
			continue
		for f: Dictionary in parts.funcs:
			var place := 0
			for i in range(f.at + 2, f.colon):
				var t: Dictionary = parts.toks[i]
				if t.text == ",":
					place += 1
				if t.k == "ident" and t.line == e.line and t.col == e.col and parts.toks[i + 1].text in [",", ")", "="]:
					var type := _literal(parts.toks, i + 2) if parts.toks[i + 1].text == "=" else _handed(f.name, place)
					if type != "":
						_edit(path, [[t.end, t.end, ": " + type]])
						return true
	return false


# The type every call of the function `name` in the project hands it at `place`, "" where one can't be told
func _handed(name: String, place: int) -> String:
	var type := ""
	for path: String in texts:
		if not texts[path].contains(name):
			continue
		var parts := _parts(path)
		var toks: Array = parts.toks
		for i in range(1, toks.size() - 2):
			if toks[i].text != name or toks[i + 1].text != "(" or toks[i - 1].text == "func":
				continue
			var at := i + 2
			var depth := 0
			var past := 0
			while past < place and toks[at].k != "eof":
				if toks[at].text in ["(", "[", "{"]:
					depth += 1
				elif toks[at].text in [")", "]", "}"]:
					depth -= 1
				elif toks[at].text == "," and depth == 0:
					past += 1
				at += 1
			var end := at + (2 if toks[at].text == "-" else 1)
			var its := _literal(toks, at)
			if its == "" and toks[at].k == "ident":
				for v: Dictionary in parts.vars:
					if v.name == toks[at].text:
						its = v.type if v.type != "" else (_literal(toks, v.value) if v.value >= 0 else "")
				if its == "":
					its = _touching(path, toks, i, toks[at].text)
			if its in PurrLower.TYPES and toks[at + 1].text == "(":   # `Vector3(0, 1, 0)`
				end = -1
			if its == "" or (end > 0 and not toks[end].text in [",", ")"]) or (type != "" and type != its and not (type in ["int", "float"] and its in ["int", "float"])):
				return ""
			type = its if type in ["", its] else "float"
	return type


# What a body's own signal hands its function, where `name` is that at the token `at`: `func _on_body_entered(body)`
func _touching(path: String, toks: Array, at: int, name: String) -> String:
	for f: Dictionary in _parts(path).funcs:
		if at > f.from and at < f.to and toks[f.at + 2].text == name:
			for sig: String in BODY_SIGNALS:
				if _marks(path, f).has("#@on(%s)" % sig) or _marks(path, f).has("#@on(%s) @local" % sig):
					var flat: bool = _headers[_root(path)].extends.ends_with("2D")
					return ("Node" if sig.begins_with("body") else "Area") + ("2D" if flat else "3D")
	return ""


# The lines of the match's that only show something run in a `Simulated.view`, neighbours in one
func _show(lower: Object, path: String, problems: Array) -> bool:
	var parts := _parts(path)
	var toks: Array = parts.toks
	for f: Dictionary in parts.funcs:
		if f.inline or f.name in ["_ready", "_process"]:
			continue
		var groups := []   # [first, after the last] of f.statements
		for i in f.statements.size():
			var s: Dictionary = f.statements[i]
			if not groups.is_empty() and i < groups.back()[1]:
				continue
			var keeps: bool = toks[s.from].text == "var" and _kept_node(toks, s) and problems.any(func(e: Dictionary) -> bool: return e.line >= f.line and e.line <= toks[f.to - 1].line)
			if not keeps and not problems.any(func(e: Dictionary) -> bool: return e.line >= s.line and e.line <= s.last and _is_showing(e, toks, s)):
				continue
			var to := _whole(lower, path, f, i)
			if to < 0:
				continue
			if not groups.is_empty() and groups.back()[1] == i and f.statements[groups.back()[0]].depth == s.depth:
				groups.back()[1] = to
			else:
				groups.append([i, to])
		if groups.is_empty():
			continue
		var edits := []
		for g: Array in groups:
			_wrap(path, toks, f.statements, g, edits)
		_edit(path, edits)
		return true
	return false


func _is_showing(e: Dictionary, toks: Array, s: Dictionary) -> bool:
	if e.get("local", "") != "" and e.code != "PGD0074":
		return true
	if e.code == "PGD0074":
		return true
	var starts: Dictionary = toks[s.from]
	return e.code in ["PGD0013", "PGD0021", "PGD0022", "PGD0035", "PGD0060", "PGD0071"] \
		and (_on_screen(toks, s.from) or (starts.k == "ident" and toks[s.from + 1].text == "(" and toks[s.to - 1].text == ")"))


static func _makes(toks: Array, s: Dictionary) -> bool:
	return toks[s.from].text == "var" and s.to - s.from > 6 and toks[s.to - 3].text == "instantiate"


# `var tween = create_tween()`, `var spark = $Spark`: a local that holds what only this machine has
func _kept_node(toks: Array, s: Dictionary) -> bool:
	for i in range(s.from + 2, s.to):
		if toks[i].text in ["=", ":="]:
			return _on_screen(toks, i + 1)
	return false


# Whether the match goes on with what the statements `i` to `to` make or set: a local declared among them and named after
# them, or one from before them that they change (`dir = cam_basis * dir`, `dir.y = 0.0`)
func _needed_after(toks: Array, f: Dictionary, i: int, to: int) -> bool:
	var own := []
	for s: Dictionary in f.statements.slice(i, to):
		var name: String = toks[s.from].text
		if name == "var":
			own.append(toks[s.from + 1].text)
		elif toks[s.from].k == "ident" and not name.begins_with("_") and not own.has(name) \
				and (toks[s.from + 1].text in ASSIGNS or toks[s.from + 1].text == "." and toks[s.from + 2].text in ["x", "y", "z", "w"] and toks[s.from + 3].text in ASSIGNS):
			return true
	var depth: int = f.statements[i].depth
	for j in range(to, f.statements.size()):
		var s: Dictionary = f.statements[j]
		if s.depth < depth:
			break
		if toks.slice(s.from, s.to).any(func(t: Dictionary) -> bool: return t.k == "ident" and own.has(t.text)):
			return true
	return false


# The statement `i` with what must go with it into a view: the one after, or -1 where it can't be in one
func _whole(lower: Object, path: String, f: Dictionary, i: int) -> int:
	var toks := _toks(path)
	var s: Dictionary = f.statements[i]
	if toks[s.from].text in ["return", "await", "elif", "else", "pass", "break", "continue"]:
		return -1
	var to := _end_of(f.statements, i)
	if to < f.statements.size() and f.statements[to].depth == s.depth and toks[f.statements[to].from].text in ["elif", "else"]:
		return -1
	if toks[s.from].text == "var":   # `var tween := create_tween()`, and all that uses it
		var j := to
		while j < f.statements.size() and f.statements[j].depth >= s.depth:
			var end := _end_of(f.statements, j)
			while end < f.statements.size() and f.statements[end].depth == f.statements[j].depth and toks[f.statements[end].from].text in ["elif", "else"]:
				end = _end_of(f.statements, end)   # An `if` moves with its `else`
			if toks.slice(f.statements[j].from, f.statements[end - 1].to).any(func(t: Dictionary) -> bool: return t.k == "ident" and t.text == toks[s.from + 1].text):
				to = end
			j = end
	var its: Array = toks.slice(s.from, f.statements[to - 1].to)
	for k in its.size():
		var t: Dictionary = its[k]
		if t.k == "kw" and t.text in ["return", "await", "break", "continue"] or t.text in ["emit", "Simulated"]:
			return -1
		if t.k == "str" and texts[path].substr(t.pos, t.end - t.pos).contains("\n"):
			return -1
		if t.text == "tween_property" and its[k + 2].text == "self":
			return -1   # It would move the match's node on this machine alone
	for o: Dictionary in f.statements:   # What the match spawns
		if o.to <= s.from and toks[o.from].text == "var" and _makes(toks, o) and its.any(func(t: Dictionary) -> bool: return t.k == "ident" and t.text == toks[o.from + 1].text):
			return -1
	if _makes(toks, s) and _spawned(path, toks, s.from + 3, s.to - 4) != "":
		return -1
	if toks[s.from].k == "ident" and toks[s.from + 1].text in ASSIGNS and not toks[s.from].text.begins_with("_"):
		return -1       # A local the rest of the function goes on with
	if _needed_after(toks, f, i, to):
		return -1
	if _changes(lower, path, f, s.from, f.statements[to - 1].to):
		return -1
	return to


func _wrap(path: String, toks: Array, statements: Array, g: Array, edits: Array) -> void:
	var first: Dictionary = toks[statements[g[0]].from]
	var last: Dictionary = toks[statements[g[1] - 1].to - 1]
	if g[1] - g[0] == 1 and statements[g[0]].line == statements[g[0]].last and not first.text in ["var", "if", "for", "while", "match"] \
			and not toks.slice(statements[g[0]].from, statements[g[0]].to).any(func(t: Dictionary) -> bool: return t.text == ";"):
		edits.append([first.pos, first.pos, "Simulated.view(func(): "])
		edits.append([last.end, last.end, ")"])
		return
	var tab := _tab(path)
	var start := _line_start(path, first.pos)
	var at := start
	var end := _line_end(path, last.end)
	while at >= start and at < end:
		if texts[path].substr(at, _line_end(path, at) - at).strip_edges() != "":
			edits.append([at, at, tab])
		at = _line_end(path, at) + 1
	var indent: String = texts[path].substr(start, first.pos - start)
	edits.erase([start, start, tab])
	edits.append([start, start, indent + "Simulated.view(func():\n" + tab])
	edits.append([last.end, last.end, ")"])


# ---------------------------------------------------------------------------
# A name in every script that uses it. Whatever it can't follow for sure (a text that names it, another script's `x.name`,
# a scene) keeps the name, and what is left says why

func _rename(path: String, old: String, new: String) -> bool:
	var key := "%s>%s" % [old, new]
	if _refused.has(key):
		return false
	var why := _why_not(path, old, new)
	if why != "":
		_refused[key] = "`%s` can't be `%s`: %s" % [old, new, why]
		return false
	for each: String in _family(path):
		var toks := _toks(each)
		var edits := []
		for i in toks.size():
			if _is_name(toks, i, old):
				edits.append([toks[i].pos, toks[i].end, new])
		_edit(each, edits)
	return true


static func _is_name(toks: Array, i: int, name: String) -> bool:
	if toks[i].k != "ident" or toks[i].text != name:
		return false
	if i > 0 and toks[i - 1].text == "$":   # a node's name
		return false
	return i == 0 or toks[i - 1].text != "." or (i > 1 and toks[i - 2].text in ["self", "super"])


func _why_not(path: String, old: String, new: String) -> String:
	var family := _family(path)
	var native: String = BASES.find_key(_headers[_root(path)].extends) if BASES.find_key(_headers[_root(path)].extends) != null else "Node"
	if new in ["owner_id", "is_owner", "alive", "entity", "tick", "spawned", "destroyed", "shown", "hidden"] or ClassDB.class_has_method(native, new) \
			or ClassDB.class_has_signal(native, new) or ClassDB.class_get_property_list(native).any(func(p: Dictionary) -> bool: return p.name == new):
		return "a %s has a `%s` of its own" % [native, new]
	for each: String in texts:
		if not texts[each].contains(old) and not (family.has(each) and texts[each].contains(new)):
			continue
		var toks := _toks(each)
		for i in toks.size():
			var t: Dictionary = toks[i]
			if t.k == "str" and t.text == old:
				return "line %d of %s names it in a text" % [t.line, each.get_file()]
			if t.k != "ident":
				continue
			if family.has(each):
				if t.text == new and _is_name(toks, i, new):
					return "%s has a `%s` already" % [each.get_file(), new]
				if t.text == old and i > 0 and (toks[i - 1].text in ["for"] or (toks[i - 1].text == "var" and toks[i].col > 5 and _in_function(each, i))):
					return "line %d of %s has a local of that name" % [t.line, each.get_file()]
			if t.text == old and not _is_name(toks, i, old) and toks[i - 1].text == ".":
				return "line %d of %s uses it" % [t.line, each.get_file()]
	for scene: String in scenes:
		if scenes[scene].contains("method=\"%s\"" % old):
			return "%s connects a signal to it" % scene.get_file()
	return ""


func _in_function(path: String, i: int) -> bool:
	return _parts(path).funcs.any(func(f: Dictionary) -> bool: return i > f.from and i < f.to)


# ---------------------------------------------------------------------------
# What is left

func _leave(lower: Object, known: Array) -> void:
	var problems := _problems(lower)
	for e: Dictionary in problems:
		if texts.has(e.file) and _follows(e, problems):
			continue
		if not ported.has(e.file) and known.any(func(k: Dictionary) -> bool: return k.file == e.file and k.line == e.line and k.code == e.code):
			continue
		var text: String = e.message
		var name: String = e.get("local", "")
		if not texts.has(e.file):
			pass   # Of the whole game, at no line
		elif _nodes.has(name):
			var type: String = _nodes[name] if _nodes[name] != "" else "Node3D"
			text = "`%s` is a node of this machine's, and this line of the match uses it. If the match needs it, write `@export var %s: %s` and drag the node to it in the Inspector." % [name, name.substr(1), type]
		elif e.code == "PGD0064":
			text = _unknown_spawn(e, text)
		elif e.code == "PGD0005" and _exported(e) != "":
			text = _exported(e)
		elif _line(e.file, e.line).contains("tween_property(self"):
			text = "A tween would move this node on this machine alone. Move it in a tick, or tween a child that only shows."
		elif _line(e.file, e.line).contains("get_nodes_in_group"):
			text = "The match has no groups. Find the nodes by their class: `Simulated.find_all(Enemy)`."
		elif name.begins_with("_") and _refused.has("%s>%s" % [name, name.substr(1)]):
			text += " " + _refused["%s>%s" % [name, name.substr(1)]] + "."
		if texts.has(e.file) and not PurrGDParser.new().parse(texts[e.file], e.file).errors.is_empty():
			text += " What comes after it in this script isn't looked at before that: port it again then."
		_leave_word(e.file, e.line, e.code, text)
	for key: String in _docked:
		for path in ported:
			for f: Dictionary in _parts(path).funcs:
				for sig: String in BODY_SIGNALS:
					if key == sig + path + f.name:
						_leave_word(path, f.line, sig, "%s connects `%s` to `%s` in the editor's Node dock too. Disconnect it there: `#@on(%s)` above it has it run now." % [
							_docked[key].get_file(), sig, f.name, sig])
	left.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line if a.path == b.path else a.path < b.path)
	for note in notes:
		var parts := _parts(note.path)
		for named: Dictionary in parts.funcs + parts.vars:
			if named.name == note.of:
				note.line = named.line
	notes.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line if a.path == b.path else a.path < b.path)


# Whether a problem only follows from another one that is told: a spawn the match has no class for, or a signal's parameter
func _follows(e: Dictionary, problems: Array) -> bool:
	var toks := _toks(e.file)
	for cause: Dictionary in problems:
		if cause.file != e.file or cause == e:
			continue
		if cause.code == "PGD0050" and e.code == "PGD0073":
			for i in toks.size() - 2:
				if toks[i].line == e.line and toks[i + 1].text == "." and toks[i + 2].text == "emit" and toks.slice(0, i).any(
						func(t: Dictionary) -> bool: return t.line == cause.line and t.text == toks[i].text):
					return true
		if cause.code != "PGD0064" or e.line <= cause.line:
			continue
		for f: Dictionary in _parts(e.file).funcs:
			var made := ""
			for s: Dictionary in f.statements:
				if s.line == cause.line and toks[s.from].text == "var":
					made = toks[s.from + 1].text
				elif made != "" and e.line >= s.line and e.line <= s.last and not _nodes.has(e.get("local", "")) \
						and toks.slice(s.from, s.to).any(func(t: Dictionary) -> bool: return t.text == made):
					return true
	return false


func _line(path: String, line: int) -> String:
	var lines: PackedStringArray = texts[path].split("\n")
	return lines[line - 1] if line <= lines.size() else ""


func _exported(e: Dictionary) -> String:
	for v: Dictionary in _parts(e.file).vars:
		if v.line == e.line and v.export and _of_this_machine(v.type):
			return "`%s` is %s %s, which this machine shows. Name it `_%s` here and where it's used, and set it again in the Inspector." % [
				v.name, "an" if v.type[0] in "AEIO" else "a", v.type, v.name]
	return ""


func _unknown_spawn(e: Dictionary, text: String) -> String:
	var toks := _toks(e.file)
	for f: Dictionary in _parts(e.file).funcs:
		for s: Dictionary in f.statements:
			if s.line == e.line and _makes(toks, s) and toks[s.from + 2].text in ["=", ":="]:
				var script := _spawned(e.file, toks, s.from + 3, s.to - 4)
				if _simulated(script):
					return "Give %s a `class_name`, and write `as` that class after `instantiate()`." % script.get_file()
				if _headers.has(script):
					return "The match spawns this scene, and its root's script, %s, isn't simulated. Make it simulated too." % script.get_file()
	return text


func _leave_word(path: String, line: int, code: String, text: String) -> void:
	var key := "%s:%d:%s" % [path, line, code]
	if not _said.has(key) and not left.any(func(l: Dictionary) -> bool: return l.path == path and l.line == line and l.text == text):
		_said[key] = true
		left.append({"path": path, "line": line, "code": code, "text": text})
