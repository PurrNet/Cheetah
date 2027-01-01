## Reads a GDScript file into what the lowering needs: its class name, what it extends, its fields, statics, constants,
## signals, what its attributes say (`#@simulate`, `#@on(damaged)`, `#@command`: PurrGDAttributes) and the calls in
## `_ready` that did before them (`Simulated.on`, `local`, `verified`, `command`), and its simulated functions'
## statements and expressions, each with its line and column (1-based). Godot's own parser is never reached from an
## addon, so this reads the language itself; what it doesn't know is an error at its line, never a guess.
@tool
class_name PurrGDParser
extends RefCounted

var errors: Array[Dictionary] = []
var _file := ""
var _source := ""
var _toks: Array = []
var _i := 0
var _bound_sim := {}     # function names the match runs, by an attribute or a call in `_ready` (own or inherited)
var _local_commands := {} # Typed signatures, arbitrary local bodies
var _bound_local := {}   # function names this machine runs as a signal is emitted or a field changes
var _view_calls := {}    # function names simulated code calls to run here (`#@view_call`)
var _misplaced: Array = []
var _car := false        # The script is a car's (SimulatedVehicleBody3D): what `$` is told there is about its wheels
var _shapes := {}        # path: the field made for a collision shape written where it's used (`$Door.disabled = true`)
var _rays := {}          # ...and for a RayCast (`$Ground.is_colliding()`)
var _navs := {}          # ...and for an obstacle, a region of the ground or a link (`$NavigationObstacle3D.radius`)
## What a node of the project's scenes is: takes the script's file and the node's path from there (PurrBuild._kind_in_scenes)
var kind_finder: Callable
var _nodeless := false   # Reading a static function, which has no node for `$` to start from
var _abstract := false   # An `@abstract` was read, and not yet the function or class it is of
var _exported_here := false   # Reading an exported variable of a Resource's, whose file has its value whatever its setter does


## {file, name, extends, extends_path, extends_line, line, fields, statics, funcs, signals, consts, bindings, commands,
## filters (the functions under `#@should_predict`: [{name, line, col}]), misplaced_bindings, field_marks (what its attributes say of an input's fields, as PurrLower.guess_marks), ready_lines
## (`_ready`'s first and last line, none without one), errors}. `inherited_bound`:
## function names bound as simulated on ancestor scripts. `known`: the tokens of what was read before, by its text.
func parse(source: String, file: String, inherited_bound := {}, known := {}) -> Dictionary:
	_file = file
	_source = source
	_toks = read(source, known)
	_i = 0
	_bound_sim = inherited_bound.duplicate()
	_bound_local = {}
	_local_commands = {}
	_view_calls = {}
	_misplaced = []
	_shapes = {}
	_rays = {}
	_navs = {}
	_nodeless = false
	var c := {"file": file, "name": "", "named": false, "extends": "", "extends_path": "", "extends_line": 1, "line": 1,
		"fields": [], "statics": [], "funcs": [], "signals": [], "consts": [], "enums": [], "classes": [],
		"bindings": [], "commands": [], "view_calls": [], "filters": [], "field_marks": [], "misplaced_bindings": _misplaced,
		"has_ready": false, "ready_static": false, "ready_lines": [], "errors": errors}
	if not errors.is_empty():
		return c
	# Pass 1: read the attributes, and `_ready`'s top `Simulated.on` / `local` / `verified` / `command` calls, so Pass 2
	# knows which functions are simulated regardless of declaration order.
	_scan_ready(c)
	if errors.is_empty():
		_read_attributes(c)
		errors.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line)
	if not errors.is_empty():
		return c
	_i = 0
	var exported := false
	var rpc_tok := {}
	while _peek().k != "eof" and errors.is_empty():
		var t: Dictionary = _peek()
		if t.k == "newline":
			_i += 1
		elif t.k == "annotation":
			_i += 1
			if t.text.begins_with("@export"):
				exported = true
			if t.text == "@abstract":
				_abstract = true
			if t.text == "@rpc":
				rpc_tok = t
			_skip_parens()
			if t.text == "@tool":
				_error(t, "PGD0030", "Remove `@tool`. The editor never runs simulated code.")
		elif _is(t, "class_name"):
			_i += 1
			c.name = _expect_ident().text
			c.named = true
			_abstract = false   # the class's own
			c.line = t.line
		elif _is(t, "extends"):
			_i += 1
			var e: Dictionary = _next()
			c.extends = e.text if e.k == "ident" else e.text.get_file().get_basename()
			c.extends_path = e.text if e.k == "str" else ""   # `extends "res://enemy.gd"`: found by its file
			c.extends_line = t.line
			_car = c.extends == "SimulatedVehicleBody3D"
			_nodeless = c.extends in ["SimulatedInput", "SimulatedSystem"]
		elif _is(t, "var"):
			var f := _var_decl(true)
			f["export"] = exported
			exported = false
			if f.has("getter"):
				c.funcs.append(_getter(f))
				continue
			c.fields.append(f)
		elif _is(t, "const"):
			c.consts.append(_const_decl())
		elif _is(t, "static"):
			_i += 1
			if _is(_peek(), "var"):
				var sf := _var_decl(true)
				sf["static"] = true
				sf["export"] = false
				exported = false
				c.statics.append(sf)
			else:
				_nodeless = true
				var f := _func(not rpc_tok.is_empty(), true)
				_nodeless = c.extends in ["SimulatedInput", "SimulatedSystem"]
				f["rpc"] = not rpc_tok.is_empty()
				if not rpc_tok.is_empty():
					f["rpc_line"] = rpc_tok.line
					f["rpc_col"] = rpc_tok.col
				rpc_tok = {}
				c.funcs.append(f)
		elif _is(t, "func"):
			var began := _i
			var f := _func(not rpc_tok.is_empty(), false)
			if c.extends == "SimulatedInput" and not errors.is_empty():
				# Plain code calls an input's functions too: what the match can't have is said where the match calls one
				f = {"name": _toks[began + 1].text, "params": [], "ret": "", "body": [], "line": t.line, "read": false,
					"static": false, "problem": errors[0]}
				errors.clear()
				_i = began
				_skip_func(false)
			f["rpc"] = not rpc_tok.is_empty()
			if not rpc_tok.is_empty():
				f["rpc_line"] = rpc_tok.line
				f["rpc_col"] = rpc_tok.col
			rpc_tok = {}
			_abstract = false
			c.funcs.append(f)
		elif _is(t, "signal"):
			_i += 1
			var name := _expect_ident()
			var s := {"name": name.text, "params": [], "line": t.line, "col": name.col}
			if _accept("("):
				while not _is(_peek(), ")") and _peek().k != "eof":
					var p := _expect_ident()
					var param := {"name": p.text, "type": "", "line": p.line, "col": p.col}
					if _accept(":"):
						param.type = _type()
					s.params.append(param)
					if not _accept(","):
						break
				_expect(")")
			_end_line()
			c.signals.append(s)
		elif _is(t, "enum"):
			_parse_enum(c)
		elif _is(t, "class"):
			_data_class(c)
		else:
			_error(t, "PGD0033", "Unexpected `%s`." % t.text)
			return c
	if c.name == "":
		c.name = PurrSchema.class_of_file(file)
		if not c.name.is_valid_ascii_identifier():
			_error({"line": c.extends_line}, "PGD0035", ("This script has no `class_name`, and its file's name, `%s`, can't be one in a simulated script. "
				+ "Give it a `class_name` with only the letters a to z, digits and `_`, e.g. `class_name Player`.") % file.get_file())
	c.fields.append_array(_shapes.values() + _rays.values() + _navs.values())
	return c


# `const NAME: T = value` / `const NAME := value`: a constant of the game, its value worked out as it's built
func _const_decl() -> Dictionary:
	var t := _next()
	var name := _expect_ident()
	var k := {"name": name.text, "type": "", "value": null, "line": t.line, "col": name.col}
	if _accept(":="):
		k.value = _expr()
	else:
		if _accept(":"):
			k.type = _type()
		_expect("=")
		k.value = _expr()
	_end_line()
	if k.type == "" and k.value != null:
		k.type = _literal_type(k.value)
	return k


## A Resource's script, as the match has one (PurrLowerResources): {file, name, line, fields, funcs, consts, enums, problems, errors}.
## A variable has whether it is exported at `export`. What the match can't have of it is no error, as only what simulated code uses
## matters: a variable's reason is in `problems` by its name, and a function's in the function, at `problem`
func resource_class(source: String, file: String, known := {}) -> Dictionary:
	_file = file
	_source = source
	_toks = read(source, known)
	_i = 0
	_nodeless = true
	var c := {"file": file, "name": "", "line": 1, "fields": [], "statics": [], "funcs": [], "consts": [], "enums": [], "classes": [], "problems": {}, "errors": errors}
	if not errors.is_empty():
		return c
	var exported := false
	while _peek().k != "eof":
		var t: Dictionary = _peek()
		var began := _i
		if t.k == "annotation":
			_i += 1
			_abstract = _abstract or t.text == "@abstract"
			exported = exported or t.text.begins_with("@export") and not t.text in ["@export_group", "@export_subgroup", "@export_category", "@export_tool_button"]
			_skip_parens()
			continue
		elif _is(t, "class_name"):
			_i += 1
			c.name = _expect_ident().text
			c.line = t.line
			_abstract = false   # the class's own
		elif _is(t, "var"):
			_exported_here = exported
			var v := _var_decl(true)
			_exported_here = false
			v["export"] = exported
			if v.name.begins_with("_"):
				c.problems[v.name] = "starts with `_`, which marks what only this machine has"
			elif not errors.is_empty():
				c.problems[v.name] = "can't be read: %s" % errors[0].message
			elif v.has("unread"):
				c.problems[v.name] = "has a getter, which only this machine runs. Make it a function, which simulated code can call"
			elif v.has("getter"):
				c.funcs.append(_getter(v))
			else:
				c.fields.append(v)
			exported = false
		elif _is(t, "const"):
			var k := _const_decl()
			if errors.is_empty():
				c.consts.append(k)
		elif _is(t, "enum"):
			_parse_enum(c)
		elif _is(t, "func") or _is(t, "static") and _is(_peek(1), "func"):
			var fixed := _accept("static")
			var fn: String = _peek(1).text
			_bound_sim = {fn: true}   # whatever its name begins with
			var f := _func(false, fixed)
			_abstract = false
			if not errors.is_empty():
				f = {"name": fn, "params": [], "ret": "", "body": [], "line": t.line, "read": false, "static": fixed, "problem": errors[0]}
			c.funcs.append(f)
		elif t.k == "newline":
			_i += 1
		else:   # `extends`, a static variable, a signal, a class
			_skip_func(false)
		if not errors.is_empty():
			errors.clear()
			_i = began
			_skip_func(false)
		_i = maxi(_i, began + 1)
	return c


# Whether the class here is this machine's: `class _Popup extends Label:`, whose name starts with `_` and which extends a
# class of Godot's, or a script, and not another data class
func _shown_class() -> bool:
	if not _peek(1).text.begins_with("_"):
		return false
	var at := 2 if _is(_peek(2), "extends") else 3   # `class _Popup: extends Label`, or on the first line of its block
	while at < 6 and _peek(at).k in ["newline", "indent"]:
		at += 1
	if not _is(_peek(at), "extends") or _peek(at + 1).text == "RefCounted":
		return false
	for i in _toks.size() - 1:
		if _is(_toks[i], "class") and _toks[i + 1].text == _peek(at + 1).text:
			return false
	return true


# `class Slot:`, a data class of the game's (PurrLowerData): its fields and all its functions, `_init` too, as the match
# runs each of them
func _data_class(c: Dictionary) -> void:
	if _shown_class():
		_skip_func(false)
		return
	var kw := _expect("class")
	var name := _expect_ident()
	var d := {"name": name.text, "extends": "", "fields": [], "funcs": [], "line": kw.line, "col": name.col, "file": _file}
	if _accept("extends"):
		d.extends = _type()
	if not _accept(":"):
		_end_line()   # `class Marker extends RefCounted`, with nothing in it
		c.classes.append(d)
		return
	if _peek().k != "newline":   # `class Marker: pass`
		_expect("pass")
		_end_line()
		c.classes.append(d)
		return
	_i += 1
	if not _accept_kind("indent"):
		_error(_peek(), "PGD0040", "Indent the block under the line that opens it.")
		return
	const ONLY := "`%s` can't be in a data class. It holds typed fields and functions: move this to the script around it."
	while _peek().k != "dedent" and _peek().k != "eof" and errors.is_empty():
		var t: Dictionary = _peek()
		if t.k == "newline":
			_i += 1
		elif _is(t, "pass"):
			_i += 1
			_end_line()
		elif _is(t, "extends") and d.fields.is_empty() and d.funcs.is_empty():
			_i += 1
			d.extends = _type()
			_end_line()
		elif _is(t, "var"):
			if _peek(1).text.begins_with("_"):
				_error(_peek(1), "PGD0123", "`%s` starts with `_`, which marks what only this machine has, and the match holds a whole `%s`. Remove the `_`." % [_peek(1).text, d.name])
				return
			var f := _var_decl(true)
			if f.has("getter"):
				_error(f, "PGD0123", "A data class's field can't be a property. Make `%s` a function: `func %s() -> %s:`." % [f.name, f.name, f.type])
				return
			d.fields.append(f)
		elif _is(t, "func") or (_is(t, "static") and _is(_peek(1), "func")):
			var fixed := _accept("static")
			var fn: String = _peek(1).text
			var was: bool = _bound_sim.has(fn)
			_bound_sim[fn] = true   # it's the match's, whatever its name begins with
			var f := _func(false, fixed)
			if not was:
				_bound_sim.erase(fn)
			d.funcs.append(f)
		else:
			_error(t, "PGD0123", ONLY % t.text)
			return
	_accept_kind("dedent")
	c.classes.append(d)


func _parse_enum(c: Dictionary) -> void:
	var kw := _expect("enum")
	var ename := ""
	if _peek().k == "ident":
		ename = _next().text
	_expect("{")
	var members: Array = []
	var member_vals := {}
	var next_val := 0
	while _peek().k != "eof" and errors.is_empty():
		while _peek().k == "newline":
			_i += 1
		if _is(_peek(), "}"):
			break
		var m := _expect_ident()
		if not errors.is_empty():
			return
		var val := next_val
		if _accept("="):
			var vexpr := _expr()
			if not errors.is_empty():
				return
			var ev := _eval_enum_int(vexpr, member_vals)
			if not ev.ok:
				_error(m, "PGD0032", "The value of `%s` must be an integer constant." % m.text)
				return
			val = ev.val
		member_vals[m.text] = val
		members.append({"name": m.text, "value": val, "line": m.line, "col": m.col})
		next_val = val + 1
		while _peek().k == "newline":
			_i += 1
		if not _accept(","):
			break
	while _peek().k == "newline":
		_i += 1
	_expect("}")
	_end_line()
	if ename == "":
		for m in members:
			var lit := {"k": "num", "text": str(abs(m.value)), "is_float": false, "line": m.line, "col": m.col}
			var val_node: Dictionary = {"k": "unary", "op": "-", "e": lit, "line": m.line, "col": m.col} if m.value < 0 else lit
			c.consts.append({"name": m.name, "type": "int", "value": val_node, "line": m.line, "col": m.col})
	else:
		c.enums.append({"name": ename, "members": members, "line": kw.line, "col": kw.col})


func _eval_enum_int(e: Dictionary, known: Dictionary) -> Dictionary:
	if e.is_empty():
		return {"ok": false, "val": 0}
	match e.k:
		"num":
			if e.get("is_float", false):
				return {"ok": false, "val": 0}
			var txt: String = str(e.text).replace("_", "")
			if txt.begins_with("0x") or txt.begins_with("0X"):
				return {"ok": true, "val": txt.hex_to_int()}
			if txt.begins_with("0b") or txt.begins_with("0B"):
				return {"ok": true, "val": txt.bin_to_int()}
			return {"ok": true, "val": int(txt)}
		"name":
			if known.has(e.id):
				return {"ok": true, "val": int(known[e.id])}
			return {"ok": false, "val": 0}
		"paren":
			return _eval_enum_int(e.e, known)
		"unary":
			var sub := _eval_enum_int(e.e, known)
			if not sub.ok:
				return sub
			match e.op:
				"-": return {"ok": true, "val": -sub.val}
				"+": return {"ok": true, "val": sub.val}
				"~": return {"ok": true, "val": ~sub.val}
			return {"ok": false, "val": 0}
		"binary":
			var l := _eval_enum_int(e.l, known)
			var r := _eval_enum_int(e.r, known)
			if not l.ok or not r.ok:
				return {"ok": false, "val": 0}
			match e.op:
				"+": return {"ok": true, "val": l.val + r.val}
				"-": return {"ok": true, "val": l.val - r.val}
				"*": return {"ok": true, "val": l.val * r.val}
				"<<": return {"ok": true, "val": l.val << r.val}
				">>": return {"ok": true, "val": l.val >> r.val}
				"|": return {"ok": true, "val": l.val | r.val}
				"&": return {"ok": true, "val": l.val & r.val}
				"^": return {"ok": true, "val": l.val ^ r.val}
			return {"ok": false, "val": 0}
	return {"ok": false, "val": 0}


## Lightweight scan of what a script has the match run (`#@simulate`, `#@on`, `#@command`) so child scripts
## know which function names they may override even before their parent is fully lowered.
static func quick_bound_names(source: String, known := {}) -> Dictionary:
	var p := new()
	p._source = source
	p._toks = p.read(source, known)
	if not p.errors.is_empty():
		return {}
	var dummy := {"extends": "", "bindings": [], "commands": [], "view_calls": [], "filters": [], "field_marks": []}
	p._scan_ready(dummy)
	p._read_attributes(dummy)
	return p._bound_sim




## Each `Simulated.worker(<first argument>, ...)`, `Simulated.start_worker(<it>, ...)` and
## `Simulated.worker_priority(<it>, ...)` written in a script, of any kind: this machine's code isn't parsed, and it is
## where a worker is started. [{kind, line, col, names, text}]: `kind` the call's name
## (`worker`, `start_worker`, `worker_priority`), `names` the first argument's dotted names (`build_heights`;
## `Terrain`, `build_heights`), none where it is anything else, and `text` as it is written. Text and comments aren't
## code.
static func worker_refs(source: String) -> Array:
	var out := []
	if not source.contains("worker") and not source.contains("native"):
		return out
	# Made for each script, not kept in a static var: Godot never frees an object a static var holds, so it leaked at exit
	var call := RegEx.create_from_string("\\bSimulated\\s*\\.\\s*(worker|start_worker|worker_priority|native)\\s*\\(")
	var found := call.search_all(source)
	if found.is_empty():
		return out
	var n := source.length()
	var next := 0                    # the next of `found` not yet reached
	var line := 1
	var line_at := 0                 # where the line began
	var i := 0
	while i < n and next < found.size():
		var m: RegExMatch = found[next]
		if i > m.get_start():
			next += 1                # it began inside text or a comment
			continue
		if i == m.get_start():
			next += 1
			out.append(_worker_ref(source, m.get_string(1), m.get_end(), line, i - line_at + 1))
		var ch := source[i]
		if ch == "\n":
			line += 1
			line_at = i + 1
			i += 1
		elif ch == "#":
			while i < n and source[i] != "\n":
				i += 1
		elif ch == "\"" or ch == "'":
			var raw := i > 0 and source[i - 1] == "r"
			var close := ch.repeat(3) if source.substr(i, 3) == ch.repeat(3) else ch
			i += close.length()
			while i < n and source.substr(i, close.length()) != close:
				if source[i] == "\\" and not raw:
					i += 1
				if i < n and source[i] == "\n":
					line += 1
					line_at = i + 1
				i += 1
			i += close.length()
		else:
			i += 1
	return out


# The first argument of a `Simulated.<kind>(` that opens before `at`
static func _worker_ref(source: String, kind: String, at: int, line: int, col: int) -> Dictionary:
	var n := source.length()
	var i := at
	var names := PackedStringArray()
	var plain := true
	while plain:
		while i < n and source[i] in [" ", "\t", "\r", "\n"]:
			i += 1
		var from := i
		while i < n and _word(source[i]):
			i += 1
		if i == from or _digit(source[from]):
			plain = false
			break
		names.append(source.substr(from, i - from))
		while i < n and source[i] in [" ", "\t", "\r", "\n"]:
			i += 1
		if i < n and source[i] == ".":
			i += 1
			continue
		plain = i < n and (source[i] == "," or source[i] == ")")
		break
	# As it is written, to its comma or the call's end, for what is said of it
	var depth := 0
	var end := at
	while end < n and end - at < 80:
		var ch := source[end]
		if ch in ["(", "[", "{"]:
			depth += 1
		elif ch in [")", "]", "}"]:
			if depth == 0:
				break
			depth -= 1
		elif (ch == "," and depth == 0) or ch == "\n":
			break
		end += 1
	return {"kind": kind, "line": line, "col": col, "names": names if plain else PackedStringArray(),
		"text": source.substr(at, end - at).strip_edges()}


## The first only: what follows a line the parser couldn't read would be guesses
func _error(t: Dictionary, code: String, message: String) -> void:
	if not errors.is_empty():
		return
	errors.append({"file": _file, "line": t.get("line", 0), "col": t.get("col", 1), "code": code, "message": message})


# What is wrong with one attribute says nothing of the next, so each is told
func _mark_error(t: Dictionary, message: String) -> void:
	errors.append({"file": _file, "line": t.get("line", 0), "col": t.get("col", 1), "code": PurrGDAttributes.CODE, "message": message})


# ---------------------------------------------------------------------------
# Pass 1: `_ready`'s top registration statements

const REG_KINDS := ["on", "local", "verified", "changed", "changed_local", "changed_verified", "command", "position", "rotation",
	"match_result", "view_call", "view_call_verified"]


# Godot's own callbacks, which Godot runs on this machine whatever is above them
const GODOTS_OWN := ["_init", "_ready", "_process", "_physics_process", "_input", "_unhandled_input", "_unhandled_key_input", "_shortcut_input",
	"_gui_input", "_enter_tree", "_exit_tree", "_notification", "_draw", "_static_init"]


# The attributes above the script's functions and fields, each as the call in `_ready` that says the same has it, with
# `mark`. A script's run in the order its functions are written, after those its `_ready` names
func _read_attributes(c: Dictionary) -> void:
	if not PurrGDAttributes.may_have(_source):
		return
	var results := []
	var result_at := {}
	for its: Dictionary in PurrGDAttributes.read(_source, _toks, self):
		var first: Dictionary = its.marks[0]
		if its.cls != "":
			_mark_error(first, "`%s` is in the class `%s`, whose functions and fields take no attributes. Put `#@%s` above one of the script's own." % [its.name, its.cls, first.name])
			continue
		var its_name := {"k": "name", "id": its.name, "line": its.line, "col": its.col}
		if its.kind == PurrGDAttributes.FIELD:
			for m: Dictionary in its.marks:
				if m.name in PurrGDAttributes.OF_INPUT:
					c.field_marks.append({"mark": m.name, "name": its.name, "value": "".join(m.args.map(func(t: Dictionary) -> String: return t.text)),
						"line": m.line, "col": m.col})
				elif m.name == "match_result":
					results.append(its_name)
					result_at = m if result_at.is_empty() else result_at
				else:
					c.bindings.append(_rec(m, m.name, [its_name], []))
		elif its.name in GODOTS_OWN:
			_mark_error(first, "`%s` is Godot's own, which it runs on this machine. Give `#@%s` a function of its own, like `func %s`." % [
				its.name, first.name, {"simulate": "_step(delta: float)", "should_predict": "_near(player: int) -> bool"}.get(first.name, "_hurt()")])
		else:
			var heard := {}
			for marks: Array in its.runs:
				_read_run(c, its_name, marks, heard)
	if not results.is_empty():
		c.bindings.append(_rec(result_at, "match_result", results, []))


# One line of attributes that has a function run. `heard`: the signals and fields the lines above it named
func _read_run(c: Dictionary, its_name: Dictionary, marks: Array, heard: Dictionary) -> void:
	var has := {}
	var orders := []
	for m: Dictionary in marks:
		has[m.name] = m
		if m.name in ["after", "before"]:
			var given := _args_of(m)
			if given.is_empty():
				return
			orders.append({"name": m.name, "args": given, "line": m.line, "col": m.col})
	if has.has("command"):
		var chain := []
		for word: Array in [["sender", "with_sender"], ["with_ownership", "with_ownership"], ["secret", "secret"], ["dev", "dev"], ["local", "local"]]:
			if has.has(word[0]):
				chain.append({"name": word[1], "args": [], "line": has[word[0]].line, "col": has[word[0]].col})
		c.commands.append(_rec(has.command, "command", [its_name], chain))
		if has.has("local"):
			_local_commands[its_name.id] = true
			_bound_local[its_name.id] = true
		else:
			_bound_sim[its_name.id] = true
		return
	if has.has("view_call"):
		c.view_calls.append(_rec(has.view_call, "view_call_verified" if has.has("verified") else "view_call", [its_name], []))
		_view_calls[its_name.id] = true
		return
	if has.has("should_predict"):
		c.filters.append({"name": its_name.id, "line": has.should_predict.line, "col": has.should_predict.col})
		_bound_sim[its_name.id] = true
		return
	var kind: String = "" if not has.has("local") else "verified" if has.has("verified") else "local"
	for m: Dictionary in marks:
		var named := ""
		if m.name == "simulate":
			var at := {"line": m.line, "col": m.col}
			c.bindings.append(_rec(m, "on", [{"k": "attr", "obj": {"k": "name", "id": "Simulated"}.merged(at), "name": "tick"}.merged(at), its_name], orders))
		elif m.name == "on":
			var given := _args_of(m)
			if given.is_empty():
				return
			if given.size() != 1 or not given[0].k in ["name", "attr"]:
				_mark_error(m, "`#@on` takes one signal: `#@on(damaged)`. For several, write one `@on` each: `#@on(damaged) @on(healed)`.")
				return
			if given[0].k == "name" and given[0].id == "tick" or given[0].k == "attr" and given[0].name == "tick":
				_mark_error(given[0], "A function that runs every tick is `#@simulate`. Write that above `%s`." % its_name.id)
				return
			c.bindings.append(_rec(m, "on" if kind == "" else kind, [given[0], its_name], orders))
			named = "#@on(%s)" % signal_text(given[0])
		elif m.name == "on_changed":
			var given := _args_of(m)
			if given.is_empty():
				return
			if given.size() != 1 or given[0].k != "name":
				_mark_error(m, "`#@on_changed` takes a field by its name, without quotes: `#@on_changed(%s)`." % (
					given[0].text if given.size() == 1 and given[0].k == "str" and given[0].text != "" else "hp"))
				return
			c.bindings.append(_rec(m, "changed" if kind == "" else "changed_" + kind,
				[{"k": "str", "text": given[0].id, "line": given[0].line, "col": given[0].col}, its_name], orders))
			named = "#@on_changed(%s)" % given[0].id
		if named != "":
			if heard.has(named + kind):
				_mark_error(m, "`%s` has `%s` twice, and would run twice. Remove one." % [its_name.id, named])
				return
			heard[named + kind] = true
	if has.has("local"):
		_bound_local[its_name.id] = true
	else:
		_bound_sim[its_name.id] = true


## A signal as an attribute names it: `damaged`, `Simulated.player_joined`, and `Probe.poked` for a static system's
## `func(p: Probe): return p.poked`. "" for what is no signal's name
static func signal_text(e: Dictionary) -> String:
	if e.k == "name":
		return e.id
	if e.k == "attr" and e.obj.k == "name":
		return e.name if e.obj.id == "self" else "%s.%s" % [e.obj.id, e.name]
	if e.k == "lambda" and e.params.size() == 1 and e.toks.size() == 4 and e.toks[3].k == "ident":
		return "%s.%s" % [e.params[0].type, e.toks[3].text] if e.params[0].type != "" else ""
	return ""


static func _rec(at: Dictionary, kind: String, args: Array, chain: Array) -> Dictionary:
	return {"kind": kind, "args": args, "chain": chain, "line": at.line, "col": at.col, "mark": true}


# What an attribute takes, as expressions: none, once it's told, for what can't be read
func _args_of(mark: Dictionary) -> Array:
	var reader: PurrGDParser = PurrGDParser.new()
	var last: Dictionary = mark.args.back()
	reader._toks = mark.args + [{"k": "eof", "text": "", "line": last.line, "col": last.col + last.text.length(), "pos": last.end, "end": last.end}]
	var out := [reader._expr()]
	while reader.errors.is_empty() and reader._accept(","):
		out.append(reader._expr())
	if reader.errors.is_empty() and reader._peek().k == "eof":
		return out
	_mark_error(mark, "`#@%s(%s)` can't be read. Write it like `%s`." % [mark.name, " ".join(mark.args.map(func(t: Dictionary) -> String: return t.text)), PurrGDAttributes.written(mark.name)])
	return []


func _scan_ready(c: Dictionary) -> void:
	var depth := 0
	var idx := 0
	var n := _toks.size()
	while idx < n:
		var t: Dictionary = _toks[idx]
		if t.k == "indent":
			depth += 1
		elif t.k == "dedent":
			depth = maxi(depth - 1, 0)
		elif depth == 0 and _is(t, "func") and idx + 1 < n and _toks[idx + 1].k == "ident" and _toks[idx + 1].text == "_ready":
			c["has_ready"] = true
			c["ready_static"] = idx > 0 and _is(_toks[idx - 1], "static")
			_i = idx + 2
			_skip_parens()
			if _accept("->"):
				while _peek().k != "eof" and not _is(_peek(), ":") and _peek().k != "newline":
					_i += 1
			if not _accept(":"):
				return
			c["ready_lines"] = [t.line, _block_last_line(_i)]
			_parse_ready_body(c)
			return
		idx += 1


# The last line of the block that starts at the token `at`, after a function's `:`: the rest of that line, or the
# indented lines under it
func _block_last_line(at: int) -> int:
	var n := _toks.size()
	var i := mini(at, n - 1)
	var last: int = _toks[i].line
	if _toks[i].k != "newline":
		while i < n and _toks[i].k != "newline" and _toks[i].k != "eof":
			last = _toks[i].line
			i += 1
		return last
	i += 1
	var depth := 0
	while i < n and _toks[i].k != "eof":
		var k: String = _toks[i].k
		if k == "indent":
			depth += 1
		elif k == "dedent":
			depth -= 1
			if depth <= 0:
				break
		elif depth == 0:
			break
		elif k != "newline":
			last = _toks[i].line
		i += 1
	return last


func _parse_ready_body(c: Dictionary) -> void:
	if _peek().k != "newline":
		# Single-line `_ready`: `func _ready(): Simulated.on(tick, _move)`
		if _is_reg_start(_i):
			_parse_reg_stmt(c)
		else:
			var from := _i
			while _peek().k != "newline" and _peek().k != "eof":
				_i += 1
			_scan_misplaced(from, _i)
		return
	_i += 1
	if _peek().k != "indent":
		return
	_i += 1
	var depth := 1
	# Top of `_ready`: consecutive registration statements (`Simulated.on` / `local` / `verified` / `command`)
	while _peek().k != "eof" and depth > 0 and errors.is_empty():
		var t: Dictionary = _peek()
		if t.k == "newline":
			_i += 1
			continue
		if t.k == "dedent":
			depth -= 1
			_i += 1
			continue
		if _is(t, "pass"):
			_i += 1
			_end_line()
			continue
		if depth == 1 and _is_reg_start(_i):
			_parse_reg_stmt(c)
			continue
		if depth == 1 and _is_worker_priority(_i):
			# `Simulated.worker_priority(build, Simulated.BACKGROUND)`: this machine's, and no binding. It may stand
			# among them; `worker_refs` reads the function it names
			_i += 3
			_skip_parens()
			_end_line()
			continue
		# Reached non-registration code in `_ready` (e.g. `if`, a loop, or view setup): scan the rest for misplaced
		# `Simulated.on` / `local` / `verified` / `command` calls and skip it.
		var rest_from := _i
		while _peek().k != "eof" and depth > 0:
			var k: Dictionary = _next()
			if k.k == "indent":
				depth += 1
			elif k.k == "dedent":
				depth -= 1
		_scan_misplaced(rest_from, _i)
		return


func _is_reg_start(at: int) -> bool:
	return at + 3 < _toks.size() \
		and _toks[at].k == "ident" and _toks[at].text == "Simulated" \
		and _is(_toks[at + 1], ".") \
		and _toks[at + 2].k == "ident" and _toks[at + 2].text in REG_KINDS \
		and _is(_toks[at + 3], "(")


func _is_worker_priority(at: int) -> bool:
	return at + 3 < _toks.size() \
		and _toks[at].k == "ident" and _toks[at].text == "Simulated" \
		and _is(_toks[at + 1], ".") \
		and _toks[at + 2].k == "ident" and _toks[at + 2].text == "worker_priority" \
		and _is(_toks[at + 3], "(")


func _parse_reg_stmt(c: Dictionary) -> void:
	var start: Dictionary = _peek()
	var e := _expr()
	var last: int = _toks[_i - 1].line
	_end_line()
	if not errors.is_empty():
		return
	# Unwrap chained calls: `Simulated.on(tick, _move).after(_prep).before(Player)` -> root + chain
	var chain := []
	var cur := e
	while cur.k == "call" and cur.callee.k == "attr":
		if cur.callee.obj.k == "name" and cur.callee.obj.id == "Simulated" and cur.callee.name in REG_KINDS:
			chain.reverse()
			var rec := {"kind": cur.callee.name, "args": cur.args, "chain": chain, "line": start.line, "col": start.col, "last": last}
			if cur.callee.name in ["view_call", "view_call_verified"]:
				c.view_calls.append(rec)
				if cur.args.size() >= 1 and cur.args[0].k == "name":
					_view_calls[cur.args[0].id] = true
			elif cur.callee.name == "command":
				c.commands.append(rec)
				if cur.args.size() >= 1 and cur.args[0].k == "name":
					if chain.any(func(mark: Dictionary) -> bool: return mark.name == "local"):
						_local_commands[cur.args[0].id] = true
						_bound_local[cur.args[0].id] = true
					else:
						_bound_sim[cur.args[0].id] = true
			else:
				c.bindings.append(rec)
				if cur.callee.name in ["on", "local", "verified", "changed", "changed_local", "changed_verified"] and cur.args.size() >= 2 and cur.args[1].k == "name":
					if cur.callee.name in ["on", "changed"]:
						_bound_sim[cur.args[1].id] = true
					else:
						_bound_local[cur.args[1].id] = true
			return
		chain.append({"name": cur.callee.name, "args": cur.args, "line": cur.callee.line, "col": cur.callee.col})
		cur = cur.callee.obj
	_misplaced.append({"kind": "on", "line": start.line, "col": start.col, "in_ready": true})


func _scan_misplaced(from: int, to: int) -> void:
	for k in range(from, mini(to, _toks.size() - 3)):
		if _is_reg_start(k):
			_misplaced.append({"kind": _toks[k + 2].text, "line": _toks[k].line, "col": _toks[k].col})


# ---------------------------------------------------------------------------
# Tokens: an indented line's start says INDENT or DEDENT; brackets join lines

const KEYWORDS := ["var", "const", "func", "static", "class_name", "extends", "if", "elif", "else", "while", "for",
	"in", "return", "pass", "break", "continue", "and", "or", "not", "true", "false", "null", "self", "signal",
	"enum", "class", "match", "await", "is", "as"]
const OPS := ["**=", "<<=", ">>=", "**", "==", "!=", "<=", ">=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=",
	"^=", "->", ":=", "<<", ">>", "+", "-", "*", "/", "%", "<", ">", "=", "!", "(", ")", "[", "]", "{", "}", ",",
	".", ":", ";", "&", "|", "^", "~"]


# What a character can be part of, by its code: a script is read a character at a time, on every save
const _WORD := 1    # a name's
const _DIGIT := 2
const _BLANK := 4   # within a line
const _OP := 8      # an operator's

static var _kinds := _kinds_of_characters()
static var _keywords := _set_of(KEYWORDS)
static var _ops := _set_of(OPS)


static func _set_of(words: Array) -> Dictionary:
	var its := {}
	for word in words:
		its[word] = true
	return its


static func _kinds_of_characters() -> PackedByteArray:
	var kinds := PackedByteArray()
	kinds.resize(128)
	for c in range(128):
		var ch := char(c) if c > 0 else ""
		if ch.is_valid_ascii_identifier():
			kinds[c] |= _WORD
		if c >= 48 and c <= 57:
			kinds[c] |= _WORD | _DIGIT
	for op in OPS:
		for i in op.length():
			kinds[op.unicode_at(i)] |= _OP
	for c in [32, 9, 13]:
		kinds[c] |= _BLANK
	return kinds


## What a script's first lines say of it: {name, extends, extends_path}, each "" where they don't. `extends` is the class
## it names (the first name of `Outer.Inner`), `extends_path` the script's file where it's named by that. Reads no further
## than the first other declaration, and says nothing of a script it can't read: what comes before that still counts.
## A name Purr can't have (`Größe`) is read all the same, so the script is found and parse() says what's wrong with it.
static func read_header(source: String) -> Dictionary:
	var p := new()
	p._toks = p._tokens(source, true)
	var h := {"name": "", "extends": "", "extends_path": ""}
	while p._peek().k != "eof":
		var t := p._next()
		if t.k == "annotation":
			p._skip_parens()
		elif p._is(t, "class_name") and h.name == "" and p._peek().k == "ident":
			h.name = p._next().text
		elif p._is(t, "extends") and h.extends == "" and h.extends_path == "" and p._peek().k in ["ident", "str"]:
			var parent := p._next()
			h["extends" if parent.k == "ident" else "extends_path"] = parent.text
			while p._accept("."):
				p._next()
		elif not t.k in ["newline", "indent", "dedent", "str"] and not p._is(t, ";"):
			break
	return h


## Under this, `known` has the components of the project's .purr files by each name a script has for one, `Duel.Player`
## and Godot's own `DuelPlayer`: the match's name for it
const COMPONENTS := "purr components"


## A text's tokens, which nobody writes to: `known`'s where it has them, kept there otherwise. A text that can't be read
## isn't kept, as each reader says what is wrong with it.
func read(source: String, known: Dictionary) -> Array:
	if known.has(source):
		return known[source]
	var toks := _tokens(source)
	if errors.is_empty():
		if known.has(COMPONENTS):
			toks = _components_named(toks, known[COMPONENTS])
		known[source] = toks
	return toks


# With the name of a .purr component as one name, the match's: a class like the scripts' own from here on
static func _components_named(toks: Array, names: Dictionary) -> Array:
	var starts := {}   # what one starts with: how many names the longest has
	for name: String in names:
		var parts := name.split(".")
		starts[parts[0]] = maxi(starts.get(parts[0], 0), parts.size())
	var out := []
	var i := 0
	while i < toks.size():
		var t: Dictionary = toks[i]
		var found := 0
		if t.k == "ident" and starts.has(t.text) and (out.is_empty() or out[-1].text != "."):
			var whole: String = t.text
			for n in range(1, starts[t.text] + 1):
				if n > 1:
					if i + 2 * n - 2 >= toks.size() or toks[i + 2 * n - 3].text != "." or toks[i + 2 * n - 2].k != "ident":
						break
					whole += "." + toks[i + 2 * n - 2].text
				if names.has(whole):
					found = 2 * n - 1
					t = t.merged({"text": names[whole], "end": toks[i + found - 1].end}, true)
		out.append(t)
		i += maxi(found, 1)
	return out


# Whether the character at `at` has a `\` of its own before it
static func _escaped(s: String, at: int) -> bool:
	var slashes := 0
	while at - slashes > 0 and s[at - slashes - 1] == "\\":
		slashes += 1
	return slashes % 2 == 1


# A text's `\n`, `\"` and `\u00e9` as what they stand for
static func _unescaped(s: String) -> String:
	if not "\\" in s:
		return s
	var out := ""
	var i := 0
	while i < s.length():
		if s[i] != "\\" or i + 1 >= s.length():
			out += s[i]
			i += 1
			continue
		var c := s[i + 1]
		i += 2
		if c == "u" or c == "U":
			var digits := 4 if c == "u" else 6
			out += String.chr(s.substr(i, digits).hex_to_int())
			i += digits
		elif c != "\n":   # (a `\` at a line's end joins it to the next)
			out += {"n": "\n", "t": "\t", "r": "\r", "a": String.chr(7), "b": String.chr(8), "f": String.chr(12), "v": String.chr(11)}.get(c, c)
	return out


# With `header`, only those before the first declaration that is neither `class_name` nor `extends`
func _tokens(s: String, header := false) -> Array:
	var out := []
	var indents := [0]
	var line := 1
	var line_end := -1   # the last line's "\n": a column is counted from it
	var path_at := -1   # where the text of a ^"NodePath" starts
	var i := 0
	var depth := 0
	var at_line_start := true
	var n := s.length()
	var kinds := _kinds
	var codes := s.to_utf32_buffer().to_int32_array()
	codes.append(0)   # after the last character, one that is part of nothing
	codes.append(0)
	var keywords := _keywords
	var ops := _ops
	while i < n:
		var code := codes[i]
		if at_line_start and depth == 0:
			var j := i
			while code == 32 or code == 9:
				j += 1
				code = codes[j]
			var width := j - i
			if j >= n or code == 10 or code == 35 or code == 13:
				# A blank or comment line says nothing of the indentation
				j = s.find("\n", j)
				if j < 0:
					j = n
				i = j + 1
				line_end = j
				line += 1
				continue
			i = j
			at_line_start = false
			if width > indents.back():
				indents.append(width)
				out.append({"k": "indent", "text": "", "line": line, "col": 1, "pos": i, "end": i})
			while width < indents.back():
				indents.pop_back()
				out.append({"k": "dedent", "text": "", "line": line, "col": 1, "pos": i, "end": i})
			if width != indents.back():
				_error({"line": line, "col": width + 1}, "PGD0034", "This line's indentation matches no block above it.")
				return out + [{"k": "eof", "text": "", "line": line, "col": 1, "pos": n, "end": n}]
		var kind := kinds[code] if code < 128 else 0
		var col := i - line_end
		if code == 114 and (codes[i + 1] == 34 or codes[i + 1] == 39):   # r"C:\dir": every `\` as it stands
			var quote := s.substr(i + 1, 3) if codes[i + 2] == codes[i + 1] and codes[i + 3] == codes[i + 1] else s[i + 1]
			var close := i + 1 + quote.length()
			while close < n and s.substr(close, quote.length()) != quote and (quote.length() == 3 or codes[close] != 10):
				close += 2 if codes[close] == 92 else 1
			if s.substr(close, quote.length()) != quote:
				_error({"line": line, "col": col}, "PGD0035", "This text has no closing `%s`." % quote)
				return out + [{"k": "eof", "text": "", "line": line, "col": col, "pos": i, "end": i}]
			var written := s.substr(i + 1 + quote.length(), close - i - 1 - quote.length()).replace("\r\n", "\n")
			out.append({"k": "str", "text": written, "line": line, "col": col, "pos": i, "end": close + quote.length()})
			line += written.count("\n")
			if "\n" in written:
				line_end = s.rfind("\n", close)
			i = close + quote.length()
		elif (kind & _WORD and not kind & _DIGIT) or (code > 127 and _in_name(s[i])):
			var j := i + 1
			while codes[j] < 128 and kinds[codes[j]] & _WORD:
				j += 1
			if code > 127 or codes[j] > 127:
				var ascii := j if code < 128 else i
				while j < n and _in_name(s[j]):
					j += 1
				if j > ascii and not header:   # Godot has names like `größe`, and Purr doesn't
					_error({"line": line, "col": col}, "PGD0035", NOT_ASCII % s.substr(i, j - i))
					return out + [{"k": "eof", "text": "", "line": line, "col": col, "pos": i, "end": i}]
			var word := s.substr(i, j - i)
			if header and depth == 0 and keywords.has(word) and word != "class_name" and word != "extends":
				break
			out.append({"k": "kw" if keywords.has(word) else "ident", "text": word, "line": line, "col": col, "pos": i, "end": j})
			i = j
		elif kind & _BLANK:
			i += 1
		elif code == 10:
			if depth == 0:
				out.append({"k": "newline", "text": "", "line": line, "col": col, "pos": i, "end": i + 1})
				at_line_start = true
			line_end = i
			line += 1
			i += 1
		elif kind & _DIGIT or (code == 46 and codes[i + 1] < 128 and kinds[codes[i + 1]] & _DIGIT):
			var j := i
			var is_float := false
			if code == 48 and (codes[i + 1] == 120 or codes[i + 1] == 98):   # 0x, 0b
				j += 2
				while codes[j] < 128 and kinds[codes[j]] & _WORD:
					j += 1
			else:
				while j < n:
					var c := codes[j]
					if c == 46 or c == 101 or c == 69:   # . e E
						is_float = true
					elif c == 45 or c == 43:   # - + of an exponent
						if codes[j - 1] != 101 and codes[j - 1] != 69:
							break
					elif c != 95 and (c < 48 or c > 57):
						break
					j += 1
			var text := s.substr(i, j - i).replace("_", "")
			if text.ends_with("."):
				text += "0"
			if text.begins_with("."):
				text = "0" + text
			out.append({"k": "num", "text": text, "is_float": is_float, "line": line, "col": col, "pos": i, "end": j})
			i = j
		# &"idle", a StringName, and ^"Hud/Score", a NodePath: text in the match
		elif (code == 38 or code == 94) and (codes[i + 1] == 34 or codes[i + 1] == 39):
			i += 1
			if code == 94:
				path_at = i
		elif (code == 34 or code == 39) and codes[i + 1] == code and codes[i + 2] == code:   # """text""", over lines
			var close := s.find(s.substr(i, 3), i + 3)
			while close > 0 and _escaped(s, close):
				close = s.find(s.substr(i, 3), close + 1)
			if close < 0:
				_error({"line": line, "col": col}, "PGD0035", "This text has no closing `%s`." % s.substr(i, 3))
				return out + [{"k": "eof", "text": "", "line": line, "col": col, "pos": i, "end": i}]
			var written := s.substr(i + 3, close - i - 3).replace("\r\n", "\n")
			var breaks := written.count("\n")
			written = _unescaped(written)
			out.append({"k": "str", "text": str(NodePath(written)) if i == path_at else written, "line": line, "col": col, "pos": i, "end": close + 3})
			var last_break := s.rfind("\n", close)
			if last_break > i:
				line_end = last_break
			line += breaks
			i = close + 3
		elif kind & _OP:
			var found := s[i]
			if codes[i + 1] < 128 and kinds[codes[i + 1]] & _OP:   # the longest that is one: `**=`, `:=`, `(`
				for length in [3, 2]:
					if ops.has(s.substr(i, length)):
						found = s.substr(i, length)
						break
			if code == 40 or code == 91 or code == 123:   # ( [ {
				depth += 1
			elif code == 41 or code == 93 or code == 125:
				depth = maxi(depth - 1, 0)
			out.append({"k": "op", "text": found, "line": line, "col": col, "pos": i, "end": i + found.length()})
			i += found.length()
		elif code == 34 or code == 39:   # " '
			var start_pos := i
			var j := i + 1
			while j < n and codes[j] != code and codes[j] != 10:
				if codes[j] == 92 and j + 1 < n:
					j += 1
					if codes[j] == 10:
						line_end = j
				j += 1
			var text := _unescaped(s.substr(start_pos + 1, j - start_pos - 1))
			var end_pos := mini(j + 1, n)
			if start_pos == path_at:   # as Godot has it: "Hud//Score/" is Hud/Score
				text = str(NodePath(text))
			out.append({"k": "str", "text": text, "line": line, "col": col, "pos": start_pos, "end": end_pos})
			if codes[j] == 10:
				line_end = j
			i = j + 1
		elif code == 35:   # a comment
			i = s.find("\n", i)
			if i < 0:
				i = n
		elif code == 64:   # @
			var j := i + 1
			while codes[j] < 128 and kinds[codes[j]] & _WORD:
				j += 1
			out.append({"k": "annotation", "text": s.substr(i, j - i), "line": line, "col": col, "pos": i, "end": j})
			i = j
		elif code == 36:
			out.append({"k": "op", "text": "$", "line": line, "col": col, "pos": i, "end": i + 1})
			i += 1
		else:
			if code == 92:
				# A line that goes on on the next one, `\` at its end (LF or CRLF, spaces before it allowed)
				var j := i + 1
				while codes[j] < 128 and kinds[codes[j]] & _BLANK:
					j += 1
				if codes[j] == 10:
					line_end = j
					i = j + 1
					line += 1
					continue
			_error({"line": line, "col": col}, "PGD0035", "Unexpected character `%s`." % s[i])
			return out + [{"k": "eof", "text": "", "line": line, "col": col, "pos": i, "end": i}]
	out.append({"k": "newline", "text": "", "line": line, "col": 1, "pos": n, "end": n})
	while indents.size() > 1:
		indents.pop_back()
		out.append({"k": "dedent", "text": "", "line": line, "col": 1, "pos": n, "end": n})
	out.append({"k": "eof", "text": "", "line": line, "col": 1, "pos": n, "end": n})
	return out


const NOT_ASCII := "`%s` can't be a name in a simulated script. Rename it with only the letters a to z, digits and `_`."


# Whether a character can be in a name after its first, as Godot has it: `ö` can
static func _in_name(c: String) -> bool:
	return ("_" + c).is_valid_unicode_identifier()


static func _digit(c: String) -> bool:
	return c >= "0" and c <= "9"


static func _word(c: String) -> bool:
	return (c >= "a" and c <= "z") or (c >= "A" and c <= "Z") or (c >= "0" and c <= "9") or c == "_"


# ---------------------------------------------------------------------------
# Declarations

func _peek(ahead := 0) -> Dictionary:
	return _toks[mini(_i + ahead, _toks.size() - 1)]


func _next() -> Dictionary:
	var t: Dictionary = _peek()
	_i = mini(_i + 1, _toks.size() - 1)
	return t


func _is(t: Dictionary, word: String) -> bool:
	return (t.k == "kw" or t.k == "op") and t.text == word


func _accept(word: String) -> bool:
	if _is(_peek(), word):
		_i += 1
		return true
	return false


func _expect(word: String) -> Dictionary:
	var t: Dictionary = _peek()
	if not _is(t, word):
		_error(t, "PGD0036", "Expected `%s`, found `%s`." % [word, t.text if t.text != "" else t.k])
		return t
	return _next()


func _expect_ident() -> Dictionary:
	var t: Dictionary = _peek()
	if t.k != "ident":
		_error(t, "PGD0037", "Expected a name, found `%s`." % (t.text if t.text != "" else t.k))
		return {"k": "ident", "text": "", "line": t.line, "col": t.col}
	return _next()


func _skip_parens() -> void:
	if not _is(_peek(), "("):
		return
	var depth := 0
	while _peek().k != "eof":
		var t: Dictionary = _next()
		if _is(t, "("):
			depth += 1
		elif _is(t, ")"):
			depth -= 1
			if depth == 0:
				return


# A type as the match knows it: a StringName is text there, and Godot makes it one again where it's handed to one. (In
# an array's or a dictionary's type Godot doesn't, so there it stays as written, and is refused.)
func _type() -> String:
	var type := _type_written()
	return "String" if type == "StringName" else type


func _type_written() -> String:
	var t := _expect_ident()
	var name: String = t.text
	while _accept("."):
		name += "." + _expect_ident().text
	if _accept("["):
		var args := PackedStringArray()
		while not _is(_peek(), "]") and _peek().k != "eof":
			args.append(_type_written())
			if not _accept(","):
				break
		_expect("]")
		return "%s[%s]" % [name, ", ".join(args)]
	return name


func _var_decl(class_level := false) -> Dictionary:
	var t: Dictionary = _next() if _is(_peek(), "const") else _expect("var")
	var name := _expect_ident()
	var v :={"k": "var", "name": name.text, "type": "", "value": null, "line": t.line, "col": name.col}
	# A class-level `_`-prefixed field is local-only (never lowered into the match): skip its type/initializer
	# (including `@onready var _visual: Node3D = $Visual`) and any indented getter/setter block.
	if class_level and name.text.begins_with("_"):
		# A local field can refer to a simulated node. Keep just its explicit class for view diagnostics.
		if _is(_peek(), ":") and _toks[_i + 1].k == "ident":
			v.type = _toks[_i + 1].text
		_skip_func(false)
		return v
	if class_level and _is(_peek(), ":=") and (_nodes_of(v, 1) or _any_nodes_of(v, 1)):
		return v
	if _is(_peek(), ":") and _is(_toks[_i + 1], "="):   # `var x: = 3`
		_i += 1
		_toks[_i] = _toks[_i].merged({"text": ":="}, true)
	if _accept(":="):
		v.value = _expr()
		v["inferred"] = true
	else:
		if _accept(":"):
			v.type = _type()
		if class_level and (v.type in WHEEL_TYPES or v.type in SHAPE_TYPES or v.type in RAY_TYPES or v.type in NAV_TYPES or v.type in ANY_TYPES or PurrLowerShape.SHAPES.has(v.type)) and _is(_peek(), "=") and _nodes_of(v, 1):
			return v
		# A class-level PurrAnimator field (`@onready var anim: PurrAnimator = $PurrAnimator`) binds this entity's
		# Animator.Animated component, and a PurrNavigationAgent3D one its Navigation.Follower; skip its scene-tree node
		# initializer so `$PurrAnimator` isn't parsed as match code.
		if class_level and v.type in PurrLower.PARTS_OF_NODE:
			_skip_func(false)
			return v
		if class_level and _is(_peek(), "=") and _any_nodes_of(v, 1):
			return v
		if _accept("="):
			v.value = _expr()
	if class_level and _property(v):
		return v
	_end_line()
	if v.type == "" and v.get("inferred", false) and v.value != null:
		v.type = _literal_type(v.value)
	return v


# The function that reads a property: what a read of `alive` calls, `get_alive__value`
static func _getter(v: Dictionary) -> Dictionary:
	var body: Array = v.getter.get("body", [])
	if v.getter.written:   # `get = is_alive`: that function, called
		var at := {"line": v.line, "col": v.col}
		body = [{"k": "return", "line": v.line, "col": v.col, "value": {"k": "call", "line": v.line, "col": v.col, "args": [],
			"callee": {"k": "name", "id": v.getter.name}.merged(at)}}]
	return {"name": GETTER % v.name, "params": [], "ret": v.type, "body": body, "line": v.line, "read": true, "static": false,
		"rpc": false, "property": v.name}


## The function a property's reads call, by the property's name
const GETTER := "get_%s__value"


# What follows a field that is a property. One with a getter alone holds nothing: `getter` is its function, called where
# the property is read. A setter is refused: Godot runs it on every machine each time the match shows the field.
func _property(v: Dictionary) -> bool:
	var t: Dictionary = _peek()
	var assigned_fn: bool = _is(t, ":") and _peek(1).k == "ident" and _peek(1).text in ["get", "set"]
	if not _is(t, ":") or (not assigned_fn and _peek(1).k != "newline"):
		return false
	const SETTER := "A simulated field can't have a setter. Change `%s` in a function instead, e.g. `func change_%s(value: int) -> void:`, and call it."
	if _exported_here:
		var from := _skip_func(false)
		for i in range(from, _i - 1):
			if _toks[i].text == "get" and _toks[i + 1].text in [":", "="] and _toks[i - 1].k != "ident":
				v["unread"] = true
		return true
	_i += 1
	if assigned_fn:   # `var alive: bool: get = _alive`
		var which: Dictionary = _next()
		if which.text == "set" or not _accept("="):
			_error(which, "PGD0038", SETTER % [v.name, v.name])
			return true
		v["getter"] = {"name": _expect_ident().text, "written": true}
		if _accept(","):
			_error(_peek(), "PGD0038", SETTER % [v.name, v.name])
			return true
		_end_line()
	else:
		_i += 1
		if not _accept_kind("indent"):
			_error(_peek(), "PGD0040", "Indent the block under the line that opens it.")
			return true
		while _peek().k != "dedent" and _peek().k != "eof" and errors.is_empty():
			if _accept_kind("newline"):
				continue
			var which: Dictionary = _expect_ident()
			if which.text != "get" or not _accept(":"):
				_error(which, "PGD0038", SETTER % [v.name, v.name])
				return true
			v["getter"] = {"name": "get_%s__value" % v.name, "written": false, "body": _suite(), "line": which.line}
		_accept_kind("dedent")
	if v.value != null or v.type == "":
		_error(v, "PGD0038", "A property with only a getter holds no value. Give it a type and no `=`: `var %s: int:`." % v.name)
	return true


const WHEEL_TYPES := ["VehicleWheel3D", "Array[VehicleWheel3D]", "PurrCar", "Array[PurrCar]"]
const SHAPE_NODES := ["CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D"]
const SHAPE_MEMBERS := ["disabled", "set_deferred", "shape"]
const SHAPE_TYPES := ["CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "Array[CollisionShape3D]",
	"Array[CollisionShape2D]", "Array[CollisionPolygon2D]"]
## The name of the field made for a collision shape that code names where it uses it, with its number in the script after
const SHAPE_FIELD := "godot_shape_"
const RAY_NODES := ["RayCast3D", "RayCast2D"]
const RAY_TYPES := ["RayCast3D", "RayCast2D", "Array[RayCast3D]", "Array[RayCast2D]"]
## ...and for a RayCast
const RAY_FIELD := "godot_ray_"
## What only a RayCast has, of what code reads, sets or calls
const RAY_MEMBERS := ["force_raycast_update", "is_colliding", "get_collision_point", "get_collision_normal", "get_collider",
	"target_position", "exclude_parent", "collide_with_areas", "collide_with_bodies", "hit_from_inside", "hit_back_faces",
	"add_exception", "remove_exception", "clear_exceptions", "get_collider_shape", "get_collision_face_index"]
## What rays, regions and links have alike, so that it takes the scene to say which one a node is
const SHARED_MEMBERS := ["enabled", "set_enabled", "is_enabled", "navigation_layers", "set_navigation_layers", "get_navigation_layers",
	"get_navigation_layer_value", "set_navigation_layer_value", "travel_cost", "set_travel_cost", "get_travel_cost", "enter_cost", "set_enter_cost", "get_enter_cost"]
## ...and what else a node has a place by, which every one of them has
const PLACE_MEMBERS := ["position", "global_position", "rotation", "global_rotation", "rotation_degrees", "global_rotation_degrees", "quaternion", "basis", "global_basis",
	"transform", "global_transform", "scale"]
## The types that say no more of a node than that it's one: its scene says what it is (`@onready var ladder := $Ladder`)
const ANY_NODE := ["", "Node", "Node3D", "Node2D"]
const ANY_TYPES := ["", "Node", "Node3D", "Node2D", "Array[Node]", "Array[Node3D]", "Array[Node2D]"]
const NAV_TYPES := ["NavigationObstacle3D", "NavigationRegion3D", "NavigationLink3D", "TileMapLayer", "Array[NavigationObstacle3D]", "Array[NavigationRegion3D]", "Array[NavigationLink3D]", "Array[TileMapLayer]"]
## ...and for an obstacle, a region of the ground or a link, or a TileMapLayer
const NAV_FIELD := "godot_nav_"
## What only one of those has, of what an agent has not
const NAV_MEMBERS := {"NavigationObstacle3D": ["affect_navigation_mesh", "carve_navigation_mesh", "vertices"],
	"NavigationRegion3D": ["navigation_mesh", "bake_navigation_mesh", "use_edge_connections"],
	"NavigationLink3D": ["bidirectional", "is_bidirectional", "set_bidirectional", "start_position", "get_start_position", "set_start_position", "end_position",
		"get_end_position", "set_end_position", "get_global_start_position", "set_global_start_position", "get_global_end_position", "set_global_end_position"],
	"TileMapLayer": ["set_cell", "erase_cell", "set_cells_terrain_connect", "set_cells_terrain_path", "get_cell_source_id", "get_cell_atlas_coords",
		"get_cell_alternative_tile", "get_cell_tile_data", "is_cell_flipped_h", "is_cell_flipped_v", "is_cell_transposed", "get_used_cells",
		"get_used_cells_by_id", "get_used_rect", "map_to_local", "local_to_map", "get_neighbor_cell", "get_surrounding_cells", "collision_enabled",
		"tile_set", "get_pattern", "set_pattern", "tile_map_data", "get_coords_for_body_rid", "update_internals", "notify_runtime_tile_data_update", "fix_invalid_tiles"]}


# A field that holds a car's wheel, a collision shape, a RayCast, an obstacle, a region, a link or a TileMapLayer, or several, by where their nodes are: `@onready var
# front_left: VehicleWheel3D = $FrontLeft`, `[$FrontLeft, $FrontRight]`, `%FrontLeft`, `get_node("FrontLeft")`, each with
# `as VehicleWheel3D` or not; a PurrCar likewise. The paths go in the field's `wheels`, `cars`, `rays`, `navs` or `shapes`,
# for the build to find in each scene (PurrLowerVehicle.link, PurrLowerRay.link, PurrLowerShape.link), and the line is read whole;
# false, with nothing read, for any other value. The value starts `ahead` tokens on
func _nodes_of(v: Dictionary, ahead: int) -> bool:
	var from := _i
	_i += ahead
	var paths := []
	var many := _is(_peek(), "[")
	var type: String = v.type.trim_prefix("Array[").trim_suffix("]")
	var any := type in ANY_NODE
	if any:
		type = ""
	var maybe := true
	if many:
		_i += 1
	while not _is(_peek(), "]"):
		maybe = maybe and _peek().text == "get_node_or_null"
		var path := _node_path()
		if path == "":
			_i = from
			return false
		paths.append(path)
		if _is(_peek(), ".") and _peek(1).text == "shape":   # the Shape it has, `$Door.shape`
			_i += 2
			if not (PurrLowerShape.SHAPES.has(type) or _is(_peek(), "as")):
				_i = from
				return false
		if _accept("as"):
			if type == "" and (_peek().text in ["VehicleWheel3D", PurrLowerVehicle.PEDALS] or _peek().text in SHAPE_NODES or _peek().text in RAY_NODES or NAV_MEMBERS.has(_peek().text) or PurrLowerShape.SHAPES.has(_peek().text)):
				type = _peek().text
			_i += 1
		elif any and path != "":
			var there := _kind_there(path, "")
			if there == "" or not (type in ["", there]):
				_i = from
				return false
			type = there
		if not many or not _accept(","):
			break
	if (many and not _accept("]")) or type == "" or _peek().k != "newline":
		_i = from
		return false
	if any:
		v.type = "Array[%s]" % type if many else type
	if maybe:
		v["maybe"] = true
	v["wheels" if type == "VehicleWheel3D" else "cars" if type == PurrLowerVehicle.PEDALS else "rays" if type in RAY_NODES else "navs" if NAV_MEMBERS.has(type) else "shapes"] = paths
	_end_line()
	return true


# A field that holds any other node of the scene, or several, by their paths: `@onready var door: Door = $"../Door"`,
# `[$Left, $Right]`. The paths go in the field's `nodes`, for the build to find in each scene (PurrLowerNode.link). false, with
# nothing read, for any other value
func _any_nodes_of(v: Dictionary, ahead: int) -> bool:
	var from := _i
	_i += ahead
	var many := _accept("[")
	var paths := []
	var maybe := true
	var said := ""
	while not _is(_peek(), "]"):
		maybe = maybe and "get_node_or_null" in [_peek().text, _peek(2).text]
		var path := _node_path()
		if path == "" or path.begins_with("/"):
			_i = from
			return false
		paths.append(path)
		if _accept("as"):
			if _peek().k != "ident" or _peek().text in PurrLower.PARTS_OF_NODE or said != "" and said != _peek().text:
				_i = from
				return false
			said = _next().text
		if not many or not _accept(","):
			break
	if many and (paths.is_empty() or not _accept("]")) or _peek().k != "newline" or v.type != "" and v.type.begins_with("Array[") != many:
		_i = from
		return false
	if v.type == "":
		v["untyped"] = said == ""
		v.type = ("Array[%s]" if many else "%s") % (said if said != "" else "Node")
	v["nodes"] = paths
	if maybe:
		v["maybe"] = true
	_end_line()
	return true


# A collision shape named where it's used, `$CollisionShape3D.disabled` or `($Door as CollisionShape3D).disabled`, at
# the token `at`: as the field made for its path, which holds it as one the script declares would, and a RayCast named
# there likewise, `$RayCast3D.is_colliding()`. {} with nothing read for any other node, whose type only its scene has
func _shape_here(at: int) -> Dictionary:
	var back := _i
	_i = at
	var t: Dictionary = _peek()
	var maybe: bool = "get_node_or_null" in [t.text, _peek(2).text if t.text == "self" else ""]
	var path := _node_path()
	var member: String = _peek(1).text if _is(_peek(), ".") and _peek(1).k == "ident" else ""
	# What others have too (`enabled`, `position`) is a ray's where the node is named for one (`$Ray`, `$FloorRay`,
	# `$ray_left`), or the script asks the same node what only a ray has. The node itself, as code compares or keeps it
	# (`details.owner == $Ladder`), is what its scene says
	if path != "" and not _nodeless and (member in RAY_MEMBERS or (_is(_peek(), "as") and _peek(1).text in RAY_NODES)
			or RegEx.create_from_string("Ray(?![a-z])|(^|_)ray(_|\\d|$)|(?i)raycast").search(path.get_file()) != null or RegEx.create_from_string(
				"[$%]\"?" + path.trim_prefix("%").replace(".", "\\.") + "\"?\\s*(\\.\\s*(" + "|".join(RAY_MEMBERS) + ")\\b|as\\s+RayCast)").search(_source) != null
			or _kind_there(path, member) in RAY_NODES):
		if not _rays.has(path):
			_rays[path] = {"k": "var", "name": "%s%d" % [RAY_FIELD, _rays.size()], "type": "RayCast", "value": null,
				"line": t.line, "col": t.col, "export": false, "rays": [path], "maybe": true}
		_rays[path].maybe = _rays[path].maybe and maybe
		return {"k": "name", "id": _rays[path].name, "said": _said_from(t), "line": t.line, "col": t.col}
	var nav := "" if path == "" or _nodeless else _nav_type(path, member)
	if nav != "":
		if not _navs.has(path):
			_navs[path] = {"k": "var", "name": "%s%d" % [NAV_FIELD, _navs.size()], "type": nav, "value": null, "line": t.line, "col": t.col, "export": false, "navs": [path], "maybe": true}
		_navs[path].maybe = _navs[path].maybe and maybe
		return {"k": "name", "id": _navs[path].name, "said": _said_from(t), "line": t.line, "col": t.col}
	# Any node has a `position`: that of one named for a shape, or that the script has another use of as one, is a shape's
	var used: bool = member in SHAPE_MEMBERS or (member == "position" and (_shapes.has(path)
		or path.get_file().contains("Shape") or path.get_file().contains("Collision") or _is_shape(path)))
	if path == "" or _nodeless or not (used or (_is(_peek(), "as") and _peek(1).text in SHAPE_NODES)):
		_i = back
		return {}
	if not _shapes.has(path):
		_shapes[path] = {"k": "var", "name": "%s%d" % [SHAPE_FIELD, _shapes.size()], "type": "CollisionShape", "value": null,
			"line": t.line, "col": t.col, "export": false, "shapes": [path]}
	return {"k": "name", "id": _shapes[path].name, "said": _said_from(t), "line": t.line, "col": t.col}


# What the script has from the token `t` to the one read last: `$Rig/Ladder`, for what's said of it
func _said_from(t: Dictionary) -> String:
	return _source.substr(t.pos, _toks[_i - 1].end - t.pos)


# Whether the script asks the node at `path` what only a collision shape has
func _is_shape(path: String) -> bool:
	return RegEx.create_from_string("[$%]\"?" + path.trim_prefix("%").replace(".", "\\.") + "\"?\\s*\\.\\s*(shape|disabled)\\b").search(_source) != null


# Whether the node at `path`, read here, is an obstacle, a region of the ground or a link, or a TileMapLayer, by what it's said to be,
# by what only that has of what the script asks it, or by what it's named for (`$NavigationObstacle3D`, `$DoorObstacle`); "" for neither
func _nav_type(path: String, member: String) -> String:
	var said: String = _peek(1).text if _is(_peek(), "as") else ""
	if not said in ANY_NODE:
		return said if NAV_MEMBERS.has(said) else ""
	var there := _kind_there(path, member)
	if member == "" and there != "":
		return there if NAV_MEMBERS.has(there) else ""
	for type: String in NAV_MEMBERS:
		if member in NAV_MEMBERS[type] or path.get_file().contains(type.trim_prefix("Navigation").trim_suffix("3D")) and not (member in SHAPE_MEMBERS or _is_shape(path)) \
				or RegEx.create_from_string("[$%]\"?" + path.trim_prefix("%").replace(".", "\\.") + "\"?\\s*(\\.\\s*("
					+ "|".join(NAV_MEMBERS[type]) + ")\\b|as\\s+" + type + ")").search(_source) != null:
			return type
	return there if NAV_MEMBERS.has(there) else "NavigationRegion3D" if member in ["travel_cost", "enter_cost"] else ""


# What the project's scenes have at `path`, for a node whose name and use don't say (`$Way.enabled`, `$Way` alone): its class, ""
# where that's none of these. Only what is asked of rays, regions and links alike is looked up
func _kind_there(path: String, member: String) -> String:
	if not kind_finder.is_valid():
		return ""
	if member != "" and not member in SHARED_MEMBERS and not member in PLACE_MEMBERS and RegEx.create_from_string(
			"[$%]\"?" + path.trim_prefix("%").replace(".", "\\.") + "\"?\\s*\\.\\s*(" + "|".join(SHARED_MEMBERS) + ")\\b").search(_source) == null:
		return ""
	var there: String = kind_finder.call(_file, path)
	return there if there in RAY_NODES or NAV_MEMBERS.has(there) else ""


# A node by its path as GDScript writes one here: `$Front/Left`, `$"Front Left"`, `%FrontLeft`, `get_node("FrontLeft")`;
# "" for anything else
func _node_path() -> String:
	var t: Dictionary = _next()
	if _is(t, "$") or _is(t, "%"):
		var unique := "%" if _is(t, "%") else ""
		if _peek().k == "str":
			return unique + _next().text
		var written := RegEx.create_from_string("(?:\\.\\.?/|%?\\w+/?)+").search(_source, t.end)
		if written == null or written.get_start() != t.end:
			return ""
		var end := written.get_end()
		while _peek().k != "eof" and _peek().pos < end:
			_i += 1
		return unique + written.get_string()
	if t.k == "kw" and t.text == "self" and _accept("."):
		t = _next()
	if t.k == "ident" and t.text in ["get_node", "get_node_or_null"] and _accept("("):
		_accept("^")
		var path: String = _next().text if _peek().k == "str" else ""
		return path if _accept(")") else ""
	return ""


static func _literal_type(e: Dictionary) -> String:
	match e.k:
		"num": return "float" if e.is_float else "int"
		"bool": return "bool"
		"str": return "String"
		"unary": return _literal_type(e.e)
		"name": return "float" if e.id in ["PI", "TAU", "INF"] else ""
		"call":
			if e.callee.k == "name" and e.callee.id in ["Vector2", "Vector3", "Vector2i", "Vector3i", "Quaternion", "Color", "Rect2", "Rect2i", "AABB", "int", "float", "str"]:
				return "String" if e.callee.id == "str" else e.callee.id
		"attr":
			if e.obj.k == "name" and e.obj.id in ["Vector2", "Vector3"]:
				return "int" if e.name.begins_with("AXIS_") else e.obj.id
			if e.obj.k == "name" and e.obj.id == "Quaternion":
				return "Quaternion"
	return ""


func _end_line() -> void:
	if _i > 0 and _toks[_i - 1].k == "dedent":   # A function on lines of its own ended the statement
		return
	var more := _accept(";")
	var t: Dictionary = _peek()
	if more and t.k != "newline":
		return   # another statement on the same line
	if t.k == "newline":
		_i += 1
	elif t.k != "eof" and t.k != "dedent":
		_error(t, "PGD0039", "Unexpected `%s` after this statement." % t.text)
		while _peek().k != "newline" and _peek().k != "eof":
			_i += 1


func _func(has_rpc: bool, is_static := false) -> Dictionary:
	var t: Dictionary = _expect("func")
	var name := _expect_ident()
	var signature := _i
	var f := {"name": name.text, "params": [], "ret": "", "body": [], "line": t.line, "read": false, "static": is_static}
	if name.text == "_ready" or name.text == "_order":
		var at := _skip_func(false)   # `_ready` was already scanned in Pass 1; `_order` is refused by lowering
		f.view_tokens = _toks.slice(at, _i)
		f.scene_changes = _scene_changes(at, _i)
		return f
	var is_sim: bool = _bound_sim.has(name.text) or (not name.text.begins_with("_") and not _bound_local.has(name.text))
	var static_view: bool = is_static and (name.text == "_process" or _bound_local.has(name.text))
	if not has_rpc and (_local_commands.has(name.text) or (_view_calls.has(name.text) and not is_sim and not static_view)):
		# Both stay in Godot. Only a view call also receives a message from the simulation.
		if _view_calls.has(name.text):
			f["view_call"] = true
		_expect("(")
		while not _is(_peek(), ")") and _peek().k != "eof":
			var vp := _expect_ident()
			var view_param := {"name": vp.text, "type": "", "line": vp.line, "col": vp.col, "default": null}
			if _accept(":="):
				view_param["default"] = _expr()   # `loud := 1.0`: its type is its default's
			else:
				if _accept(":"):
					view_param.type = _type()
				if _accept("="):
					view_param["default"] = _expr()
			f.params.append(view_param)
			if not _accept(","):
				break
		_expect(")")
		if _accept("->"):
			f.ret = _type()
		_skip_func(true)
		f.view_tokens = _toks.slice(signature, _i)
		f.scene_changes = _scene_changes(signature, _i)
		return f
	if (not is_sim and not static_view) or has_rpc:
		# Skip view functions (`_` not bound as simulated, or bound as local/verified) and `@rpc` (refused by lowering)
		var from := _skip_func(true)
		if not has_rpc:
			f.view_tokens = _toks.slice(from, _i)
		f.scene_changes = _scene_changes(from, _i)
		return f
	f.read = true
	_expect("(")
	while not _is(_peek(), ")") and _peek().k != "eof":
		var p := _expect_ident()
		var param := {"name": p.text, "type": "", "line": p.line, "col": p.col}
		if _accept(":"):
			param.type = _type()
		if _accept(":="):
			param["default"] = _expr()   # `by := 1`: its type is its default's
			param.type = _literal_type(param.default)
		elif _accept("="):
			param["default"] = _expr()
		f.params.append(param)
		if not _accept(","):
			break
	_expect(")")
	if _accept("->"):
		f.ret = _type()
	if _abstract and not _is(_peek(), ":"):
		# `@abstract func points() -> int`: each class under this one gives it a body, so this one's never runs
		_end_line()
		f.abstract = true
		if f.ret not in ["", "void"]:
			f.body = [{"k": "abstract", "line": t.line, "col": t.col}]
		f.tokens = _toks.slice(signature, _i)
		f.guess_tokens = []
		return f
	_expect(":")
	if static_view:
		# Local code can use arbitrary Godot syntax. Keep its tokens for the read-only check.
		var start := _i
		_skip_func(true)
		f.view_tokens = _toks.slice(start, _i)
		f.scene_changes = _scene_changes(start, _i)
	else:
		var began := _i
		var clean := errors.is_empty()
		f.body = _suite()
		# A helper that the match may never run: what the match has no way to write is said where it does (PurrLowerSides)
		if clean and not errors.is_empty() and not _bound_sim.has(name.text) and not _nodeless:
			f.unread = errors.duplicate()
			errors.clear()
			f.body = []
			_i = signature
			_skip_func(true)
		f.tokens = _toks.slice(signature, _i)
		# What it says of a guessed input's fields, which only an input's `_init` may (PurrLower.guess_marks)
		f.guess_tokens = _toks.slice(began, _i)
	return f


# The scene changes in a function that isn't lowered (`get_tree().change_scene_to_file(...)` and its kin, tokens from
# `from` to `to`), which the lowering refuses there: [{name, line, col}]
func _scene_changes(from: int, to: int) -> Array:
	var out := []
	for k in range(maxi(from, 1), to):
		var t: Dictionary = _toks[k]
		if t.k == "ident" and t.text in ["change_scene_to_file", "change_scene_to_packed", "reload_current_scene"] and _toks[k - 1].text == ".":
			out.append({"name": t.text, "line": t.line, "col": t.col})
	return out


# A function that isn't lowered: skip its signature and indented block, optionally scanning for misplaced bindings;
# where it starts
func _skip_func(check_misplaced := true) -> int:
	var from := _i
	while _peek().k != "newline" and _peek().k != "eof":
		_i += 1
	_accept_kind("newline")
	if _peek().k == "indent":
		var depth := 0
		while _peek().k != "eof":
			var t: Dictionary = _next()
			if t.k == "indent":
				depth += 1
			elif t.k == "dedent":
				depth -= 1
				if depth == 0:
					break
	if check_misplaced:
		_scan_misplaced(from, _i)
	return from


func _accept_kind(kind: String) -> bool:
	if _peek().k == kind:
		_i += 1
		return true
	return false


# A block: the rest of the line, or an indented run of statements
func _suite() -> Array:
	if _peek().k != "newline":
		var on_line := []
		while errors.is_empty():
			var one := _statement()
			if not one.is_empty():
				on_line.append(one)
			if not _is(_toks[_i - 1], ";"):   # `if hit: hp -= 1; hits += 1`
				break
		return on_line
	_i += 1
	if _peek().k != "indent":
		_error(_peek(), "PGD0040", "Indent the block under the line that opens it.")
		return []
	_i += 1
	var body := []
	while _peek().k != "dedent" and _peek().k != "eof" and errors.is_empty():
		if _peek().k == "newline":
			_i += 1
			continue
		var s := _statement()
		if not s.is_empty():
			body.append(s)
	if _peek().k == "dedent":
		_i += 1
	return body


# ---------------------------------------------------------------------------
# Statements

func _statement() -> Dictionary:
	while _peek().k == "annotation" and _peek().text.begins_with("@warning_ignore"):   # what Godot is told of a line
		_i += 1
		_skip_parens()
		while _peek().k == "newline":
			_i += 1
	var t: Dictionary = _peek()
	if _is(t, "pass") or _is(t, "break") or _is(t, "continue"):
		_i += 1
		_end_line()
		return {"k": t.text, "line": t.line, "col": t.col}
	if _is(t, "var") or _is(t, "const"):   # a function's own constant is a local nothing assigns
		return _var_decl()
	if _is(t, "return"):
		_i += 1
		var value = null
		if _peek().k != "newline" and _peek().k != "eof":
			value = _expr()
		_end_line()
		return {"k": "return", "value": value, "line": t.line, "col": t.col}
	if _is(t, "if"):
		_i += 1
		var s := {"k": "if", "branches": [], "else_body": null, "line": t.line, "col": t.col}
		var cond := _expr()
		_expect(":")
		s.branches.append([cond, _suite()])
		while _is(_peek(), "elif"):
			_i += 1
			var c := _expr()
			_expect(":")
			s.branches.append([c, _suite()])
		if _is(_peek(), "else"):
			var e: Dictionary = _next()
			_expect(":")
			s.else_body = _suite()
			s.line = e.line
		return s
	if _is(t, "while"):
		_i += 1
		var cond := _expr()
		_expect(":")
		return {"k": "while", "cond": cond, "body": _suite(), "line": t.line, "col": t.col}
	if _is(t, "for"):
		_i += 1
		var name := _expect_ident()
		var type := ""
		if _accept(":"):
			type = _type()
		_expect("in")
		var it := _expr()
		_expect(":")
		return {"k": "for", "name": name.text, "type": type, "iter": it, "body": _suite(), "line": t.line, "col": t.col}
	if _is(t, "await"):
		_i += 1
		var waited := _expr()
		_end_line()
		return {"k": "await", "e": waited, "line": t.line, "col": t.col}
	if _is(t, "match"):
		return _match()
	var e := _expr()
	var op: Dictionary = _peek()
	if op.k == "op" and op.text in ["=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "**="]:
		_i += 1
		var value := _expr()
		_end_line()
		if not (e.k in ["name", "attr", "index"]):
			_error(op, "PGD0042", "Only a field, a local or one of their members can be assigned.")
		return {"k": "assign", "target": e, "op": op.text, "value": value, "line": t.line, "col": t.col}
	_end_line()
	return {"k": "expr", "e": e, "line": t.line, "col": t.col}


# A `match` pattern: a value, `_`, `var n` (what's there, named) or an array of those, with `..` last for "and any more"
func _pattern() -> Dictionary:
	var p: Dictionary = _peek()
	if _accept("var"):
		var name := _expect_ident()
		return {"k": "bind", "name": name.text, "line": name.line, "col": name.col}
	if _is(p, "{"):
		_error(p, "PGD0041", "A Dictionary can't be a `match` pattern in simulated code. Match one of its values: `match prices.get(1, 0):`.")
		return {}
	if not _accept("["):
		return _expr()
	var array := {"k": "array_pattern", "items": [], "more": false, "line": p.line, "col": p.col}
	while not _is(_peek(), "]") and _peek().k != "eof" and errors.is_empty():
		if _is(_peek(), ".") and _is(_peek(1), "."):
			_i += 2
			array.more = true
		else:
			array.items.append(_pattern())
		if not _accept(","):
			break
	_expect("]")
	return array


# `match x:` and its branches, each `pattern, pattern [when guard]: body`
func _match() -> Dictionary:
	var t: Dictionary = _next()
	var s := {"k": "match", "subject": _expr(), "branches": [], "line": t.line, "col": t.col}
	_expect(":")
	_accept_kind("newline")
	if not _accept_kind("indent"):
		_error(_peek(), "PGD0040", "Indent the branches under their `match`.")
		return {}
	while _peek().k != "dedent" and _peek().k != "eof" and errors.is_empty():
		if _accept_kind("newline"):
			continue
		var b := {"patterns": [], "guard": null, "line": _peek().line, "col": _peek().col}
		while errors.is_empty():
			b.patterns.append(_pattern())
			if not _accept(","):
				break
		if _peek().k == "ident" and _peek().text == "when":   # a word of `match` alone, not a keyword
			_i += 1
			b.guard = _expr()
		_expect(":")
		b["body"] = _suite()
		s.branches.append(b)
	_accept_kind("dedent")
	return s


# ---------------------------------------------------------------------------
# Expressions, by GDScript's precedence

# How strongly each operator between two values holds them, in the order of Godot's own parser
# (GDScriptParser::Precedence): each is worked out from the left, `**` too, and `as` and a choice take all before them
enum { AS, CHOICE, OR, AND, NOT, IN, COMPARISON, BIT_OR, BIT_XOR, BIT_AND, SHIFT, SUM, PRODUCT, SIGN, BIT_NOT, POWER, IS }
const STRENGTH := {"as": AS, "if": CHOICE, "or": OR, "||": OR, "and": AND, "&&": AND, "in": IN, "not": IN,
	"==": COMPARISON, "!=": COMPARISON, "<": COMPARISON, ">": COMPARISON, "<=": COMPARISON, ">=": COMPARISON,
	"|": BIT_OR, "^": BIT_XOR, "&": BIT_AND, "<<": SHIFT, ">>": SHIFT, "+": SUM, "-": SUM,
	"*": PRODUCT, "/": PRODUCT, "%": PRODUCT, "**": POWER, "is": IS}
const BEFORE := {"not": NOT, "!": NOT, "-": SIGN, "+": SIGN, "~": BIT_NOT}   # the operators before one value


# An expression of operators that hold as strongly as `least`, or stronger
func _expr(least := AS) -> Dictionary:
	var l := _prefixed()
	while errors.is_empty():
		var t: Dictionary = _peek()
		if not (t.k == "op" or t.k == "kw") or STRENGTH.get(t.text, -1) < least:
			return l
		_i += 1
		var at := {"line": t.line, "col": t.col}
		match t.text:
			"if":
				var c := _expr(CHOICE)
				_expect("else")
				l = {"k": "ternary", "cond": c, "a": l, "b": _expr(CHOICE)}.merged(at)
			"as":
				l = {"k": "binary", "op": "as", "l": l, "r": _type_named()}.merged(at)
			"is":
				var is_not := _accept("not")   # `body is not Player`
				l = {"k": "binary", "op": "is", "l": l, "r": _type_named()}.merged(at)
				if is_not:
					l = _negated(l)
			"not":   # `x not in list`: `not (x in list)`
				_expect("in")
				l = _negated({"k": "binary", "op": "in", "l": l, "r": _expr(IN + 1)}.merged(at))
			_:
				l = {"k": "binary", "op": t.text, "l": l, "r": _expr(STRENGTH[t.text] + 1)}.merged(at)
	return l


static func _negated(e: Dictionary) -> Dictionary:
	return {"k": "unary", "op": "!", "e": {"k": "paren", "e": e, "line": e.line, "col": e.col}, "line": e.line, "col": e.col}


# A value, with the operators before it
func _prefixed() -> Dictionary:
	var t: Dictionary = _peek()
	if not (t.k == "op" or t.k == "kw") or not BEFORE.has(t.text):
		return _postfix()
	_i += 1
	if t.text in ["not", "!"]:
		return {"k": "unary", "op": "!", "e": _expr(NOT), "line": t.line, "col": t.col}
	# `-2` is one number to Godot, so `-2 ** 2` is 4, and `- 2 ** 2` and `-x ** 2` are the power's
	var number: Dictionary = _peek()
	if t.text == "-" and number.k == "num" and number.pos == t.end:
		var written := _postfix()
		var first := written
		while not first.k == "num" and first.has("obj" if first.k != "call" else "callee"):
			first = first.obj if first.k != "call" else first.callee
		if first.k == "num":
			first.text = "-" + first.text
			first.line = t.line
			first.col = t.col
		return written
	var e := _expr(BEFORE[t.text])
	if e.k == "num" and t.text == "-" and not e.text.begins_with("-"):
		e.text = "-" + e.text
		return e
	return {"k": "unary", "op": t.text, "e": e, "line": t.line, "col": t.col}


# The type after `as` and `is`, as a name: `Player`, `Backpack.Slot`, `int`
func _type_named() -> Dictionary:
	var t: Dictionary = _peek()
	if t.k != "ident":
		return _postfix()
	var type := _type_written()
	var made := {"k": "name", "id": type, "line": t.line, "col": t.col}
	if "." in type and not "[" in type and t.text != type:   # as an expression has it (a .purr component's is one name)
		var names := type.split(".")
		made = {"k": "name", "id": names[0], "line": t.line, "col": t.col}
		for name in names.slice(1):
			made = {"k": "attr", "obj": made, "name": name, "line": t.line, "col": t.col}
	return made


func _postfix() -> Dictionary:
	var e := _primary()
	while true:
		var t: Dictionary = _peek()
		if _is(t, "("):
			_i += 1
			var args := []
			while not _is(_peek(), ")") and _peek().k != "eof":
				args.append(_expr())
				if not _accept(","):
					break
			_expect(")")
			e = {"k": "call", "callee": e, "args": args, "line": e.line, "col": e.col}
		elif _is(t, "."):
			_i += 1
			var name := _expect_ident()
			var whose := e
			while whose.k == "paren":
				whose = whose.e
			if whose.k == "binary" and whose.op == "as":
				whose.asked = true   # `(body as Player).hp`: a member of it at once, so it's one by the script's word
			e = {"k": "attr", "obj": e, "name": name.text, "line": name.line, "col": name.col}
		elif _is(t, "["):
			_i += 1
			var idx := _expr()
			_expect("]")
			e = {"k": "index", "obj": e, "index": idx, "line": t.line, "col": t.col}
		else:
			return e
	return e


func _primary() -> Dictionary:
	var t: Dictionary = _next()
	match t.k:
		"num":
			return {"k": "num", "text": t.text, "is_float": t.is_float, "line": t.line, "col": t.col}
		"str":
			return {"k": "str", "text": t.text, "line": t.line, "col": t.col}
		"ident":
			if t.text in ["get_node", "get_node_or_null"]:
				var shape := _shape_here(_i - 1)
				if not shape.is_empty():
					return shape
			return {"k": "name", "id": t.text, "line": t.line, "col": t.col}
		"kw":
			if t.text == "true" or t.text == "false":
				return {"k": "bool", "value": t.text == "true", "line": t.line, "col": t.col}
			if t.text == "self":
				if _is(_peek(), ".") and _peek(1).text in ["get_node", "get_node_or_null"]:
					var shape := _shape_here(_i - 1)
					if not shape.is_empty():
						return shape
				return {"k": "name", "id": "self", "line": t.line, "col": t.col}
			if t.text == "null":
				return {"k": "null", "line": t.line, "col": t.col}
			if t.text == "func":
				return _lambda(t)
			if t.text == "await":
				# `var made = await Simulated.worker(...)`: read whole, so the lowering says where it goes
				return {"k": "await", "e": _postfix(), "line": t.line, "col": t.col}
		"op":
			if t.text == "$" or t.text == "%":
				var shape := _shape_here(_i - 1)
				if not shape.is_empty():
					return shape
			if t.text == "$" or t.text == "%":
				# A node of the scene, which is this machine's: the lowering says so where the match runs it
				_i -= 1
				var path := _node_path()
				if path != "":
					return {"k": "scene_node", "text": t.text + path.trim_prefix(t.text), "path": path, "car": _car, "line": t.line, "col": t.col}
				if t.text == "$":
					_i += 1
				else:
					_error(t, "PGD0046", "Unexpected `%`.")
					return {"k": "bool", "value": false, "line": t.line, "col": t.col}
			if t.text == "$":
				_error(t, "PGD0035", ("`$` isn't supported here. Name a wheel with a field of the script and its type: `@onready var front_left: VehicleWheel3D = $FrontLeft`. For another simulated node" if _car else "`$` isn't supported here. For a collision shape, write `$CollisionShape3D.disabled` or give it a field with its type: `@onready var door: CollisionShape3D = $Door`, as for a ray: `@onready var ground: RayCast3D = $Ground`, or `NavigationObstacle3D`, `NavigationRegion3D` and `NavigationLink3D`. For another simulated node") + ", assign an `@export` field in the Inspector or use `Simulated.find_all(Class)`. Access scene-only nodes in `_process`.")
				return {"k": "bool", "value": false, "line": t.line, "col": t.col}
			if t.text == "(":
				var e := _expr()
				_expect(")")
				return {"k": "paren", "e": e, "line": t.line, "col": t.col}
			if t.text == "[":
				var from := _i - 1
				var items := []
				while not _is(_peek(), "]") and _peek().k != "eof" and errors.is_empty():
					items.append(_expr())
					if not _accept(","):
						break
				_expect("]")
				var raw := ""
				for k in range(from, _i):
					raw += str(_toks[k].get("text", ""))
				return {"k": "array", "items": items, "text": raw, "line": t.line, "col": t.col}
			if t.text == "{":
				var from := _i - 1
				var pairs := []
				while not _is(_peek(), "}") and _peek().k != "eof" and errors.is_empty():
					var key := _expr()
					_expect(":")
					var val := _expr()
					pairs.append([key, val])
					if not _accept(","):
						break
				_expect("}")
				var raw := ""
				for k in range(from, _i):
					raw += str(_toks[k].get("text", ""))
				return {"k": "dictionary", "pairs": pairs, "text": raw, "line": t.line, "col": t.col}
	_error(t, "PGD0046", "Unexpected `%s`." % (t.text if t.text != "" else t.k))
	return {"k": "bool", "value": false, "line": t.line, "col": t.col}


# `func(): ...` or `func() -> void:\n\t...` inside `Simulated.view(...)` / `Simulated.view_verified(...)`.
# Captures both the raw source slice (with newlines/indentation intact) and the body's token array.
func _lambda(t: Dictionary) -> Dictionary:
	_expect("(")
	var params := []
	while not _is(_peek(), ")") and _peek().k != "eof":
		var p := _expect_ident()
		var param := {"name": p.text, "type": "", "line": p.line, "col": p.col}
		if _accept(":="):
			param["default"] = _expr()
			param.type = _literal_type(param.default)
		else:
			if _accept(":"):
				param.type = _type()
			if _accept("="):
				param["default"] = _expr()
		params.append(param)
		if not _accept(","):
			break
	_expect(")")
	var ret := ""
	if _accept("->"):
		ret = _type()
	var colon := _expect(":")
	var body_start: int = colon.get("end", 0)
	if _peek().k == "newline" and _peek(1).k == "indent":   # On lines of its own, under `var scaled := func(n: int):`
		var from := _i
		var block := _suite()
		return {"k": "lambda", "params": params, "ret": ret, "toks": _toks.slice(from, _i), "raw": "", "body_start": body_start,
			"body": block, "line": t.line, "col": t.col}
	var body_toks := []
	var d := 0
	while _peek().k != "eof":
		var cur: Dictionary = _peek()
		if d == 0 and (_is(cur, ")") or _is(cur, "]") or cur.k == "newline"):
			break
		if d == 0 and _is(cur, ",") and not PurrLowerViews.new(body_toks + [cur], _source.substr(body_start, cur.end - body_start), body_start).is_pattern(body_toks.size()):
			break
		if _is(cur, "(") or _is(cur, "[") or _is(cur, "{"):
			d += 1
		elif _is(cur, ")") or _is(cur, "]") or _is(cur, "}"):
			d = maxi(d - 1, 0)
		body_toks.append(_next())
	var body_end: int = _peek().get("pos", _source.length())
	var raw := _source.substr(body_start, maxi(body_end - body_start, 0))
	var made := {"k": "lambda", "params": params, "ret": ret, "toks": body_toks, "raw": raw, "body_start": body_start,
		"line": t.line, "col": t.col}
	if not params.is_empty() and not body_toks.is_empty() and _is(body_toks[0], "return") and errors.is_empty():
		# One `return`, as `tags.filter(func(t): return t > 3)` is given: its value, for the loop it becomes
		var end := _i
		_i = end - body_toks.size() + 1
		var value := _expr()
		if _i == end and errors.is_empty():
			made["value"] = value
		errors.clear()
		_i = end
	if params.is_empty() and not body_toks.is_empty() and errors.is_empty() and _is(_peek(), ")") and _is(_peek(1), ".") and _peek(2).get("text", "") == "call_deferred":
		# `(func(): add_child(b)).call_deferred()`: the call it makes, for PurrLowerMade
		var end := _i
		_i = end - body_toks.size()
		var does := _expr()
		if _i == end and errors.is_empty():
			made["does"] = does
		errors.clear()
		_i = end
	if _peek().k == "newline" and not body_toks.is_empty() and errors.is_empty():   # The rest of a line a local is given
		var end := _i
		_i = end - body_toks.size()
		made["body"] = _suite()
		_i = end
	return made
