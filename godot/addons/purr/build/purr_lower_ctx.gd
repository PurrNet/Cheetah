## A simulated function's body lowered to Purr (PurrLower's): its statements and expressions, typed, with what they
## need of the entity and the match gathered as parameters (Needs). Each expression lowers to [Purr text, type]: a
## GDScript value type's name (int, float, Vector3 ...), "Entity" or "Entity:<Class>" (another node of the match),
## "PlayerID", "PackedScene" (a scene's number), "Signal:<name>" (a signal of the entity the text names),
## "Row:<Class>" (a node found by Simulated.find_all), or "" where it can't be lowered and an error was said.
@tool
class_name PurrLowerCtx
extends RefCounted

## What a function's own lines name of the entity and the match: parameters of a system or a handler, what a helper is
## `given`. What the functions it calls name is theirs to say, and purrc's to carry
class _Needs:
	extends RefCounted
	var local_sites := {}   # declaration locations, checked once generated parameters are known
	var comp := 0        # the class's component: 0 none, 1 read, 2 written
	var parents := {}    # an ancestor's component (`extends Enemy`): class: 1 read, 2 written
	var statics := {}    # a class's simulated static singleton (<Class>Statics): class: 1 read, 2 written
	var xf := 0         # the Transform or the Box3D.Body, the same
	var angles := 0      # the angles code set on it, Godot.KeptAngles (PurrLowerAngles): 1 read, 2 written
	var time := false
	var time_scale := 0  # the match's time scale, Time.Scale: 0 none, 1 read, 2 written
	var devices := false
	var inputs := {}     # the game's own inputs, parameters of the function the match calls (SimulatedInput): their names
	var screen := false  # what the code asks of the player's camera and screen: the input, GodotInput (screen.md)
	var actions := false # what it reads of the Input Map's actions: the same input
	var world := 0
	var physics := false # Box3D's world, read: a raycast
	var view_time := false # Owning player's engine-stamped ViewTime (Simulated.rewind_3d / rewind_2d)
	var queries := {}    # class: whether its rows' fields are read
	var me := false      # the entity itself (a helper's argument)
	var layers := 0      # its collision layer and mask (Godot.Layers): 1 read, 2 set (and its CollisionFilter with them)
	var character := 0   # a 2D character's Godot.Character2D (velocity, move_and_slide's state): 1 read, 2 written
	var character3d := 0 # a 3D character's Godot.Character3D (velocity, move_and_slide's state): 1 read, 2 written
	var vehicle := 0     # a car's Vehicles.Vehicle (engine_force, steering, brake): 1 read, 2 written
	var chunks_streaming := 0 # Chunks.Streaming singleton: 1 read, 2 written
	var animator := 0         # Animator.Animated component: 1 read, 2 written
	var agent := 0            # Navigation.Follower component, its PurrNavigationAgent3D's: 1 read, 2 written
	var random := false       # the match's random numbers (randf, randi): no parameter, and what a worker can't use

	func key() -> String:
		return "%s%d%s%s%d%s%d%s%s%s%d%s%s%s%s%d%d%d%d%d%d%s%d%d" % [inputs, comp, parents, statics, xf, time, time_scale, devices, screen, actions, world, physics, view_time, queries, me, layers, character, character3d, chunks_streaming, animator, agent, random, vehicle, angles]


const TYPES := PurrLower.TYPES

var lower: PurrLower
var info: Dictionary
## "system", "event", "command", "helper" (a Purr function), "const" (a field's first value)
var command_params := {}
var by_class := false    # a command's code as one class's function (PurrLower._command): its node is handed to it
var input_self := ""     # in one of the input's own functions: the input, whose fields are named bare
var kind := ""
var firsts := {}         # FIRSTS: where the function first needed each, {line, col} (_note_firsts); `wheels`, a field that holds one
var calls := {}          # "<Class>.<func>" of each helper called for this node: where, {line, col}
var fname := ""          # the function being lowered: what a bare `super(...)` calls the ancestor's of
var taken := []          # ...and its parameters, as its script has them
var fclass := ""         # the class that writes it (an ancestor's, for a function copied as a child's)
var scope_class := ""    # the emitting class or SimulatedSystem (for player-slot keys)
var ret_type := ""       # current helper's ctx return type (for player return promotion)
var side := {}          # {file, sites: the helpers it calls, viewed: those in a Simulated.view}, PurrLowerSides'
var planning := false    # a quiet run that only finds the helpers a function calls (`called`)
var called := {}         # the helpers called, by name
var comp := ""
var body_class := false
var locals := {}
var local_keys := {}     # local or helper param name -> player-slot key ("local:..." or "param:...")
var local_raw_types := {}  # local/param name -> raw GDScript type annotation (for body-type diagnostics)
var renamed := {}        # a handler's parameter: the event's field it is
var assigned := {}
var _reparented_keep := {} # entity Purr expr -> true when reparented with keep_global_transform=true in this tick
var delta_name := ""
var delta_used := false
var sys_delta_direct := false   # SimulatedSystem: `delta` lowers directly to `time.delta`
var sys_params := {}     # SimulatedSystem param name: {kind ("comp"|"body"|"character"), cls, base, mode}
var sys_param_order: Array[String] = []
var sys_body_param := "" # SimulatedSystem explicit body param name, if any
var sys_body_base := ""  # SimulatedSystem body base (for 2D/3D body/character property lowering)
var is_global_sys := false
var view_owner := ""     # class or SimulatedSystem name used to name `Godot.Views.<Owner>_<N>`
var needs := _Needs.new()
var code: Array = []
var awaits := false
var _at_call := ""       # the last call for another node, `Enemy_hit(2) at self.target`: an expression has it in parentheses
var _spawns := {}        # local: {cls, scene, position, rotation, owner, line, col, done (added), made (its Spawn is written), spawns} (PurrLowerMade)
var _queries := {}       # a PhysicsRayQueryParameters3D local: {exclude (itself), areas}
var _rays := {}          # a hit's local: {line (its cast's), read (whether a field of it is)}
var _ahead: Array = []   # lines the statement being lowered needs written before it: {text, line} (block, _put_ahead)
var _after: Array = []   # ...and those it needs after it (_lets_go)
var aliases := {}        # a local that names an object of a data class where it is: that place (PurrLowerData)
var _editing := {}   # the field of another node whose part the line being lowered changes (_part_edited)
var _put_backs := [[]]   # what each call or assignment being lowered took out to change, to put back after it (_taken_out)
var _names := {}         # the locals named so far for what is taken out or kept ahead: how many asked for each (_named_once)
var _unread := false     # the call being lowered is a statement: nothing reads what it gives
var _put := 0            # how many were put back so far: a value read before one is kept ahead of it
var _ran := 0            # how many calls went ahead besides: a value read before one is too, if it's only the line's
var _kept := {}          # the locals _kept_ahead wrote, which hold what they were given -> what that is in the script
var screen_locals := {}  # a local given the camera, the viewport or what they work out: its value, read where it's used
var _blocks_done := 0    # how many blocks were lowered to their end
var _kept_in_var := {}   # the value of the `var` being lowered, without its cast: the one place a scene is instantiated
var _frames := []        # the blocks being lowered, each {stmts, at}: what comes after a statement (PurrLowerAliases)
var _untyped := {}       # locals written `var x = 3`: Godot lets one hold any type later
var _own_place := ""     # the node's own Transform place the target being lowered is in (_transform), "" for none
var in_world := false    # what's asked of the node's own place goes into one in the world, whatever plain node it's under (PurrLowerPlain)
var _from_zero := {}     # locals that are never below 0: a loop's number, a size
var _read_only := {}     # locals that are a loop's or a lambda's own copy of what's in an array, which nothing changes
var _waits := false      # the function awaits: what the camera says is a tick's, so it isn't asked here
var worker := false      # a function `Simulated.worker` or `Simulated.start_worker` starts: it has only what it is passed
var worker_call := "worker"   # ...the call that starts it, as the project writes it, for what is said of it
var _worker_at := {}     # ...and the statement being lowered, where what it reaches for beyond that is said
var _worker_said := false   # ...unless that statement's own problem was said already (a signal emitted)
## The class whose `const`s are named bare: the one being lowered, or the one a field's first value is of
var const_class := ""

# No line is lost: each statement ends as Purr, as an error, or as nothing for a reason said here (because). One that
# ends as none of them is marked LOST, which purrc makes an error of at its line, for every front end (PUR0001)
const LOST := "//purr:lost"
const ANOTHER_NAME := "it's another name of what is there, which is written where it's read"
const IN_THE_CAST := "it's part of a query, which is written where it's cast"
const ALWAYS_SO := "the match always does"
const IN_ITS_SPAWN := "it's the Spawn that is written once what the node is made with is said"   # (PurrLowerMade.over sees to it)
var _done := {}            # "line:col" of each statement a block had
var _nested := 0           # how many of the lines of the statement being lowered are those of blocks in it
var _reason := ""          # why it gives no line of its own
var _valueless := false    # an expression of it came to nothing, with no error that says why
var _now := {}             # the statement itself
var effects := PurrLowerEffects.new()   # ...and what is said of each call in a line


# Why the statement being lowered gives no line of its own
func because(why: String) -> void:
	_reason = why


func _begin_stmt(s: Dictionary) -> void:
	_done["%d:%d" % [s.get("line", 0), s.get("col", 0)]] = true
	_nested = 0
	_reason = ""
	_valueless = false
	_now = s


# `s` is lowered: its lines are those of `out` from `began` on
func _end_stmt(s: Dictionary, out: Array, began: int, pad: String) -> void:
	if planning:
		return
	effects.settle(self, s)
	if _reason != "":
		lower.nothing.append({"file": lower._file, "line": s.get("line", 0), "col": s.get("col", 1), "why": _reason})
		effects.came_with(s, true)
	elif _valueless or out.size() - began <= _nested or not _put_backs[0].is_empty():   # (taken out to be changed, and never put back)
		out.append({"text": pad + LOST, "line": s.get("line", 0)})
		effects.let_be(s)
		_put_backs[0] = []
	else:
		effects.came_with(s)


# No value comes to `stmts`, nor to what is in them, for the reason `why`
func _never_run(stmts: Array, why: String) -> void:
	for s: Dictionary in _never_done(stmts):
		_done["%d:%d" % [s.get("line", 0), s.get("col", 0)]] = true
		if not planning:
			lower.nothing.append({"file": lower._file, "line": s.get("line", 0), "col": s.get("col", 1), "why": why})
			effects.let_be(s)
		_never_run([s], why)


# The statements of `stmts` no block had
func _never_done(stmts: Array) -> Array:
	var out := []
	for s: Dictionary in stmts:
		if not _done.has("%d:%d" % [s.get("line", 0), s.get("col", 0)]):
			out.append(s)
			continue
		if s.get("body") is Array:
			out.append_array(_never_done(s.body))
		if s.get("else_body") is Array:
			out.append_array(_never_done(s.else_body))
		for b in s.get("branches", []):
			out.append_array(_never_done(b[1] if b is Array else b.body))
	return out


func _emitting() -> bool:
	return not planning


func _ctx_cls() -> String:
	return info.get("name", fclass if fclass != "" else const_class)


func _init(l: PurrLower, class_info: Dictionary, k: String) -> void:
	lower = l
	info = class_info
	kind = k
	if not info.is_empty():
		comp = PurrLower._comp_name(info.name)
		body_class = PurrLower.BASES[info.base] != ""
		const_class = info.name
		view_owner = info.name


# A constant array's type as an expression has it: `PackedInt32Array` is an Array[int], `Array[Mode]` one of the enum
func _const_type(t: String, cls: String) -> String:
	return lower._ctx_type(t, cls) if t.begins_with("Array[") or PurrLower.PACKED_ARRAYS.has(t) else t


# A class's const by name: [its Purr name, its type], or [] where it has none
func _const(cls: String, name: String) -> Array:
	var owner_cls := lower.declaring(cls, "consts", name)   # its own, or an ancestor's
	if owner_cls != "":
		var k: Dictionary = lower._classes[owner_cls].consts[name]
		if k.get("in_match", false):
			return []   # among the class's statics
		if lower.shown_const(k, owner_cls):
			return []
		lower.resources.reads_const(owner_cls, k)
		if lower.is_loaded_const(k):
			return expr(k.value)
		var t: String = k.type
		if t == "":
			t = expr(k.value)[1]
		return ["%s_%s" % [owner_cls, name], _const_type(t, owner_cls)]
	if lower._systems.has(cls) and lower._systems[cls].consts.has(name):
		var k: Dictionary = lower._systems[cls].consts[name]
		if lower.shown_const(k, cls):
			return []
		if lower.is_loaded_const(k):
			return expr(k.value)
		var t: String = k.type
		if t == "":
			t = expr(k.value)[1]
		return ["%s_%s" % [cls, name], _const_type(t, cls)]
	if lower.input_named(cls).get("consts", {}).has(name):
		var k: Dictionary = lower.input_named(cls).consts[name]
		if lower.is_loaded_const(k):
			return expr(k.value)
		return ["%s_%s" % [cls, name], k.type if k.type != "" else expr(k.value)[1]]
	return []


# `local`: what of this machine's the line uses, where that is what's wrong
func err(e: Dictionary, code_: String, message: String, local := "") -> void:
	lower._error(e.get("line", 0), e.get("col", 1), code_, message, local)


# `name` where one of Godot's own nodes has it, `text`, and no simulated class does: what of this machine's a line uses
func _godots(name: String) -> String:
	if lower._classes.values().any(func(c: Dictionary) -> bool: return c.fields.has(name)):
		return ""
	for of in ClassDB.get_inheriters_from_class("Node") + PackedStringArray(["Node"]):
		if ClassDB.class_has_method(of, name, true) or ClassDB.class_get_property_list(of, true).any(func(p: Dictionary) -> bool: return p.name == name):
			return name
	return ""


# A helper called here, for what is wrong where it is (PurrLowerSides)
func _site(e: Dictionary, key: String) -> void:
	if not planning:
		side.sites.append({"key": key, "line": e.line, "col": e.col})


func run(stmts: Array) -> void:
	_waits = _stmts_have_await(stmts)
	lower.angles.begin(self, stmts)
	assigned.merge(lower.handed_written(stmts))
	effects.on = not planning
	code = block(stmts, 1)
	effects.on = false
	if not planning:
		for l: Dictionary in code:
			l.text = effects.out(l.text)
		for s: Dictionary in _never_done(stmts):
			code.append({"text": "    " + LOST, "line": s.get("line", 0)})
			effects.let_be(s)
		if lower.errors.is_empty():
			for e: Dictionary in effects.lost(stmts):
				code.append({"text": "    " + LOST, "line": e.line, "col": e.col})
	if worker:
		_worker_reach({})
	# A hit only tested (`if hit:`) isn't kept: Purr says a local nothing reads
	for name in _rays:
		if not _rays[name].read:
			_rays[name].line.text = _rays[name].line.text.replace("out var %s" % name, "out _")


func me() -> String:
	if kind == "helper" or by_class:
		needs.me = true
	return _own_text()


# ...without asking for it
func _own_text() -> String:
	return "me" if kind == "helper" or by_class else "this"


# Whether `text` is this function's node. A system's own function has none, and a parameter or a local may be named `me`
func _is_me(text: String) -> bool:
	return text == _own_text() and not locals.has(text) and not (kind == "helper" and lower._systems.has(fclass))


# ---------------------------------------------------------------------------
# Statements: [{text, line}]

# A statement or an expression whose code stopped part way gives back less than it should (Godot goes on after a script
# error): the build says so (PurrLower._stopped)
func block(stmts: Array, depth: int) -> Array:
	var done := _blocks_done
	var asked := _queries_now()
	var out := _block(stmts, depth)
	_queries_after(asked, not stmts.is_empty() and stmts[-1].k == "return")
	if _blocks_done <= done:
		lower._stopped(lower.doing, "a statement wasn't finished")
	return out


func _block(stmts: Array, depth: int) -> Array:
	stmts = PurrLowerMade.named(self, stmts)
	var out := []
	var pad := "    ".repeat(depth)
	var had := []
	var outer_ahead := _ahead
	var outer_after := _after
	_after = []
	_ahead = []
	if not _frames.is_empty() and _frames[-1].has("made"):   # a branch: the scenes being made are as they were before it
		PurrLowerMade.begin(self, _frames[-1].made)
	var began := 0   # where the statement being lowered starts in `out`: what it needs written ahead goes there
	var frame := {"stmts": stmts, "at": 0}
	_frames.append(frame)
	var around := [_nested, _reason, _valueless, _now]   # the statement's that has this block
	for i in stmts.size():
		frame.at = i
		_put_ahead(out, began, pad)
		if i > 0:
			_end_stmt(stmts[i - 1], out, began, pad)
			_put_after(out, pad)
			_said_of_made(stmts[i - 1], frame, pad, out)
		var s: Dictionary = stmts[i]
		_begin_stmt(s)
		if not _spawns.is_empty():
			PurrLowerMade.before(self, s, pad, out)
			s = PurrLowerMade.out_of_tree(self, s)
		if s.k in ["if", "match", "while", "for", "for_place"] and not _spawns.is_empty():
			frame.made = PurrLowerMade.state(self)
		began = out.size()
		if i > 0:
			_note_firsts(stmts[i - 1], had)
		had = _needs_now()
		lower.doing = s.get("line", lower.doing)
		if worker:
			_worker_reach(s)
		match s.k:
			"pass":
				because("it's `pass`")
			"abstract":   # an `@abstract` function's body, which never runs
				out.append({"text": pad + "return default;", "line": s.line})
			"loop_copy":   # the loop's number in a local its body changes (_counted_loop)
				out.append({"text": "%smut int %s = %s;" % [pad, s.name, s.from], "line": s.line})
			"data_alias":   # another name for an object where it is: read where a view's text names it (_view_call)
				aliases[s.name] = s.node
				locals[s.name] = "Alias"
				because(ANOTHER_NAME)
			"for_place":   # an array's elements, each by its index
				var list := expr(s.list)
				if list[0] == "":
					continue
				locals[s.name] = "int"
				_from_zero[s.name] = true
				out.append({"text": "%sfor (mut int %s = 0; %s < %s.count; %s++)" % [pad, s.name, s.name, list[0], s.name], "line": s.line})
				out.append({"text": pad + "{", "line": s.line})
				out.append_array(block(s.body, depth + 1))
				out.append({"text": pad + "}", "line": s.line})
			"var":
				lower.check_name(s)
				if s.value != null and s.type != "":
					var value: Dictionary = lower.resources.wanted(s.value, lower._ctx_type(s.type, _ctx_cls()) if s.type.contains("[") else s.type)
					if not is_same(value, s.value):
						s = s.merged({"value": value}, true)
				if _emitting():
					needs.local_sites[s.name] = s
				if _spawns.has(s.name):   # (another block's)
					renamed.erase(s.name)
				if s.type == "" and not s.has("inferred"):
					_untyped[s.name] = true
				else:
					_untyped.erase(s.name)
				if PurrLowerAliases.named(self, s):
					if locals[s.name] == "Alias" and not s.get("keeps", []).is_empty():
						out.append_array(_block(s.keeps, depth))   # what finds its place, worked out here once
					because(ANOTHER_NAME)
					continue
				if _ray_var(s, pad, out) or _shape_var(s, pad, out, stmts.slice(i + 1)) or _screen_local(s):
					continue
				var lkey := "local:%s.%s.%d.%s" % [_scope_cls(), fname, s.line, s.name]
				if _container_var(s, pad, out, lkey) or _maybe_var(s, stmts.slice(i + 1), pad, out):
					continue
				var type: String = s.type
				if (type == "" or type == "Dictionary") and s.value != null and s.value.k == "dictionary" and not s.value.pairs.is_empty():
					var kt := "?"
					var vt := "?"
					for pair in s.value.pairs:
						kt = PurrLower.merge_player_type(kt, _quietly(pair[0])[1])
						vt = PurrLower.merge_player_type(vt, _quietly(pair[1])[1])
					var inferred_d := "Dictionary[%s, %s]" % [kt, vt]
					if PurrLower.has_player_type(inferred_d) and lower.purr_of_ctx(inferred_d) != "":
						var pair_vals := _pairs_in_turn(s.value.pairs)
						if pair_vals.any(func(pair: Array) -> bool: return pair[0][0] == "" or pair[1][0] == ""):
							locals[s.name] = "Failed"
							continue
						if not planning:
							lower.note_player(lkey, "Dictionary[?, ?]", inferred_d)
						var purr_d := lower.purr_of_ctx(inferred_d)
						locals[s.name] = inferred_d
						local_keys[s.name] = lkey
						out.append({"text": "%smut %s %s = [];" % [pad, purr_d, s.name], "line": s.line})
						note_nobody(lkey, s.name, s.value)
						for pv in pair_vals:
							var kcode: String = _as_player_id(pv[0]) if kt == "PlayerID" and pv[0][1] == "int" else pv[0][0]
							var vcode: String = _as_player_id(pv[1]) if vt == "PlayerID" and pv[1][1] == "int" else pv[1][0]
							out.append({"text": "%s%s[%s] = %s;" % [pad, s.name, kcode, vcode], "line": s.line})
						continue
				_kept_in_var = s.value if s.value != null else {}
				while _kept_in_var.get("k", "") == "paren" or _kept_in_var.get("k", "") == "binary" and _kept_in_var.op == "as":
					_kept_in_var = _kept_in_var.e if _kept_in_var.k == "paren" else _kept_in_var.l
				var r := expr(s.value) if s.value != null else ["", ""]
				if type == "" and r[0] == "" and s.value != null and _is_worker_start(s.value.e if s.value.k == "await" else s.value):
					continue   # `var task := Simulated.start_worker(...)`: said by _worker_start, and nothing else of the line is
				if s.value != null and r[0] == "" and r[1] == "":
					locals[s.name] = "Failed"   # its value's problem is said: nothing that reads it says more
					continue
				if r[1].begins_with("Input:"):   # `var now := input`: another name for it
					if assigned.has(s.name):
						err(s, "PGD0117", "`%s` names the player's input, so it's given once. Keep the values you change in locals of their own." % s.name)
						locals[s.name] = "Failed"
						continue
					locals[s.name] = r[1]
					renamed[s.name] = r[0]
					because(ANOTHER_NAME)
					continue
				if r[1].begins_with("Query:"):
					if type == "":   # `var coins := Simulated.find_all(Coin)`: the match's coins, as they are where it's read
						locals[s.name] = r[1]
						renamed[s.name] = r[0]
						because(ANOTHER_NAME)
						continue
					var cls_q: String = r[1].substr(6)
					err(s, "PGD0008", "Keep `Simulated.find_all(%s)` as it is (`var %s := Simulated.find_all(%s)`) or read it in a loop: `for %s: %s in Simulated.find_all(%s):`." % [cls_q, s.name, cls_q, cls_q.to_snake_case(), cls_q, cls_q])
					locals[s.name] = "Failed"
					continue
				if r[1].begins_with("Instance"):
					var cls: String = r[1].substr(9) if r[1].length() > 9 else type
					_spawn_start(s, cls, r[0], stmts.slice(i + 1), pad, out)
					continue
				if type == "Array" and s.value != null and PurrLower.has_player_type(r[1]) and lower.purr_of_ctx(r[1]) != "":
					if not planning:
						lower.note_player(lkey, "Array[?]", r[1])
					locals[s.name] = r[1]
					local_keys[s.name] = lkey
					note_nobody(lkey, s.name, s.value)
					out.append({"text": "%s%s%s %s = %s;" % [pad, "mut " if assigned.has(s.name) else "", lower.purr_of_ctx(r[1]), s.name, r[0]], "line": s.line})
					continue
				if type == "Array" or (type == "" and r[1] == "EmptyArray"):
					locals[s.name] = "Array[?]"
					local_keys[s.name] = lkey
					err(s, "PGD0008", "`%s` needs an element type, e.g. `var %s: Array[int] = []`." % [s.name, s.name])
					continue
				if type == "Dictionary" or (type == "" and r[1] == "EmptyDictionary"):
					locals[s.name] = "Dictionary[?, ?]"
					local_keys[s.name] = lkey
					err(s, "PGD0008", "Type `%s` explicitly, e.g. `var %s: Dictionary[int, int]`." % [s.name, s.name])
					continue
				var t: String = lower._player_types[lkey] if lower._player_types.has(lkey) else (lower._ctx_type(type, _ctx_cls()) if type != "" else r[1])
				if t == "int" and r[1] == "PlayerID":
					t = "PlayerID"   # `var seeker: int = player`: it holds a player (PurrLower.lower)
				elif PurrLower.has_player_type(r[1]) and PurrLower.merge_player_type(t, r[1]) != t:
					t = PurrLower.merge_player_type(t, r[1])
					if not planning:
						lower.note_player(lkey, t, r[1])
				var purr := lower.purr_of_ctx(t)
				if t == "" or purr == "":
					if type.begins_with("Dictionary[") or lower.outside_said(type) != "":
						lower._type_error(s.line, s.col, "PGD0008", "`%s`" % s.name, type, "var %s: Dictionary[int, int] = {}" % s.name)
					elif lower.instead("", type) != "":
						err(s, "PGD0008", lower.instead("`%s`" % s.name, type))
					elif r[1] != "":
						err(s, "PGD0008", "`%s` can't hold %s in simulated code. Keep a number, a vector, a String, a simulated node or an `Array[T]` of them." % [s.name, "a " + r[1] if type == "" else "a " + type])
					else:
						err(s, "PGD0008", "Give `%s` a supported type, e.g. `var %s: float = 0.0`." % [s.name, s.name])
					locals[s.name] = "Failed"
					continue
				locals[s.name] = t
				local_keys[s.name] = lkey
				_nobody_as.erase(s.name)
				if s.value != null and PurrLower.has_player_type(t):
					note_nobody(lkey, s.name, s.value)
				_read_only.erase(s.name)
				_from_zero.erase(s.name)
				if t == "int" and s.value != null and not assigned.has(s.name) and _above_zero(s.value):
					_from_zero[s.name] = true
				if type != "":
					local_raw_types[s.name] = type
				var rhs := "" if s.value != null else " = -1" if t == "PackedScene" else " = default"   # (Godot's own first value of its type)
				if r[0] != "":
					if t == "PlayerID" and r[1] == "int":
						rhs = " = " + _as_player_id(r)
					else:
						rhs = " = " + _kept_as(r, t)
				out.append({"text": "%s%s%s %s%s;" % [pad, "mut " if assigned.has(s.name) else "", purr, s.name, rhs], "line": s.line})
			"assign":
				if s.target.k == "name" and command_params.has(s.target.id):
					err(s.target, "PGD0055", "Command parameter `%s` is read-only. Make a local copy with `var next_%s = %s` and change the copy." % [s.target.id, s.target.id, s.target.id])
					continue
				if s.target.k == "paren":
					s = s.merged({"target": PurrLowerLists.written(s.target)}, true)
				var kept := PurrLower._place_base(s.target)
				if kept.k == "name" and _maybe.has(kept.id) and not kept.has("own"):
					_maybe_assign(s, pad, depth, out)
					continue
				if _through(s.target):
					_assign_through(s, pad, depth, out)
					continue
				if PurrLowerAliases.puts_in_given(self, s.target):
					continue
				s = _in_place(s)
				if s.is_empty() or lower.resources.sets(self, s.target):
					continue
				if _query_assign(s) or _shape_assign(s, pad, out) or PurrLowerOff.assign(self, s, pad, out) or PurrLowerMonitoring.assign(self, s, pad, out) or PurrLowerVehicle.assign(self, s, pad, out) or PurrLowerShape.assign(self, s, pad, out) or PurrLowerRay.assign(self, s, pad, out) or PurrLowerObstacle.assign(self, s, pad, out) or PurrLowerTiles.assign(self, s, pad, out) or PurrLowerAgent.assign(self, s, pad, out) or _layer_assign(s, pad, out) or _match_assign(s, pad, out) or PurrLowerRects.assign(self, s, pad, out):
					continue
				var spawned := _spawn_assign(s, pad, out)
				if spawned or _pixel_kept(s):
					continue
				if _angles_assign(s, pad, out) or _other_assign(s, pad, out) or _part_edited(s, pad, depth, out):
					continue
				_own_place = ""
				var t := expr(s.target, true)
				var own_place := _own_place
				var v := expr(_numbers_in(s.value, t[1]))
				if t[0] == "" or v[0] == "":
					continue
				if s.target.k == "name" and _untyped.has(s.target.id) and locals.has(s.target.id) and t[1] != v[1] \
						and t[1] in ["int", "float", "bool"] and v[1] in ["int", "float", "bool"] and (s.op == "=" or t[1] != "float"):
					err(s, "PGD0008", "`%s` was given %s and this gives it %s, and in the match it keeps one type. Write the type it has: `var %s: float = ...`." % [
						s.target.id, PurrLowerLists._a(t[1]), PurrLowerLists._a(v[1]), s.target.id])
					continue
				if not PurrLowerAliases.stored(self, s, t[1]):
					continue
				if t[1] == "Null" or v[1] == "void":
					err(s.value, "PGD0008", "This gives nothing to keep.")
					continue
				if s.op == "+=" and t[1].begins_with("Array[") and v[1].begins_with("Array["):
					if PurrLower.has_player_type(t[1]):
						note_nobody(nobody_key(s.target), _place_text(s.target), s.value)
					_join_ahead(s.target, t[0], t[1], v)
					continue
				if s.op == "%=" and t[1] == "String":
					err(s, "PGD0107", "A format in simulated code is text written before `%`, so its places are known when the game is built. Write `text = \"%d points\" % points` instead of `%=`.")
					continue
				if s.op != "=" and (t[1] == "PlayerID" or v[1] == "PlayerID"):
					_player_arith_err(s, s.op)
					continue
				if s.op == "=" and t[1] == "?" and v[1] != "" and v[1] != "?":
					_record_slot(s.target, "?", v[1])
					continue
				if s.op == "=" and PurrLower.has_player_type(v[1]) and PurrLower.merge_player_type(t[1], v[1]) != t[1]:
					if _record_slot(s.target, t[1], v[1]):
						if t[1] == "int":
							out.append({"text": "%s%s = 0;" % [pad, t[0]], "line": s.line})
					elif t[1] == "int" and v[1] == "PlayerID":
						err(s.value, "PGD0021", "`%s` is an int, and this is a player. Keep the player in a field (`seeker = player`) or a local made from it (`var p := player`)." % _gd_text(s.target))
					continue
				if s.op == "=" and PurrLower.has_player_type(t[1]):
					note_nobody(nobody_key(s.target), _place_text(s.target), s.value)
				if t[1] == "PlayerID" and v[1] == "int" and s.op == "=":
					out.append({"text": "%s%s = %s;" % [pad, t[0], _as_player_id(v)], "line": s.line})
					continue
				if own_place != "":
					out.append({"text": pad + _placed_at(s, own_place, t, v), "line": s.line})
					continue
				out.append({"text": pad + _changed(t[0], t[1], s.op, v), "line": s.line})
			"expr":
				if s.e.k == "str":
					because("it's text on its own, which Godot has for a comment")
					continue
				if _spawn_call(s, pad, out) or _layer_call(s, pad, out) or PurrLowerOff.stated(self, s, pad, out) or PurrLowerMonitoring.stated(self, s, pad, out) or PurrLowerShape.stated(self, s, pad, out) or PurrLowerObstacle.stated(self, s, pad, out) or _part_edited(s, pad, depth, out):
					continue
				_unread = s.e.k == "call"
				var r := expr(s.e)
				_unread = false
				if r[0] != "":
					var stated: String = _at_call if r[0] == "(%s)" % _at_call else r[0]
					var semi := "" if stated.ends_with("}") else ";"
					var its := PurrLowerLists.written(s.e)   # `bump() + 1`: what it's made of does something, and nothing takes its value
					var typed: bool = r[1] != "void" and lower.purr_of_ctx(r[1]) != ""
					# ...or it does nothing at all, as in Godot, and a number that's rolled is the match's next one
					if stated.begins_with("Random.") and typed or not (its.k == "call" and effects.acts(self, its)) and (typed or effects.act_in(self, its)):
						# (a list's type is that of what it's kept in)
						stated = "_ = " + (_kept_ahead(its, stated, r[1], "made") if its.k == "array" and typed else stated)
						semi = ";"
					var put := stated.rfind(".SetParent(") if s.e.k == "call" else -1
					out.append({"text": pad + (stated + semi if put <= 0 else PurrLowerOff.moves(stated + semi, put)), "line": s.line})
			"await":
				_reparented_keep.clear()
				if _is_worker_start(s.e):
					_worker_start(s.e)
					continue
				if worker:
					err(s, "PGD0109", "`%s` is a worker, so it can't await: it runs to its end on a worker thread. Await in the code that starts it, before or after %s." % [fname, _worker_started()])
					continue
				if _is_physics_frame(s.e):
					awaits = true
					out.append({"text": "%sawait Wait.Steps(1);" % pad, "line": s.line})
					continue
				var t := _timer(s.e)
				if t == "":
					var awaited_call := _await_helper_call(s.e)
					if awaited_call != "":
						awaits = true
						out.append({"text": "%s%s;" % [pad, awaited_call], "line": s.line})
						continue
					err(s, "PGD0062", "Await a timer, `get_tree().physics_frame` or an async helper on this script.")
					continue
				awaits = true
				out.append({"text": "%sawait %s;" % [pad, t], "line": s.line})
			"if":
				var before_keep := _reparented_keep.duplicate()
				var after_keep := before_keep.duplicate()
				var nest := 0
				for b in s.branches.size():
					var br: Array = s.branches[b]
					if worker and b > 0:
						_worker_reach(br[0])
					var from := _ahead.size()
					var c := _yes(br[0])
					nest = _chain_test(b == 0, c[0], from, pad, nest, br[0].line, out)
					var at := pad + "    ".repeat(nest)
					out.append({"text": at + "{", "line": br[0].line})
					_reparented_keep = before_keep.duplicate()
					out.append_array(block(br[1], depth + nest + 1))
					for rk in _reparented_keep:
						after_keep[rk] = true
					out.append({"text": at + "}", "line": br[0].line})
				if s.else_body != null:
					var at := pad + "    ".repeat(nest)
					out.append({"text": at + "else", "line": s.line})
					out.append({"text": at + "{", "line": s.line})
					_reparented_keep = before_keep.duplicate()
					out.append_array(block(s.else_body, depth + nest + 1))
					for rk in _reparented_keep:
						after_keep[rk] = true
					out.append({"text": at + "}", "line": s.line})
				_close_chain(pad, nest, s.line, out)
				_reparented_keep = after_keep
			"while":
				var from := _ahead.size()
				var c := _yes(s.cond)
				if _ahead.size() > from:   # what the test needs ahead of it is done each time round
					out.append({"text": pad + "while (true)", "line": s.line})
					out.append({"text": pad + "{", "line": s.line})
					for l in _ahead.slice(from):
						out.append({"text": pad + "    " + l.text, "line": l.line})
					_ahead.resize(from)
					out.append({"text": "%s    if (!(%s)) break;" % [pad, c[0]], "line": s.line})
				else:
					out.append({"text": "%swhile (%s)" % [pad, c[0]], "line": s.line})
					out.append({"text": pad + "{", "line": s.line})
				_queries_looped(s.body)
				out.append_array(block(s.body, depth + 1))
				out.append({"text": pad + "}", "line": s.line})
			"for":
				lower.check_name(s)
				if _emitting():
					needs.local_sites[s.name] = s
				var it := PurrLowerLists.written(s.iter)
				_read_only.erase(s.name)
				_from_zero.erase(s.name)
				_nobody_as.erase(s.name)
				_queries_looped(s.body)
				# `for r in space.intersect_shape(query):`: the hits in a local of their own, which the loop goes through
				if it.k == "call" and it.callee.k == "attr" and it.callee.name == "intersect_shape":
					var hits := "%s__%d_%d" % [s.name, it.line, it.col]
					_shape_var({"name": hits, "value": it, "line": s.line}, pad, out, [])
					if not locals.has(hits):   # (said)
						continue
					it = {"k": "name", "id": hits, "line": it.line, "col": it.col}
				var ranged := PurrLowerLists.is_range(it)
				if ranged and (it.args.is_empty() or it.args.size() > 3):
					err(it, "PGD0009", PurrLowerLists.RANGE_TAKES)
					continue
				var r: Array = ["", ""]
				if not ranged:
					r = expr(it) if it.k != "array" else _written_list(s, it, pad, out)
				if r[1].begins_with("Enum:"):
					r = ["int(%s)" % r[0], "int"]
				if ranged or r[1] == "int":   # `for i in 3:`, `for i in tags.size():`, as range(3)
					if not _counted_loop(s, it.args if ranged else [it], [] if ranged else r, pad, out):
						continue
				else:
					r = _looped_over(it, r, s, pad, out)
					if r[0] == "" and r[1] == "":
						continue
					if it.k == "name" and locals.get(it.id, "") == "ShapeHits":
						locals[s.name] = "ShapeHit"
						out.append({"text": "%sforeach (var %s in %s)" % [pad, s.name, it.id], "line": s.line})
						out.append({"text": pad + "{", "line": s.line})
						out.append_array(block(s.body, depth + 1))
						out.append({"text": pad + "}", "line": s.line})
						continue
					if PurrLower.has_player_type(r[1]) and nobody_key(it) != "":
						_nobody_as[s.name] = nobody_key(it) + ("[]" if r[1].begins_with("Array[") else "{}")
					if r[1].begins_with("Array["):
						var g := PurrLower.parse_generic(r[1])
						locals[s.name] = g[1]
						# `wheel.brake = 3.0` sets the node's field, and `wheel` still names it
						var changed: bool = lower._set_at(s.body, s.name) >= 0 if g[1].begins_with("Entity") else PurrLower._assigned(s.body).has(s.name)
						_read_only[s.name] = not changed
						out.append({"text": "%sforeach (var %s in %s)" % [pad, s.name + "__at" if changed else s.name, r[0]], "line": s.line})
						out.append({"text": pad + "{", "line": s.line})
						if changed:   # the loop's own copy, which its body changes
							out.append({"text": "%s    mut %s %s = %s__at;" % [pad, lower.purr_of_ctx(g[1]), s.name, s.name], "line": s.line})
						out.append_array(block(s.body, depth + 1))
						out.append({"text": pad + "}", "line": s.line})
						continue
					if r[1] == "String":   # each of its characters, a String as in Godot
						locals[s.name] = "String"
						var changed: bool = PurrLower._assigned(s.body).has(s.name)
						out.append({"text": "%sforeach (var %s__at in %s)" % [pad, s.name, r[0]], "line": s.line})
						out.append({"text": pad + "{", "line": s.line})
						out.append({"text": "%s    %sstring %s = $\"{%s__at}\";" % [pad, "mut " if changed else "", s.name, s.name], "line": s.line})
						out.append_array(block(s.body, depth + 1))
						out.append({"text": pad + "}", "line": s.line})
						continue
					if r[1].begins_with("Dictionary["):
						var g := PurrLower.parse_generic(r[1])
						var entry := "%s__entry" % s.name
						var had_ren := renamed.has(s.name)
						var prev_ren = renamed.get(s.name, "")
						locals[s.name] = g[1]
						renamed[s.name] = "%s.key" % entry
						out.append({"text": "%sforeach (var %s in %s)" % [pad, entry, r[0]], "line": s.line})
						out.append({"text": pad + "{", "line": s.line})
						out.append_array(block(s.body, depth + 1))
						out.append({"text": pad + "}", "line": s.line})
						if had_ren:
							renamed[s.name] = prev_ren
						else:
							renamed.erase(s.name)
						continue
					if not r[1].begins_with("Query:"):
						if r[1] != "":
							err(s, "PGD0009", "Use `for i in range(n):`, an `Array[T]`, a `Dictionary[K, V]`, or `for enemy: Enemy in Simulated.find_all(Enemy):`.")
						continue
					locals[s.name] = "Row:" + r[1].substr(6)
					out.append({"text": "%sforeach (var %s in %s)" % [pad, s.name, r[0]], "line": s.line})
				out.append({"text": pad + "{", "line": s.line})
				out.append_array(block(s.body, depth + 1))
				out.append({"text": pad + "}", "line": s.line})
			"return":
				if s.value != null:
					if kind != "helper":
						err(s, "PGD0010", "This function returns nothing. Write `return` alone.")
						continue
					var rv := expr(lower.resources.wanted(s.value, ret_type))
					if rv[0] == "":
						continue
					if ret_type == "void":
						err(s, "PGD0010", "`%s` gives %s, but doesn't say so. Write `func %s(...) -> %s:`." % [fname, _type_said(rv[1]), fname, _type_said(rv[1]).trim_prefix("`").trim_suffix("`")])
						continue
					if PurrLower.has_player_type(ret_type):
						note_nobody("ret:%s.%s" % [_scope_cls(), fname], fname, s.value)
					if ret_type != "" and PurrLower.has_player_type(rv[1]) and PurrLower.merge_player_type(ret_type, rv[1]) != ret_type:
						if not planning:
							lower.note_player("ret:%s.%s" % [_scope_cls(), fname], ret_type, rv[1])
					elif ret_type == "PlayerID" and rv[1] == "int":
						rv = [_as_player_id(rv), "PlayerID"]
					else:
						rv = [_kept_as(rv, ret_type), ret_type]
					out.append({"text": "%sreturn %s;" % [pad, rv[0]], "line": s.line})
				else:
					out.append({"text": pad + "return;", "line": s.line})
			"break", "continue":
				out.append({"text": "%s%s;" % [pad, s.k], "line": s.line})
			"match":
				_match(s, pad, depth, out)
			_:
				err(s, "PGD0011", "`%s` isn't supported in simulated code." % s.k)
	_put_ahead(out, began, pad)
	if not stmts.is_empty():
		_end_stmt(stmts.back(), out, began, pad)
		_put_after(out, pad)
		_said_of_made(stmts.back(), frame, pad, out)
		PurrLowerMade.over(self, stmts, pad, out)
		_maybes_over(stmts)
	_frames.pop_back()
	_ahead = outer_ahead
	_after = outer_after
	if not stmts.is_empty():
		_note_firsts(stmts.back(), had)
	_nested = around[0] + out.size()
	_reason = around[1]
	_valueless = around[2]
	_now = around[3]
	_blocks_done += 1
	return out


# What a line that was just lowered says of the scenes being made: a branch's are what its blocks left them, the Spawn
# that waits for the line is written, and after a wait what was made is in the match
func _said_of_made(s: Dictionary, frame: Dictionary, pad: String, out: Array) -> void:
	if frame.has("made"):
		PurrLowerMade.end(self, frame.made, s)
		frame.erase("made")
	if not _spawns.is_empty():
		PurrLowerMade.after(self, s, pad, out)


# An assignment in Godot's order: what has the place first (`rows[at()]` of `rows[at()].count`), then its value, then the
# place's own index, then the place read and set. So a value with a call that changes what the place is found by, that comes
# beside a call in the place, or that reads what the index changes, is worked out ahead. {} where that was refused
func _in_place(s: Dictionary) -> Dictionary:
	var target: Dictionary = s.target
	var plain: bool = target.k == "name" or PurrLowerOrder.own_name(target) != ""
	var waits: bool = s.value.k == "await"
	var changes := lower.order.changed_by(s.value, fname) if not waits else {}
	var moves := func(e: Dictionary) -> bool: return lower.order.read_in(e).keys().any(func(n: String) -> bool: return changes.has(n) and not _own_local(n))
	if target.k in ["attr", "index"] and not plain:
		var on: Dictionary = target.obj
		if not changes.is_empty() or not waits and _runs_code(s.value) or target.k == "index" and _runs_code(target.index):
			on = _node_ahead(on, moves)
		if _runs_code(on) or _found_by(on).any(moves):
			on = _settled_place(on)
		var list := PurrLowerLists.written(on)
		if target.k == "index" and list.k == "call" and list.callee.k == "attr" and list.callee.name == "duplicate":   # (`cards.duplicate()[0] = 1`, which nobody sees)
			var of := _receiver(on, "append")
			on = _raw(on, of[0], of[1])
		s = s.merged({"target": target.merged({"obj": on}, true)}, true)
		while s.target.k in ["attr", "index"] and moves.call(s.target.obj):   # (`spare.area.position.x`: the vector, then the rectangle)
			var whole := _one_part(s, s.target.obj)
			if is_same(whole, s):
				break
			s = whole
		target = s.target
		plain = target.k == "name" or PurrLowerOrder.own_name(target) != ""
	var last := lower.order.changed_by(target.index, fname) if target.k == "index" and _late(s.value) == "" and not _of_its_class(s.value) else {}
	var before: bool = lower.order.read_in(s.value).keys().any(func(n: String) -> bool: return last.has(n) and not _own_local(n))
	var turns: bool = target.k == "attr" and _is_angles(target.obj)   # (_angles_assign reads all of them first too)
	if not waits and not turns and (s.op != "=" or not plain) and (_runs_code(s.value) or not plain and not changes.is_empty() or before):
		if before or _runs_code(target) or moves.call(target):
			var v := expr(s.value)
			if v[0] == "":
				return {}
			if lower.purr_of_ctx(v[1]) != "" and not v[1].begins_with("Instance"):
				s = s.merged({"value": _raw(s.value, _kept_ahead(s.value, v[0], v[1], "given"), v[1])}, true)
	if target.k in ["attr", "index"] and _runs_code(target) and s.op != "=":
		s = s.merged({"target": _settled_place(target)}, true)
	return s


# What a call is given that says nothing in the match: only what it's worked out with is done, ahead of the line
func _done_only(args: Array, line: int) -> void:
	for a: Dictionary in args:
		var r := expr(a) if a.k == "data_raw" or effects.act_in(self, a) else ["", ""]
		if r[0] != "":
			_ahead.append({"text": "_ = %s;" % r[0], "line": line})


const _PARTS := {"Vector2": ["x", "y"], "Vector2i": ["x", "y"], "Vector3": ["x", "y", "z"], "Vector3i": ["x", "y", "z"], "Vector4": ["x", "y", "z", "w"],
	"Color": ["r", "g", "b", "a"], "Rect2": ["position", "size"], "Rect2i": ["position", "size"], "AABB": ["position", "size"]}


# `place.x op= v` where what `v` calls changes `place`: Godot reads all of a vector, a color or a rectangle before `v` and sets
# all of it after, so what `v` did to it is lost. One of the script's own, by its name alone, is changed where it is
func _one_part(s: Dictionary, on: Dictionary) -> Dictionary:
	var place := PurrLowerLists.written(on)
	if _is_angles(place) or _of_its_class(place) and not s.has("of_self") or place.k == "name" and (locals.has(place.id) or renamed.has(place.id) or lower.declaring(info.get("name", ""), "fields", place.id) != ""):
		return s
	var origin: bool = s.target.get("name", "") == "origin" and not _is_transform(place).is_empty()   # (all that's read of a node's transform)
	var type: String = _quietly(s.target if origin else on)[1]
	var parts: Array = _PARTS.get(type, [])
	var part: String = s.target.name if s.target.k == "attr" else ""
	if s.target.k == "index" and s.target.index.k == "num" and int(s.target.index.text) in range(parts.size()):   # (`spot[0]`)
		part = parts[int(s.target.index.text)]
	if origin and (s.op == "=" or not type in ["Vector2", "Vector3"]) or not origin and not part in parts:
		return s
	var read: Dictionary = s.target if origin else on
	var was := _kept_ahead(read, expr(read)[0], type, "was")
	_put += 1
	var number: String = type if origin else PurrLowerRects.TYPES.get(type, "int" if type.ends_with("i") else "float")
	var at := {"line": s.line, "col": s.col}
	var value: Dictionary = s.value
	if s.op != "=":
		var by: Dictionary = value if not value.k in ["binary", "ternary"] else at.merged({"k": "paren", "e": value})
		value = at.merged({"k": "binary", "op": s.op.trim_suffix("="), "l": _raw(on, was if origin else "%s.%s" % [was, part], number), "r": by})
	if origin:
		return s.merged({"op": "=", "value": value}, true)
	if number == "int" and _quietly(value)[1] == "float":   # (cut, as Godot does)
		value = at.merged({"k": "call", "callee": at.merged({"k": "name", "id": "int"}), "args": [value]})
	var given: Array = parts.map(func(one: String) -> Dictionary: return value if one == part else _raw(on, "%s.%s" % [was, one], number))
	return s.merged({"target": on, "op": "=", "value": at.merged({"k": "call", "callee": at.merged({"k": "name", "id": type}), "args": given})}, true)


# Whether a place is a node's angles, which PurrLowerAngles marks beside what lets go of them (`global_position`)
static func _is_angles(e: Dictionary) -> bool:
	var at := PurrLowerLists.written(e)
	return at.has("angle") and PurrLowerAngles.NAMES.has(at.get("name", at.get("id", "")))


# `on` with the node that it's on, or goes through, worked out already: `who(1)` of `who(1).bag`. That's for one that runs
# code, or that is found by what `moves` says the rest of the line changes. One named alone Godot reads late
func _node_ahead(on: Dictionary, moves: Callable) -> Dictionary:
	if not on.k in ["attr", "index", "call", "paren", "binary"] or PurrLowerOrder.own_name(on) != "":
		return on
	if (_runs_code(on) or moves.call(on)) and not on.has("angle") and _quietly(on)[1].begins_with("Entity"):   # (asked for its type, an angle would count as read)
		var o := expr(on)
		return on if o[0] == "" else _raw(on, _kept_ahead(on, o[0], o[1], "node"), o[1])
	if on.k in ["attr", "index"]:
		return on.merged({"obj": _node_ahead(on.obj, moves)}, true)
	return on.merged({"e": _node_ahead(on.e, moves)}, true) if on.k == "paren" else on


# The indexes on the way to a place
static func _found_by(e: Dictionary) -> Array:
	var by := []
	while e.k in ["attr", "index", "paren", "data_get", "data_some"]:
		if e.k in ["index", "data_get"]:
			by.append(e.index)
		e = e.e if e.k in ["paren", "data_some"] else e.obj
	return by


# A local of value type, which no call changes
func _own_local(name: String) -> bool:
	return locals.has(name) and not PurrLower.by_reference(locals[name]) and lower.declaring(info.get("name", ""), "fields", name) == ""


# What is lowered already, where an expression goes
static func _raw(e: Dictionary, text: String, type: String) -> Dictionary:
	return {"k": "data_raw", "text": text, "type": type, "line": e.get("line", 0), "col": e.get("col", 0)}


# `place op= v`, `op` "=" or `+=` and its kin. Written out whole where what is worked out isn't of the place's own type:
# `hp *= 1.5` cuts the float to an int, as Godot does
func _changed(place: String, type: String, op: String, v: Array) -> String:
	if op == "=":
		return "%s = %s;" % [place, _kept_as(v, type)]
	var by := _count(v, type)
	var sum := op.trim_suffix("=")
	var whole := type == "int" or type.begins_with("Enum:")
	if sum == "**":
		return "%s = %s;" % [place, _kept_as(_power([_number([place, type])[0], "int" if whole else type], by), type)]
	if type.begins_with("Enum:") or (type.trim_suffix("i") != type or type == "int") and by[1] == "float":
		var from: String = _number([place, type])[0] if whole else "float%s(%s)" % [type.substr(6, 1), place]
		return "%s = %s;" % [place, _kept_as(["%s %s %s" % [from, sum, _under(by[0], _HOLDS[sum] + 1)], by[1] if whole else type.trim_suffix("i")], type)]
	return "%s %s %s;" % [place, op, by[0]]


# An assignment to the node's own place, or to one axis of it: `place` is the Transform's, `transform.position.xy`
func _placed_at(s: Dictionary, place: String, t: Array, v: Array) -> String:
	var flat := place.ends_with(".xy")
	var held := place.trim_suffix(".xy")
	var axis: String = t[0].substr(place.length())   # ".y", "" for all of it
	var value: String = _number(v)[0]
	var plain := PurrLowerPlain.read(self, place, _place_class(s.target))
	if plain != place:   # On the plain node it's under: read there, changed and put there
		if s.op == "=" and axis == "":
			return PurrLowerPlain.put(self, place, _kept_as(v, t[1]), _place_class(s.target)) + ";"
		var own := "own_%d_%d" % [s.target.line, s.target.col]
		return "{ mut var %s = %s; %s %s; }" % [own, plain, _changed(own + axis, t[1], s.op, v), PurrLowerPlain.put(self, place, own, _place_class(s.target))]
	if s.op == "**=" or axis != "" and held == "transform.position":
		# Transform.position is worked out from its parents, so one axis of it is read, changed and set whole
		var at := "placed_%d_%d" % [s.target.line, s.target.col]
		return "{ mut var %s = %s; %s %s = %s; }" % [at, held, _changed(at + axis, t[1], s.op, v), held, at]
	if axis != "":
		return "%s%s %s %s;" % [held, axis, s.op, value]
	if not flat:
		return "%s %s %s;" % [held, s.op, value]
	value = _once(s.value, value, v[1], "given")
	if v[1] in ["int", "float"]:
		return "%s %s float3(%s, %s, 1.0);" % [held, s.op, value, value]
	value = _under(value, _ALONE)
	var third := "1.0" if s.op in ["*=", "/="] or held.ends_with("localScale") and s.op == "=" else "0.0"
	return "%s %s float3(%s.x, %s.y, %s);" % [held, s.op, value, value, third]


# The class whose node a place is of: this script's, or that of the node a system's parameter is
func _place_class(e: Dictionary) -> String:
	while e.k in ["attr", "index"]:
		e = e.obj
	return sys_params[e.id].cls if e.k == "name" and sys_params.has(e.id) else info.get("name", "")


# Whether a place goes through an object that may be null, or a dictionary's `get`: Purr changes neither where it is
static func _through(e: Dictionary) -> bool:
	while e.k in ["attr", "index"]:
		e = e.obj
	return e.k in ["data_some", "data_get"]


# `held.count = 3` of a `held` that may be null: the object taken out, changed and put back. The value and the place's indexes
# are worked out first, as what they call may change that object too
func _assign_through(s: Dictionary, pad: String, depth: int, out: Array) -> void:
	s = _in_place(s)
	if s.is_empty():
		return
	var value: Dictionary = s.value
	if not value.k in ["num", "bool", "str", "null"] and not (value.k == "data_raw" and _kept.has(value.text)):
		var v := expr(value)
		if v[0] == "":
			return
		if lower.purr_of_ctx(v[1]) != "":
			value = {"k": "data_raw", "text": _kept_ahead(s, v[0], v[1], "given"), "type": v[1], "line": s.line, "col": s.col}
	var target: Dictionary = (_settled_place(s.target) if _runs_code(s.target) else s.target).duplicate(true)
	var last := target
	while last.obj.k in ["attr", "index"]:
		last = last.obj
	_put_backs.append([])
	var o := expr(last.obj, true)
	last.obj = {"k": "data_raw", "text": o[0], "type": o[1], "line": s.line, "col": s.col}
	if o[0] != "":
		var its := block([s.merged({"target": target, "value": value}, true)], depth)
		_nested -= its.size()   # the statement itself, and none in it
		out.append_array(its)
	var backs: Array = _put_backs.pop_back()
	backs.reverse()
	for taken in backs:
		out.append({"text": pad + taken.back, "line": s.line})


# A local's name nothing else in the function has. The place a loop's variable or another name stands for is where that was
# declared, so each line that takes it out would name its local alike
func _named_once(name: String) -> String:
	var times: int = _names.get(name, 0) + 1
	_names[name] = times
	return name if times == 1 else "%s_n%d" % [name, times]


# The object at the place `e` in a local of its own, ahead, for what Purr can't do to it where it is; what is being
# lowered puts it back after (_put_backs). `type` is what it's taken as
func _taken_out(e: Dictionary, type: String) -> Array:
	var none := type.ends_with("?")
	var name := _named_once("out__%d_%d_%d" % [e.get("line", 0), e.get("col", 0), _ahead.size()])
	var purr := lower.purr_of_ctx(type)
	var place := _settled_place(e.e if e.k == "data_some" else e)
	if place.k == "data_get":
		var map := expr(place.obj, true)
		var key: String = expr(place.index)[0]
		if map[0] == "" or key == "":
			return ["", ""]
		var got := {"text": "mut %s %s = %s.Get(%s)%s;" % [purr, name, map[0], key, "" if none else " ?? %s { }" % purr], "line": e.line}
		_ahead.append(got)
		_put_backs.back().append({"take": got, "back": "if (%s.Has(%s)) %s[%s] = %s;" % [map[0], key, map[0], key, name + "!" if none else name]})
		return [name, type]
	var from := expr(place, true)
	if from[0] == "":
		return ["", ""]
	var optional: bool = from[1].ends_with("?")
	var take := {"text": "mut %s %s = %s%s;" % [purr, name, from[0], " ?? %s { }" % purr if optional and not none else ""], "line": e.line}
	_ahead.append(take)
	var back := "%s = %s;" % [from[0], name + "!" if none and not optional else name]
	if optional and not none:
		back = "if (%s != null) %s" % [from[0], back]
	_put_backs.back().append({"take": take, "back": back})
	return [name, type]


# A place whose index is worked out once, and the node a call gives that it is of. `value`: what is worked out before the
# place is set, and may put another node there: `(a if near else b).hp += turn()`. (Godot reads a field's own name after it)
func _settled_place(e: Dictionary, value := {}) -> Dictionary:
	while e.k == "paren":
		e = e.e
	if e.k in ["call", "ternary", "binary"] or not value.is_empty() and e.k in ["attr", "index"] and _changed_by(e, value):   # (`nearest() as Enemy`)
		var type: String = _quietly(e)[1]
		if type.begins_with("Entity") and (_runs_code(e) or not value.is_empty() and _changed_by(e, value)):
			return _raw(e, _kept_ahead(e, expr(e)[0], type, "node"), type)
	match e.k:
		"attr":
			return e.merged({"obj": _settled_place(e.obj, value)}, true)
		"data_some":
			return e.merged({"e": _settled_place(e.e, value)}, true)
		"index", "data_get":
			var index: Dictionary = e.index
			var obj := _settled_place(e.obj, value)   # (whose place it is comes before the index, as Godot finds it)
			if not index.k in ["num", "str", "data_raw"] and not (index.k == "name" and locals.has(index.id) and not assigned.has(index.id)):
				var r := expr(index)
				if r[0] != "":
					if _may_change(index):
						_ran += 1
					index = {"k": "data_raw", "text": _kept_ahead(index, r[0], r[1], "at"), "type": r[1], "line": index.line, "col": index.col, "above": _above_zero(index)}
			return e.merged({"obj": obj, "index": index}, true)
	return e


# Parts written side by side, `how` giving each one's [Purr, type]: from left to right, but for a field named alone, which
# Godot reads when what the parts are for runs, so a call after it that changes it is worked out first. `places`: the
# parts that are handed over where they are, by number
func _in_turn(given: Array, how := Callable(), places := {}) -> Array:
	var parts := given.map(func(p: Dictionary) -> Dictionary: return p.e if p.k == "number" else p)   # (_numbers_in)
	var said := []
	var ends := []
	var puts := []
	var ran := []
	var late_at := {}
	for i in parts.size():
		var r: Array = how.call(i) if how.is_valid() else expr(given[i])
		if i > 0 and not places.has(i) and r[0] != "" and not _kept.has(r[0]) and lower.purr_of_ctx(r[1]) != "":
			var changes := _changes_by(parts[i])
			if not changes.is_empty() and range(i).any(func(n: int) -> bool: return _read_after(parts[n], said[n][1], parts[i], changes)):
				r = [_kept_ahead(parts[i], r[0], r[1], "first"), r[1]]
				_put += 1
		said.append(r)
		ends.append(_ahead.size())
		puts.append(_put)
		ran.append(_ran)
		if _late(parts[i]) != "" or _of_its_class(parts[i]):
			late_at[i] = true
	for i in range(parts.size() - 2, -1, -1):
		if late_at.has(i) or places.has(i) or _stays(parts[i]) or not _done_since(puts[i], ends[i]) and ran.back() == ran[i]:
			continue
		var done := _done_to(parts[i], said[i][1], parts.slice(i + 1))
		if done != PurrLowerOrder.EDITED and (puts.back() > puts[i] or done == PurrLowerOrder.SET or _only_here(parts[i], said[i][1])):
			said[i] = _items_kept(said[i], parts[i], ends[i])
	return said


# What a call is given, worked out ahead of the line where what it's called `on` runs code of its own, or is found by what
# they change: in Godot that comes last. `places`: the ones that are handed over where they are, by number
func _before_on(on: Dictionary, parts: Array, args: Array, places := {}) -> Array:
	return _args_ahead(parts, args, places) if _runs_code(on) or _changed_by(on, parts) else args


func _args_ahead(parts: Array, args: Array, places := {}) -> Array:
	for i in args.size():
		if args[i][0] == "" or places.has(i) or _stays(parts[i]) or _late(parts[i]) != "" or _of_its_class(parts[i]) \
				or PurrLower.by_reference(args[i][1]) and PurrLowerLists.written(parts[i]).k in ["name", "attr", "index"]:
			continue
		args[i] = _items_kept(args[i], parts[i], _ahead.size())
		_put += 1
	return args


# The same for a line that asks for each again
func _given_ahead(on: Dictionary, parts: Array) -> Array:
	if parts.any(func(p: Dictionary) -> bool: return p.k == "lambda") or not _runs_code(on) and not _changed_by(on, parts):
		return parts
	var args := _before_on(on, parts, _in_turn(parts))
	return range(parts.size()).map(func(i: int) -> Dictionary: return parts[i] if args[i][0] == "" or _stays(parts[i]) else _raw(parts[i], args[i][0], args[i][1]))


# What the calls written in `node` may change. (A field's first value is looked at before that's known, and can't call any)
func _changes_by(node: Variant) -> Dictionary:
	return {} if lower.order == null else lower.order.changed_by(node, fname)


# Whether `e` reads something that `by` changes
func _changed_by(e: Dictionary, by: Variant) -> bool:
	var changes := _changes_by(by)
	return not changes.is_empty() and lower.order.read_in(e).keys().any(func(n: String) -> bool: return changes.has(n))


# Whether Godot has `e` as `by` leaves it, which comes after it: a field alone, or an array or a dictionary that `by` changes
func _read_after(e: Dictionary, type: String, by: Dictionary, changes: Dictionary) -> bool:
	var own := _late(e)
	if own == "" and _of_its_class(e):
		own = PurrLowerLists.written(e).name
	return changes.has(own) or _done_to(e, type, [by]) == PurrLowerOrder.EDITED


# What `after`, which runs next, does to the array or the dictionary that `e` names: PurrLowerOrder.EDITED where it only
# changes it, and SET where it only puts another there. 0 where that can't be told
func _done_to(e: Dictionary, type: String, after: Array) -> int:
	if not PurrLower.by_reference(type):
		return 0
	var names := []   # on the way to it, its own first
	var among := {}   # those of them whose element is on the way: another may be there once they change
	var at := PurrLowerLists.written(e)
	if at.k == "name" and locals.get(at.id, "") == "Alias" and aliases.has(at.id):
		at = PurrLowerLists.written(aliases[at.id])
	while at.k in ["attr", "data_some", "index"]:
		if at.k == "index":
			if names.is_empty() or not _stays(at.index):
				return 0
			among[names.size()] = true
		elif at.k == "attr":
			names.append(at.name)
		at = PurrLowerLists.written(at.e if at.k == "data_some" else at.obj)
	if at.k == "name" and at.id != "self":
		names.append(at.id)
	if at.k != "name" or names.is_empty() or locals.get(at.id, "") == "Alias" and not at.has("own") or names.any(func(n: String) -> bool: return lower.has_function(PurrGDParser.GETTER % n)):
		return 0
	var changes := _changes_by(after)
	var edited: bool = changes.get(names[0], 0) & PurrLowerOrder.EDITED != 0
	var is_set := range(names.size()).any(func(i: int) -> bool: return changes.get(names[i], 0) & (PurrLowerOrder.SET | PurrLowerOrder.REFILLED if among.has(i) else PurrLowerOrder.SET) != 0)
	return 0 if edited == is_set else PurrLowerOrder.EDITED if edited else PurrLowerOrder.SET


# Whether surely nothing but the line has what was read of `e`. Not so for an array, a dictionary or an object that is held
# somewhere, or that has such a one in it: Godot hands over that one, as it is by then
func _only_here(e: Dictionary, type: String) -> bool:
	var held := func(t: String) -> bool: return PurrLower.by_reference(t) or lower.data.types.has(t.trim_suffix("?"))
	return not held.call(type) or PurrLower.by_reference(type) and lower.order.makes(e) and not PurrLower.parse_generic(type).slice(1).any(held)


# A dictionary's keys and values, in that order: [[key, value], ...]
func _pairs_in_turn(pairs: Array) -> Array:
	var flat := []
	for pair in pairs:
		flat.append_array(pair)
	flat = _in_turn(flat)
	return range(pairs.size()).map(func(i: int) -> Array: return [flat[i * 2], flat[i * 2 + 1]])


# Whether something was done ahead since `_put` was `put` and _ahead had `from` lines: what was read before it is kept
func _done_since(put: int, from: int) -> bool:
	return _put > put or _ahead.slice(from).any(func(l: Dictionary) -> bool: return PurrLowerEffects.OPEN in l.text)


# Whether `e` is an object's own field alone, in a function of its class: Godot reads it once what stands beside it has run
func _of_its_class(e: Dictionary) -> bool:
	var at := PurrLowerLists.written(e)
	return at.k == "attr" and at.obj.k == "name" and at.obj.id == "self__" and not at.obj.has("named")


# The node's own field that `e` is alone, `hp` or `self.hp`: "" for anything else, and for a property, whose getter runs there
func _late(e: Dictionary) -> String:
	var name := PurrLowerOrder.own_name(e)
	if name == "" or info.is_empty() or (PurrLowerLists.written(e).k == "name" and (locals.has(name) or renamed.has(name))) or lower.has_property(info.name, name):
		return ""
	return name if lower.declaring(info.name, "fields", name) != "" else ""


# Whether `e` is the same whatever runs beside it: a number, a vector or a list of them, or a local that holds a value
func _stays(e: Dictionary) -> bool:
	match e.k:
		"num", "str", "bool", "null":
			return true
		"paren", "unary", "number":
			return _stays(e.e)
		"call":
			return e.callee.k == "name" and e.callee.id in ["Vector2", "Vector3", "Vector2i", "Vector3i"] and e.args.all(_stays)
		"array":
			return e.items.all(_stays)
		"attr":   # `Vector3.UP`
			return e.obj.k == "name" and e.obj.id in ["Vector2", "Vector3", "Vector2i", "Vector3i", "Color"] and not locals.has(e.obj.id)
		"name":
			return e.id == "self" or locals.has(e.id) and locals[e.id] != "Alias" and not renamed.has(e.id) and not PurrLower.by_reference(locals[e.id])
	return false


# How tightly Purr holds each operator, as C# does; what stands alone is above them all
const _HOLDS := {"?": 2, ":": 2, "=>": 1, "??": 2, "||": 3, "&&": 4, "|": 5, "^": 6, "&": 7, "==": 8, "!=": 8, "<": 9, ">": 9, "<=": 9, ">=": 9,
	"<<": 10, ">>": 10, "+": 11, "-": 11, "*": 12, "/": 12, "%": 12}
const _SIGN := 13
const _ALONE := 14


static func _color_text(color: Color) -> Array:
	return ["Color(%s, %s, %s, %s)" % [PurrLower._float(color.r), PurrLower._float(color.g), PurrLower._float(color.b), PurrLower._float(color.a)], "Color"]


# `Color(...)`: its parts, another color with an alpha of its own, or text (`Color("ff8800")`), which is worked out here
func _color_made(e: Dictionary, args: Array, joined: String) -> Array:
	if args.size() in [1, 2] and args[0][1] == "Color":
		return [args[0][0] if args.size() == 1 else "%s.WithAlpha(%s)" % [_under(args[0][0], _ALONE), args[1][0]], "Color"]
	if args.size() in [1, 2] and args[0][1] == "String":
		if e.args[0].k != "str":
			err(e, "PGD0022", "The match makes a color from text only where the text is written there: `Color(\"ff8800\")`. Pass a Color instead, or write its parts: `Color(1.0, 0.5, 0.0)`.")
			return ["", ""]
		var named := Color.from_string(e.args[0].text, Color(-1, -1, -1, -1))
		if named.r < 0.0:
			err(e.args[0], "PGD0022", "`%s` isn't a color. Write a name like `orange`, or hex like `ff8800`." % e.args[0].text)
			return ["", ""]
		if args.size() == 1:
			return _color_text(named)
		return ["%s.WithAlpha(%s)" % [_color_text(named)[0], args[1][0]], "Color"]
	return ["Color(%s)" % joined, "Color"]


# `text` as an operand of what holds as tightly as `least`: in parentheses where what it is made of holds less
static func _under(text: String, least: int) -> String:
	return "(%s)" % text if _held(text) < least else text


# How tightly the loosest operator of `text` holds, those in brackets and in text of its own left out
static func _held(text: String) -> int:
	var least := _SIGN if text.left(1) in ["-", "!", "~"] else _ALONE
	if not " " in text:
		return least
	var depth := 0
	var i := 0
	while i < text.length():
		var c := text[i]
		if c == "\"":
			i = _past_text(text, i)
			continue
		if c in ["(", "[", "{"]:
			depth += 1
		elif c in [")", "]", "}"]:
			depth -= 1
		elif c == " " and depth == 0:
			var end := text.find(" ", i + 1)
			if end > 0:
				least = mini(least, _HOLDS.get(text.substr(i + 1, end - i - 1), _ALONE))
		i += 1
	return least


# Where the text that begins at `i` ends: past its last quote, and past the ones in the values a `$"..."` holds
static func _past_text(text: String, i: int) -> int:
	var filled := i > 0 and text[i - 1] == "$"
	i += 1
	while i < text.length() and text[i] != "\"":
		if text[i] == "\\":
			i += 1
		elif filled and text[i] == "{":
			if text.substr(i + 1, 1) == "{":
				i += 2
				continue
			var depth := 1
			i += 1
			while i < text.length() and depth > 0:
				if text[i] == "\"":
					i = _past_text(text, i)
					continue
				depth += 1 if text[i] == "{" else -1 if text[i] == "}" else 0
				i += 1
			continue
		i += 1
	return i + 1


# A value read before something was put back, kept as it was: `slots[0].count + slots[0].take(1)`
func _kept_before(r: Array, e: Dictionary, from: int, name: String) -> Array:
	if r[0] == "" or lower.purr_of_ctx(r[1]) == "" or r[0].is_valid_float() or r[0] in ["true", "false"] or _kept.has(r[0]):
		return r
	var kept := _named_once("%s__%d_%d" % [name, e.line, e.col])
	_ahead.insert(from, {"text": "%s %s = %s;" % [lower.purr_of_ctx(r[1]), kept, r[0]], "line": e.line})
	_kept[kept] = e
	return [kept, r[1]]


# The same of what is handed on: a list written there by its items, as the list is of the type it's handed as (`[hp, 2]`, of
# floats)
func _items_kept(r: Array, e: Dictionary, from: int) -> Array:
	var list := PurrLowerLists.written(e)
	if list.k != "array" or not list.has("texts") or r[0] != "[%s]" % ", ".join(list.texts):
		return _kept_before(r, e, from, "before")
	var texts := PackedStringArray()
	for i in list.items.size():
		var type: String = list.types[i]
		if type == "int" and r[1] == "Array[PlayerID]" or type == "Null":
			type = r[1].substr(6).trim_suffix("]")
		elif r[1] in ["Array[int]", "Array[float]"]:
			type = _number(["", type])[1]
		var had := _ahead.size()
		texts.append(list.texts[i] if _stays(list.items[i]) else _kept_before([list.texts[i], type], list.items[i], from, "before")[0])
		from += _ahead.size() - had
	return ["[%s]" % ", ".join(texts), r[1]]


# Writes what the statement at `at` asked to have done before it (_ahead), and starts over
func _put_ahead(out: Array, at: int, pad: String) -> void:
	for i in _ahead.size():
		out.insert(at + i, {"text": pad + _ahead[i].text, "line": _ahead[i].line})
		if _ahead[i].has("beside"):
			_nested += 1
	_ahead = []


# ...and what it asked to have done after it: once it's known not to be lost, as those are no lines of its own
func _put_after(out: Array, pad: String) -> void:
	for line in _after:
		out.append({"text": pad + line.text, "line": line.line})
	_after = []


# `l && r`, or `l || r`, where `r` needs the lines of _ahead from `from` on: they run only where `l` lets `r` be asked
func _only_where(l: String, op: String, r: String, from: int, e: Dictionary, name := "both") -> String:
	var both := _named_once("%s__%d_%d" % [name, e.line, e.col])
	var lines := _ahead.slice(from)
	_ahead.resize(from)
	_ahead.append({"text": "mut bool %s = %s;" % [both, l], "line": e.line})
	_ahead_block("if (%s%s)" % ["" if op == "&&" else "!", both], lines, "%s = %s;" % [both, r], e.line)
	return both


# A test of a chain: an `if`'s, or a `match` branch's. One after the first that needs lines of its own ahead goes in an
# `else { ... }`, so they run only when it's reached. `nest` counts those, for the caller to close
func _chain_test(first: bool, cond: String, from: int, pad: String, nest: int, line: int, out: Array) -> int:
	var at := pad + "    ".repeat(nest)
	if _ahead.size() == from or first:
		out.append({"text": "%s%sif (%s)" % [at, "" if first else "else ", cond], "line": line})
		return nest
	out.append({"text": at + "else", "line": line})
	out.append({"text": at + "{", "line": line})
	at += "    "
	for l in _ahead.slice(from):
		out.append({"text": at + l.text, "line": l.line})
	_ahead.resize(from)
	out.append({"text": "%sif (%s)" % [at, cond], "line": line})
	return nest + 1


func _close_chain(pad: String, nest: int, line: int, out: Array) -> void:
	for n in range(nest - 1, -1, -1):
		out.append({"text": pad + "    ".repeat(n) + "}", "line": line})


# `for i in range(start, end, step):`'s head. Godot works the three out once, before the loop, so an end the body may
# change is kept (`range(tags.size())` whose body adds a tag ends), and what the body does to `i` is that pass's alone.
# `counted` is the end of a `for i in 3:`, lowered already. False where it was refused
func _counted_loop(s: Dictionary, args: Array, counted: Array, pad: String, out: Array) -> bool:
	var given := [counted] if not counted.is_empty() else []
	if counted.is_empty():
		var said := _in_turn(args, func(i: int) -> Array:   # (the end and the step stand ahead of the loop)
			var r := expr(args[i])
			if i > 0 and r[0] != "" and not _stays(args[i]) and _runs_code(args.slice(0, i + 1)):
				r[0] = _kept_ahead(args[i], r[0], r[1], "given")
				_put += 1
			return r)
		for i in args.size():
			var r: Array = said[i]
			if r[0] == "":
				return false
			if r[1] == "PlayerID":
				_player_arith_err(args[i], "range")
				return false
			if r[1] == "float":
				r = ["int(%s)" % r[0], "int"]
			given.append(_number(r))
	var end_at := 0 if given.size() == 1 else 1
	var from: String = given[0][0] if end_at == 1 else "0"
	var to: String = given[end_at][0]
	var names := PurrLower._assigned(s.body)
	var changed: Dictionary = lower._assigned_too(s.body)   # (`take(cards)`, where `take` changes what it is handed, or `var mine := cards`, `mine.append(1)`)
	changed.merge(lower.order.changed_in(s.body, fname))   # (`self.cards.append(1)`)
	if not _settled(args[end_at], changed, s.body) and not _kept.has(to):
		out.append({"text": "%sint %s__end_%d = %s;" % [pad, s.name, s.line, to], "line": s.line})
		to = "%s__end_%d" % [s.name, s.line]
	var step := "1" if given.size() < 3 else str(given[2][0])
	if not step.is_valid_int() and not _settled(args[2], changed, s.body) and not _kept.has(step):
		out.append({"text": "%sint %s__step_%d = %s;" % [pad, s.name, s.line, step], "line": s.line})
		step = "%s__step_%d" % [s.name, s.line]
	if step.is_valid_int() and int(step) == 0:
		err(args[2], "PGD0009", "A `range` can't have a step of 0: the loop would never end.")
		return false
	locals[s.name] = "int"
	if not names.has(s.name) and not step.begins_with("-") and step.is_valid_int() and (end_at == 0 or counted.is_empty() and _above_zero(args[0])):
		_from_zero[s.name] = true
	var i: String = s.name + "__at" if names.has(s.name) else s.name
	var test := "%s < %s" % [i, to]
	if not step.is_valid_int():
		test = "%s > 0 ? %s < %s : %s < 0 && %s > %s" % [step, i, to, step, i, to]
	elif int(step) < 0:
		test = "%s > %s" % [i, to]
	out.append({"text": "%sfor (mut int %s = %s; %s; %s)" % [pad, i, from, test, i + "++" if step == "1" else "%s += %s" % [i, step]], "line": s.line})
	if i != s.name:
		s.body = [{"k": "loop_copy", "name": s.name, "from": i, "line": s.line, "col": s.col}] + s.body.filter(func(b): return b.k != "loop_copy")
	return true


# What `for tag in tags:` goes through. Godot goes on through the array it began with where the body, or a function it
# calls, sets `tags` to another, so that is kept
func _looped_over(it: Dictionary, r: Array, s: Dictionary, pad: String, out: Array) -> Array:
	if it.k == "call" and it.callee.k == "attr" and it.callee.name == "duplicate" and PurrLower.by_reference(r[1]):
		# (written as the array itself, which it is a copy of only where it is kept. A local may be another name for any)
		var changed: Dictionary = lower.order.changed_in(s.body, fname)
		var moves := func(name: String) -> bool: return changed.has(name) or locals.has(name) and not changed.is_empty()
		return _kept_for(s, r, pad, out) if PurrLowerOrder.names_in(it.callee.obj).keys().any(moves) else r
	var keeps: String = s.get("keeps", "")   # `rows[0].items`, where the lines take that row out
	if not PurrLower.by_reference(r[1]) or keeps == "" and not it.k in ["name", "attr"]:
		return r
	var name := PurrLowerAliases._last(it)
	var changes: int = lower.order.changed_in(s.body, fname).get(name, 0)
	if changes & PurrLowerOrder.SET == 0 and keeps == "":
		return r
	if changes & PurrLowerOrder.EDITED != 0:
		err(s, "PGD0125", "The loop goes through `%s`, and what it does both %s and changes it. Loop over a copy: `for %s in %s.duplicate():`." % ([_gd_text(it), "sets `%s` to another" % name, s.name, _gd_text(it)] \
				if keeps == "" else [keeps, "puts another there", s.name, keeps]))
		return ["", ""]
	return _kept_for(s, r, pad, out)


func _kept_for(s: Dictionary, r: Array, pad: String, out: Array) -> Array:
	var kept := _named_once("%s__in_%d" % [s.name, s.line])
	out.append({"text": "%s%s %s = %s;" % [pad, lower.purr_of_ctx(r[1]), kept, r[0]], "line": s.line})
	return [kept, r[1]]


# Whether a loop's end reads the same each time round without being kept: a number, a constant, or a local, a field or a
# list's size that nothing in the body changes, nor could through a function it calls
func _settled(e: Dictionary, names: Dictionary, body: Array) -> bool:
	match e.k:
		"num":
			return true
		"unary", "paren":
			return _settled(e.e, names, body)
		"name":
			if (locals.has(e.id) and not e.has("own")) or not _const(const_class, e.id).is_empty():
				return not names.has(e.id)
			return not names.has(e.id) and not _runs_code(body)
		"attr":
			return e.obj.k == "name" and e.obj.id == "self" and _settled({"k": "name", "id": e.name, "own": true}, names, body)
		"call":
			return (e.callee.k == "attr" and e.callee.name == "size" and e.args.is_empty() and _settled(e.callee.obj, names, body) and not _changed_by_another(e.callee.obj, names, body)) \
				or (e.callee.k == "name" and e.callee.id == "get_slide_collision_count" and not _runs_code(body))
	return false


# Whether a loop's body, which changes `names`, may change the array `e` by another name it has: this function was handed one of
# them, or gave it that name itself
func _changed_by_another(e: Dictionary, names: Dictionary, body: Array) -> bool:
	var its := PurrLowerOrder.own_name(e)
	var changed := names.keys().map(_place_named)
	var given := is_given(its) and not e.has("own")
	if given and _shares(its) or locals.get(its, "") == "Alias" and not e.has("own"):
		return changed.any(func(n: String) -> bool: return not _is_own(n) or n == _place_named(its)) or _runs_code(body)
	return changed.has(its) or not given and not _is_own(its) and changed.any(func(n: String) -> bool: return is_given(n) and lower.written_by_name(fname).has(_number_of(n)))


# The local or the field that `name` is another one for, `cards` for the `deck` of `var deck := cards`. Itself where it is none
func _place_named(name: String) -> String:
	if locals.get(name, "") != "Alias":
		return name
	var on := _named_place({"k": "name", "id": name})
	return PurrLower._place_root(aliases.get(on.id, on) if on.k == "name" and locals.get(on.id, "") == "Alias" else on)


# Whether a local has an array or a value of its own, which no other name has
func _is_own(name: String) -> bool:
	return locals.has(name) and locals[name] != "Alias" and not is_given(name)


# The number of the parameter a local is, -1 for one that is none
func _number_of(name: String) -> int:
	return int(str(local_keys.get(name, "")).get_slice(".", 2)) if is_given(name) else -1


# Whether this function changes what a parameter was handed by another name for it too
func _shares(name: String) -> bool:
	var key := str(local_keys.get(name, "")).trim_prefix("param:")
	return is_given(name) and lower.shares(key.get_slice(".", 0), key.get_slice(".", 1), _number_of(name))


# Whether a body calls a function a script wrote, which may change any field
func _runs_code(node) -> bool:
	if node is Array:
		return node.any(_runs_code)
	if not node is Dictionary:
		return false
	if node.get("k", "") == "call":
		var c: Dictionary = node.callee
		var fn: String = c.id if c.k == "name" else (c.name if c.k == "attr" else "")
		if fn == "super" or fn == "move_and_slide" or lower.has_function(fn) or lower.has_function(PurrLowerOrder.handed_function(node)):
			return true
	for key in node:
		if (node[key] is Array or node[key] is Dictionary) and _runs_code(node[key]):
			return true
	return false


# Whether working out `e` may change something: it runs code, or takes from an array (`cards.pop_back()`)
func _may_change(e: Variant) -> bool:
	return _runs_code(e) or not _changes_by(e).is_empty()


# `for n in [1, 2, 3]:`: the list written there, in a local of its own
func _written_list(s: Dictionary, it: Dictionary, pad: String, out: Array) -> Array:
	var r := expr(it)
	if r[0] == "" or r[1] == "EmptyArray":
		if r[1] == "EmptyArray":
			err(it, "PGD0009", "This list is empty, so the loop never runs.")
		return ["", ""]
	if s.type != "":
		r[1] = "Array[%s]" % lower._ctx_type(s.type, _ctx_cls())
	var purr := lower.purr_of_ctx(r[1])
	if purr == "":
		err(it, "PGD0009", "The match can't tell what this list holds. Name the type: `for %s: int in [1, 2]:`." % s.name)
		return ["", ""]
	var kept := "%s__in_%d" % [s.name, s.line]
	out.append({"text": "%s%s %s = %s;" % [pad, purr, kept, r[0]], "line": s.line})
	return [kept, r[1]]


# The statement that first needed each part of the node's state (`firsts`), so a refusal names the line that asks
# for it: an inner block's statement is met before the one holding it, and kept
func _needs_now() -> Array:
	return [needs.xf, needs.character + needs.character3d + needs.vehicle, needs.comp, needs.world, needs.layers, needs.animator,
		needs.parents.size(), needs.agent]


func _note_firsts(s: Dictionary, had: Array) -> void:
	var now := _needs_now()
	for i in FIRSTS.size():
		var key: String = FIRSTS[i]
		var grew: bool = now[i] >= 2 and had[i] < 2 if key == "write" else now[i] > had[i]
		if grew and not firsts.has(key):
			firsts[key] = {"line": s.get("line", 0), "col": s.get("col", 1)}
			if key == "xf" and lower._classes.has(info.get("name", "")):
				lower.note_place(info.name, firsts[key], info.file)


const FIRSTS := ["xf", "character", "write", "world", "layers", "animator", "parents", "agent"]


# ---------------------------------------------------------------------------
# Raycasts: Godot's space state and its query, as Box3D's Physics.Raycast
#
#     var space := get_world_3d().direct_space_state          (nothing: the match's physics is read where it's cast)
#     var query := PhysicsRayQueryParameters3D.create(a, b)   float3 query_from = a; float3 query_to = b;
#     query.exclude = [self]                                  (the cast passes this body)
#     var hit := space.intersect_ray(query)                   bool hit_found = physics.Raycast(query_from, query_to, out var hit, body);
#     if hit: ... hit.position, hit.normal, hit.collider      hit_found, hit.point, hit.normal, hit.entity

const RAY_FIELDS := {"position": ["point", "Vector3"], "normal": ["normal", "Vector3"], "collider": ["entity", "Entity"]}


func _ray_var(s: Dictionary, pad: String, out: Array) -> bool:
	var v = s.value
	if v == null:
		return false
	if v.k == "attr" and v.name == "direct_space_state":
		locals[s.name] = "Space"
		because(ANOTHER_NAME)
		return true
	if v.k == "call" and v.callee.k == "attr" and v.callee.obj.k == "name" and v.callee.obj.id == "Simulated" and v.callee.name in ["rewind_3d", "rewind_2d"]:
		var want_flat: bool = v.callee.name == "rewind_2d"
		if want_flat != lower.flat:
			err(v, "PGD0077", "`Simulated.%s()` is for %s games. Use `Simulated.%s()` here." % [v.callee.name, "2D" if want_flat else "3D", "rewind_2d" if lower.flat else "rewind_3d"])
			return true
		if not v.args.is_empty():
			err(v, "PGD0077", "`Simulated.%s()` takes no arguments." % v.callee.name)
			return true
		needs.physics = true
		needs.view_time = true
		lower.physics = true
		locals[s.name] = "RewindSpace"
		out.append({"text": "%sbool %s_ok = physics.Rewind(viewTime, out var %s);" % [pad, s.name, s.name], "line": s.line})
		return true
	if _is_query(v):
		var q := _query(v)
		if not q.is_empty():
			locals[s.name] = "RayQuery"
			_queries[s.name] = {"exclude": q[2], "areas": false, "mask": q[3], "inside": false, "either": {}, "at_line": {}}
			var vec := "float2" if lower.flat else "float3"
			out.append({"text": "%s%s %s_from = %s;" % [pad, vec, s.name, q[0]], "line": s.line})
			out.append({"text": "%s%s %s_to = %s;" % [pad, vec, s.name, q[1]], "line": s.line})
		return true
	if not (v.k == "call" and v.callee.k == "attr" and v.callee.name == "intersect_ray"):
		return false
	var space: Dictionary = v.callee.obj
	var rewound: bool = space.k == "name" and locals.get(space.id, "") == "RewindSpace"
	if not ((space.k == "attr" and space.name == "direct_space_state") or (space.k == "name" and locals.get(space.id, "") == "Space") or rewound):
		err(v, "PGD0077", "Use `%s().direct_space_state.intersect_ray(query)` or cast on `Simulated.%s()`." % [_world_fn(), "rewind_2d" if lower.flat else "rewind_3d"])
		return true
	if v.args.size() != 1:
		err(v, "PGD0077", "`intersect_ray` needs a query: `intersect_ray(%s.create(from, to))`." % _ray_params())
		return true
	var a: Dictionary = v.args[0]
	var from := ""
	var to := ""
	var exclude := false
	var areas := false
	var inside := false
	var mask := ALL_LAYERS
	if _is_query(a):
		var q := _query(a)
		if q.is_empty():
			return true
		from = q[0]
		to = q[1]
		exclude = q[2]
		mask = q[3]
	elif a.k == "name" and _queries.has(a.id):
		from = a.id + "_from"
		to = a.id + "_to"
		exclude = _queries[a.id].exclude
		areas = _queries[a.id].areas
		mask = _queries[a.id].mask
		inside = _queries[a.id].inside
	else:
		err(a, "PGD0077", "Create the ray query here or in a local: `%s.create(from, to)`." % _ray_params())
		return true
	var receiver: String = space.id if rewound else "physics"
	if not rewound:
		needs.physics = true
		lower.physics = true
	var tail := ""
	if exclude and body_class:
		needs.xf = maxi(needs.xf, 1)
		tail = ", body"
	var line := {}
	locals[s.name] = "Ray"
	if a.k == "name" and _changes_between(_queries[a.id], v, "PGD0078"):
		return true
	if lower.flat and not inside:
		# Box2D's ray meets what it starts in, there, with no normal: that's hit_from_inside, and Godot.RayPast passes it by
		tail = (tail if tail != "" else ", default") + (", true" if areas else ", false") + PurrLowerLayers.ray(mask)
		line = {"text": "%sbool %s_found = Godot.RayPast(%s, %s, %s, out var %s%s);" % [pad, s.name, receiver, from, to, s.name, tail], "line": s.line}
	elif inside and not lower.flat:
		# hit_from_inside: a point cast that meets what it starts in, there, with no normal (Godot's is zero too)
		tail = (tail if tail != "" else ", default") + (", true" if areas else ", false") + ", true" + PurrLowerLayers.ray(mask)
		line = {"text": "%sbool %s_found = %s.Cast(Box3D.Sphere { radius = 0.0 }, %s, quaternion.identity, %s, out var %s%s);" % [pad, s.name, receiver, from, to, s.name, tail], "line": s.line}
	else:
		if areas:
			tail = (tail if tail != "" else ", default") + ", true"
		tail += PurrLowerLayers.ray(mask)   # its QueryFilter, worked out when every body's layer is known
		line = {"text": "%sbool %s_found = %s.Raycast(%s, %s, out var %s%s);" % [pad, s.name, receiver, from, to, s.name, tail], "line": s.line}
	_rays[s.name] = {"line": line, "read": false}
	out.append(line)
	return true


func _is_query(e: Dictionary) -> bool:
	return e.k == "call" and e.callee.k == "attr" and e.callee.obj.k == "name" \
		and e.callee.obj.id == _ray_params() and e.callee.name == "create"


# The game's ray query, space and vector: 2D's in a 2D game (PurrLower.flat), 3D's in a 3D one
func _ray_params() -> String:
	return "PhysicsRayQueryParameters2D" if lower.flat else "PhysicsRayQueryParameters3D"


func _shape_params() -> String:
	return "PhysicsShapeQueryParameters2D" if lower.flat else "PhysicsShapeQueryParameters3D"


func _world_fn() -> String:
	return "get_world_2d" if lower.flat else "get_world_3d"


func _vec() -> String:
	return "Vector2" if lower.flat else "Vector3"


# PhysicsRayQueryParameters3D.create(from, to[, mask[, exclude]]) (2D's in a 2D game): [from, to, whether it passes
# this body], or []
func _query(e: Dictionary) -> Array:
	if e.args.size() < 2 or e.args.size() > 4:
		err(e, "PGD0077", "`%s.create` needs a start and an end: `create(from, to)`." % _ray_params())
		return []
	var from := expr(e.args[0])
	var to := expr(e.args[1])
	if from[0] == "" or to[0] == "":
		return []
	if from[1] != _vec() or to[1] != _vec():
		err(e, "PGD0077", "A ray needs two %s values. These are %s and %s." % [_vec(), from[1], to[1]])
		return []
	var mask := ALL_LAYERS
	if e.args.size() >= 3:
		mask = _mask(e.args[2])
		if mask < 0:
			return []
	var exclude := false
	if e.args.size() == 4:
		var r := _exclude(e.args[3])
		if r < 0:
			return []
		exclude = r == 1
	return [from[0], to[0], exclude, mask]


const ALL_LAYERS := 0xFFFFFFFF   # a ray's mask where it has none: every layer, as Godot's is


# A ray's collision mask: a number written there (`5`, `0b101`, `1 << 2 | 1`), which the build turns into its filter.
# -1 where it isn't one, said
func _mask(e: Dictionary) -> int:
	var v := _const_int(e)
	if v < 0:
		err(e, "PGD0078", "Write the collision mask as a constant, such as `4`, `0b101` or `1 << 2`. The build needs its value.")
	return v


# An int made of literals and | & << + alone; -1 for anything else
static func _const_int(e: Dictionary) -> int:
	if e.k == "paren":
		return _const_int(e.e)
	if e.k == "num" and not e.get("is_float", false):
		var t: String = str(e.text).replace("_", "")
		if t.begins_with("0x") or t.begins_with("0X"):
			return t.substr(2).hex_to_int()
		if t.begins_with("0b") or t.begins_with("0B"):
			return t.substr(2).bin_to_int()
		return int(t)
	if e.k == "binary" and e.op in ["|", "&", "<<", "+"]:
		var l := _const_int(e.l)
		var r := _const_int(e.r)
		if l < 0 or r < 0:
			return -1
		match e.op:
			"|": return l | r
			"&": return l & r
			"<<": return l << r if r < 32 else -1
			_: return l + r
	return -1


# `[self]` (1), `[]` (0), anything else said (-1)
func _exclude(e: Dictionary) -> int:
	var text: String = e.get("text", "").replace(" ", "")
	if e.k == "array" and text in ["[self]", "[get_rid()]", "[self.get_rid()]"]:
		return 1
	if e.k == "array" and text == "[]":
		return 0
	err(e, "PGD0078", "A simulated ray can only exclude this body: `exclude = [self]`.")
	return -1


# What the build writes a cast by: what a query is asked to do where the cast is, by the name it has in the script
const ASKED := {"exclude": "exclude", "areas": "collide_with_areas", "mask": "collision_mask", "inside": "hit_from_inside", "shape": "shape"}


func _queries_now() -> Dictionary:
	var now := {}
	for all: Dictionary in [_queries, _shape_queries]:
		for name in all:
			now[name] = all[name].duplicate()
	return now


# A block is over that began with the queries asked so (`was`): what it asked of one otherwise is asked or isn't after it, by
# whether it ran. `left`: nothing comes after it. One made in the block ends with it: another block may make its own of that name
func _queries_after(was: Dictionary, left: bool) -> void:
	for all: Dictionary in [_queries, _shape_queries]:
		for name in all.keys():
			if not was.has(name):
				all.erase(name)
				continue
			for what in ASKED:
				if all[name].get(what) != was[name].get(what):
					if not left:
						all[name].either[what] = all[name].at_line[what]
					all[name][what] = was[name][what]


# A loop's body begins: what it asks of a query is so from the second time on
func _queries_looped(body: Array) -> void:
	for all: Dictionary in [_queries, _shape_queries]:
		for name: String in all:
			for what in ASKED:
				var set_there = _set_attr_in(body, name, ASKED[what])
				if set_there != null:
					all[name].either[what] = set_there


# Whether what the query `q` is asked depends on which lines ran before the cast `v`, said where it's asked
func _changes_between(q: Dictionary, v: Dictionary, code_: String) -> bool:
	for what in q.either:
		err(q.either[what], code_, "The query's `%s` may change before `%s(%s)`. Make a query for each." % [ASKED[what], v.callee.name, v.args[0].id])
	return not q.either.is_empty()


# `query.exclude = [self]`, `query.collide_with_areas = true`
func _query_assign(s: Dictionary) -> bool:
	var t: Dictionary = s.target
	if t.k != "attr" or t.obj.k != "name" or not _queries.has(t.obj.id):
		return false
	var q: Dictionary = _queries[t.obj.id]
	_asked_at = t
	match t.name:
		"exclude":
			var r := _exclude(s.value)
			if r >= 0:
				_asked(q, "exclude", r == 1)
		"collide_with_areas":
			if s.value.k == "bool":
				_asked(q, "areas", s.value.value)
			else:
				err(s.value, "PGD0078", "Set `collide_with_areas` to `true` or `false` directly.")
		"collide_with_bodies":
			because(ALWAYS_SO)
			if not (s.value.k == "bool" and s.value.value):
				err(s.value, "PGD0078", "A simulated ray always hits bodies. Remove the `collide_with_bodies` line.")
		"collision_mask":
			var m := _mask(s.value)
			if m >= 0:
				_asked(q, "mask", m)
		"hit_from_inside":
			if s.value.k == "bool":
				_asked(q, "inside", s.value.value)
			else:
				err(s.value, "PGD0078", "Set `hit_from_inside` to `true` or `false` directly.")
		"hit_back_faces":
			# Godot's default; a concave shape's or a height map's faces are met from either side in the match
			because(ALWAYS_SO)
			if not (s.value.k == "bool" and s.value.value):
				err(s.value, "PGD0078", "A simulated ray always hits back faces. Remove the `hit_back_faces` line.")
		_:
			err(t, "PGD0078", "A ray's `%s` isn't supported. Use `exclude = [self]`, `collide_with_areas`, `collision_mask` or `hit_from_inside`." % t.name)
	return true


# A query's setting, which is written where it's cast
func _asked(q: Dictionary, setting: String, value: Variant) -> void:
	q[setting] = value
	q.at_line[setting] = _asked_at
	q.either.erase(setting)
	because(IN_THE_CAST)


# ...and one that is a value, as it is at this line: a cast after it reads what it's kept in
func _asked_value(q: Dictionary, name: String, setting: String, value: String, s: Dictionary, pad: String, out: Array) -> void:
	if q.kept.has(setting):
		out.append({"text": "%s%s = %s;" % [pad, q.kept[setting], value], "line": s.line})
		return
	if RegEx.create_from_string("^(?:float[23]\\b|quaternion\\.identity|[-+*/(), 0-9.])*$").search(value) == null:   # (what's a number written there is the same)
		var kept := _named_once("%s__%s" % [name, setting])
		out.append({"text": "%s%s %s = %s;" % [pad, lower.purr_of_ctx(_kind_asked(setting)), kept, value], "line": s.line})
		value = kept
	else:
		because(IN_THE_CAST)
	q[setting] = value


func _kind_asked(setting: String) -> String:
	return "float" if setting == "rot" and lower.flat else "Quaternion" if setting == "rot" else _vec()


# `hit.position`, `hit["position"]`: what the ray found
func _ray_field(e: Dictionary, hit: String, name: String) -> Array:
	if not RAY_FIELDS.has(name):
		err(e, "PGD0079", "A ray hit's `%s` isn't supported. Use `position`, `normal` or `collider`." % name)
		return ["", ""]
	if _rays.has(hit):
		_rays[hit].read = true
	var t: String = RAY_FIELDS[name][1]
	return ["%s.%s" % [hit, RAY_FIELDS[name][0]], _vec() if t == "Vector3" else t]


# ---------------------------------------------------------------------------
# Shape queries: Godot's PhysicsShapeQueryParameters3D, as Box3D's Physics.Overlap and Physics.Cast
#
#     var ball := SphereShape3D.new()            mut float ball_radius = 0.5;
#     ball.radius = 2.0                          ball_radius = 2.0;
#     var q := PhysicsShapeQueryParameters3D.new()   (nothing: what it's set to is read where it's used)
#     q.shape = ball; q.transform = global_transform; q.motion = v; q.collision_mask = 4; q.exclude = [self]
#     var near := space.intersect_shape(q)       bool near_any = physics.Overlap(Box3D.Sphere { radius = ball_radius }, ...,
#                                                    out mut var near ...); near.Remove(this);
#     for r in near: r.collider                  foreach (var r in near) ... r
#     var f := space.cast_motion(q); f[0]        bool f_hit = physics.Cast(..., at + motion, out var f_cast, body, ...);
#                                                float f_fraction = f_hit ? f_cast.fraction : 1.0; f_fraction

const SHAPE_FIELDS := {"Sphere": {"radius": ["0.5", "float"]}, "Box": {"size": ["float3(1.0, 1.0, 1.0)", "Vector3"]},
	"Capsule": {"radius": ["0.5", "float"], "height": ["2.0", "float"]},
	# 2D's, Godot's defaults: CircleShape2D, RectangleShape2D, CapsuleShape2D
	"Circle": {"radius": ["10.0", "float"]}, "Rectangle": {"size": ["float2(20.0, 20.0)", "Vector2"]},
	"Capsule2D": {"radius": ["10.0", "float"], "height": ["30.0", "float"]}}
# A PhysicsShapeQueryParameters3D local: {shape, at, rot, motion, mask, exclude, areas, kept (a value's local, where a block
# in this one sets it), either (what is asked by some of the lines before, and where), at_line (where each is asked)}
var _shape_queries := {}
var _asked_at := {}


# Whether `name.<attr>` is set anywhere in these statements (or what's under them)
static func _sets_attr(node, name: String, attr: String) -> bool:
	return _set_attr_in(node, name, attr) != null


# ...by a line in a block inside these
static func _sets_inside(stmts: Array, name: String, attr: String) -> bool:
	return stmts.any(func(s: Dictionary) -> bool: return s.k != "assign" and _sets_attr(s, name, attr))


# The place set, or null
static func _set_attr_in(node, name: String, attr: String) -> Variant:
	if node is Array:
		for n in node:
			var there = _set_attr_in(n, name, attr)
			if there != null:
				return there
	elif node is Dictionary:
		var t = node.get("target")
		if node.get("k", "") == "assign" and t is Dictionary and t.get("k", "") == "attr" and t.name == attr \
				and t.obj.get("k", "") == "name" and t.obj.id == name:
			return t
		for v in node.values():
			if v is Array or v is Dictionary:
				var there = _set_attr_in(v, name, attr)
				if there != null:
					return there
	return null


# `SphereShape3D.new()`, `BoxShape3D.new()`, `CapsuleShape3D.new()`: the kind, or ""
static func _shape_kind(e) -> String:
	if not (e is Dictionary and e.get("k", "") == "call" and e.callee.k == "attr" and e.callee.name == "new" and e.callee.obj.k == "name"):
		return ""
	return {"SphereShape3D": "Sphere", "BoxShape3D": "Box", "CapsuleShape3D": "Capsule", "CircleShape2D": "Circle",
		"RectangleShape2D": "Rectangle", "CapsuleShape2D": "Capsule2D"}.get(e.callee.obj.id, "")


# `r.collider`, `r["collider"]`: what a shape overlapped
func _shape_hit_field(e: Dictionary, hit: String, name: String, target: bool) -> Array:
	if name != "collider" or target:
		err(e, "PGD0089", "A shape query result's `%s` isn't supported. Use `collider`." % name)
		return ["", ""]
	return [hit, "Entity"]


# A shape's components as Box3D has them (Box2D's for a 2D one), of a shape local or one made in place
func _shape_value(kind: String, local: String) -> String:
	var v := {}
	for field in SHAPE_FIELDS[kind]:
		v[field] = ("%s_%s" % [local, field]) if local != "" else SHAPE_FIELDS[kind][field][0]
	match kind:
		"Circle":
			return "Box2D.Circle { radius = %s }" % v.radius
		"Rectangle":
			return "Box2D.Box { size = %s }" % v.size
		"Capsule2D":
			# Godot's capsule stands along its y, its height end to end: Box2D's is its two centers and its radius
			var half := "Math.Max(%s * 0.5 - %s, 0.0)" % [v.height, v.radius]
			return "Box2D.Capsule { a = float2(0.0, -%s), b = float2(0.0, %s), radius = %s }" % [half, half, v.radius]
	var f := PackedStringArray()
	for field in v:
		f.append("%s = %s" % [field, v[field]])
	return "Box3D.%s { %s }" % [kind, ", ".join(f)]


# A shape kind's class name, as the developer wrote it
static func _shape_class(kind: String) -> String:
	return {"Sphere": "SphereShape3D", "Box": "BoxShape3D", "Capsule": "CapsuleShape3D", "Circle": "CircleShape2D",
		"Rectangle": "RectangleShape2D", "Capsule2D": "CapsuleShape2D"}[kind]


func _shape_var(s: Dictionary, pad: String, out: Array, rest: Array) -> bool:
	var v = s.value
	if v == null:
		return false
	var kind := _shape_kind(v)
	if kind != "":
		locals[s.name] = "Shape:" + kind
		for field in SHAPE_FIELDS[kind]:
			var d: Array = SHAPE_FIELDS[kind][field]
			out.append({"text": "%s%s%s %s_%s = %s;" % [pad, "mut " if _sets_attr(rest, s.name, field) else "", TYPES[d[1]], s.name, field, d[0]], "line": s.line})
		return true
	if v.k == "call" and v.callee.k == "attr" and v.callee.name == "new" and v.callee.obj.k == "name" and v.callee.obj.id == _shape_params():
		locals[s.name] = "ShapeQuery"
		_shape_queries[s.name] = {"shape": "", "at": "float2(0.0, 0.0)" if lower.flat else "float3(0.0, 0.0, 0.0)",
			"rot": "0.0" if lower.flat else "quaternion.identity", "motion": "", "mask": ALL_LAYERS, "exclude": false, "areas": false,
			"either": {}, "at_line": {}, "kept": {}}
		because(IN_THE_CAST)
		var nowhere: String = _shape_queries[s.name].at
		for setting: String in ["at", "rot", "motion"]:
			if _sets_inside(rest, s.name, "motion" if setting == "motion" else "transform"):
				var q_new: Dictionary = _shape_queries[s.name]
				var kept := _named_once("%s__%s" % [s.name, setting])
				var first: String = q_new[setting] if q_new[setting] != "" else nowhere
				out.append({"text": "%smut %s %s = %s;" % [pad, lower.purr_of_ctx(_kind_asked(setting)), kept, first], "line": s.line})
				q_new[setting] = kept
				q_new.kept[setting] = kept
				_reason = ""
		return true
	if not (v.k == "call" and v.callee.k == "attr" and v.callee.name in ["intersect_shape", "cast_motion"]):
		return false
	var space: Dictionary = v.callee.obj
	var rewound: bool = space.k == "name" and locals.get(space.id, "") == "RewindSpace"
	if not ((space.k == "attr" and space.name == "direct_space_state") or (space.k == "name" and locals.get(space.id, "") == "Space") or rewound):
		err(v, "PGD0089", "Query shapes through the world's space state: `%s().direct_space_state.%s(query)`." % [_world_fn(), v.callee.name])
		return true
	if v.args.is_empty() or v.args[0].k != "name" or not _shape_queries.has(v.args[0].id):
		err(v, "PGD0089", "`%s` needs a query from a local: `var query := %s.new()`. Set its shape and transform." % [v.callee.name, _shape_params()])
		return true
	var q: Dictionary = _shape_queries[v.args[0].id]
	if q.shape == "":
		err(v, "PGD0089", "Set the shape of `%s` in this function first, e.g. `%s.shape = %s.new()` (%s)." % [v.args[0].id, v.args[0].id,
			"CircleShape2D" if lower.flat else "SphereShape3D", "a rectangle, circle or capsule" if lower.flat else "a box, sphere or capsule"])
		return true
	if _changes_between(q, v, "PGD0089"):
		locals[s.name] = "ShapeHits" if v.callee.name == "intersect_shape" else "Motion"
		return true
	_done_only(v.args.slice(1), v.line)   # (`max_results`: every body is there)
	var receiver: String = space.id if rewound else "physics"
	if not rewound:
		needs.physics = true
		lower.physics = true
	var ignore := "default"
	if q.exclude and body_class:
		needs.xf = maxi(needs.xf, 1)
		ignore = "body"
	if v.callee.name == "intersect_shape":
		# Every body the shape overlaps or touches, this one passed by where it's excluded (max_results isn't
		# applied, every body is there)
		locals[s.name] = "ShapeHits"
		out.append({"text": "%s%s.Overlap(%s, %s, %s, out mut var %s, %s%s);" % [pad, receiver, q.shape, q.at, q.rot, s.name,
			"true" if q.areas else "false", PurrLowerLayers.ray(q.mask)], "line": s.line})
		if q.exclude:
			out.append({"text": "%s%s.Remove(%s);" % [pad, s.name, me()], "line": s.line})
		return true
	if q.motion == "":
		err(v, "PGD0089", "`cast_motion` needs a motion. Set `%s.motion` first." % v.args[0].id)
		return true
	# [safe, unsafe]: how far it moves before it meets something, 1 for all the way (one fraction for both)
	locals[s.name] = "Motion"
	out.append({"text": "%sbool %s_hit = %s.Cast(%s, %s, %s, %s + %s, out var %s_cast, %s, %s%s%s);" % [pad, s.name, receiver,
		q.shape, q.at, q.rot, q.at, q.motion, s.name, ignore, "true" if q.areas else "false", "" if lower.flat else ", true",
		PurrLowerLayers.ray(q.mask)], "line": s.line})
	out.append({"text": "%sfloat %s_fraction = %s_hit ? %s_cast.fraction : 1.0;" % [pad, s.name, s.name, s.name], "line": s.line})
	return true


# `ball.radius = 2.0` of a shape local; `query.shape = ball`, `.transform`, `.motion`, `.collision_mask`, `.exclude`,
# `.collide_with_areas` of a shape query
func _shape_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	if t.k != "attr" or t.obj.k != "name":
		return false
	var local: String = locals.get(t.obj.id, "")
	if local.begins_with("Shape:"):
		var kind := local.substr(6)
		if not SHAPE_FIELDS[kind].has(t.name):
			err(t, "PGD0089", "A simulated %s only has %s. `%s` isn't supported." % [_shape_class(kind), ", ".join(SHAPE_FIELDS[kind].keys()), t.name])
			return true
		var v := expr(s.value)
		if v[0] != "":
			out.append({"text": "%s%s_%s %s %s;" % [pad, t.obj.id, t.name, s.op, v[0]], "line": s.line})
		return true
	if not _shape_queries.has(t.obj.id):
		return false
	var q: Dictionary = _shape_queries[t.obj.id]
	_asked_at = t
	match t.name:
		"shape":
			var kind := _shape_kind(s.value)
			if kind != "":
				_asked(q, "shape", _shape_value(kind, ""))
			elif s.value.k == "name" and str(locals.get(s.value.id, "")).begins_with("Shape:"):
				_asked(q, "shape", _shape_value(locals[s.value.id].substr(6), s.value.id))
			else:
				err(s.value, "PGD0089", "Create the query's RectangleShape2D, CircleShape2D or CapsuleShape2D in this function: `var ball := CircleShape2D.new()`." if lower.flat else \
					"Create the query's BoxShape3D, SphereShape3D or CapsuleShape3D in this function: `var ball := SphereShape3D.new()`.")
			if q.shape != "" and q.shape.begins_with("Box2D.") != lower.flat:
				err(s.value, "PGD0089", "A %s game can't query a %s shape. Use %s." % ["2D" if lower.flat else "3D", "3D" if lower.flat else "2D",
					"RectangleShape2D, CircleShape2D or CapsuleShape2D" if lower.flat else "BoxShape3D, SphereShape3D or CapsuleShape3D"])
		"transform":
			var parts := _transform_parts(s.value, "Place the shape query with")
			if parts[0] != "" and parts[1] != "":
				_asked_value(q, t.obj.id, "at", parts[0], s, pad, out)
				_asked_value(q, t.obj.id, "rot", parts[1], s, pad, out)
		"motion":
			var m := expr(s.value)
			if m[1] != _vec():
				err(s.value, "PGD0089", "A shape query's motion must be a %s." % _vec())
			else:
				_asked_value(q, t.obj.id, "motion", m[0], s, pad, out)
		"collision_mask":
			var m := _mask(s.value)
			if m >= 0:
				_asked(q, "mask", m)
		"exclude":
			var r := _exclude(s.value)
			if r >= 0:
				_asked(q, "exclude", r == 1)
		"collide_with_areas":
			if s.value.k == "bool":
				_asked(q, "areas", s.value.value)
			else:
				err(s.value, "PGD0089", "Set `collide_with_areas` to `true` or `false` directly.")
		"collide_with_bodies":
			because(ALWAYS_SO)
			if not (s.value.k == "bool" and s.value.value):
				err(s.value, "PGD0089", "A simulated shape query always hits bodies. Remove the `collide_with_bodies` line.")
		_:
			err(t, "PGD0089", "A shape query's `%s` isn't supported. Use `shape`, `transform`, `motion`, `collision_mask`, `exclude = [self]` or `collide_with_areas`." % t.name)
	return true


# ---------------------------------------------------------------------------
# A body's collision layer and mask, set from code: Godot's values kept in Godot.Layers, its CollisionFilter set from
# them by packages/godot's rule, and what a character's own casts meet its mask
#
#     collision_layer = 4                   layers.layer = 4; Godot.SetFilter(filter, layers.layer, layers.mask, false);
#     set_collision_mask_value(3, false)    layers.mask = layers.mask & ~0x4; Godot.SetFilter(...); character.meets = layers.mask;
#     if get_collision_layer_value(2):      if ((layers.layer & 0x2) != 0)

const LAYER_FIELDS := {"collision_layer": "layer", "collision_mask": "mask"}


func _is_layer_name(e: Dictionary) -> String:
	if not body_class:
		return ""
	var id := ""
	if e.k == "name" and not locals.has(e.id):
		id = e.id
	elif e.k == "attr" and e.obj.k == "name" and e.obj.id == "self":
		id = e.name
	if not LAYER_FIELDS.has(id) or info.fields.has(id) or lower.declaring(info.get("name", ""), "fields", id) != "":
		return ""
	return LAYER_FIELDS[id]


# A body's collision layer or mask another node is asked for, `other.collision_layer`: Godot.Layers' field, "" for any other
func _other_layer(type: String, name: String) -> String:
	if not LAYER_FIELDS.has(name) or not type.begins_with("Entity:") or not lower._classes.has(type.substr(7)) \
			or PurrLower.BASES.get(lower._classes[type.substr(7)].base, "") == "" or lower.declaring(type.substr(7), "fields", name) != "":
		return ""
	return LAYER_FIELDS[name]


# `other.collision_layer = 4`, `other.set_collision_mask_value(3, false)`: set through the World (packages/godot/filters.purr)
func _other_layer_set(at: Dictionary, entity: String, field: String, op: String, value: int, pad: String, out: Array) -> void:
	needs.world = 2
	lower._helpers_used["Layers"] = true
	lower.layers_of_others = true
	var v := "0x%xL" % value
	var was := "world.Get<Godot.Layers>(%s).%s" % [entity, field]
	out.append({"text": "%sGodot.%s(world, %s, %s);" % [pad, "SetLayer" if field == "layer" else "SetMask", entity,
		{"set": v, "on": "%s | %s" % [was, v], "off": "%s & ~%s" % [was, v]}[op]], "line": at.line})


func _layers_read(write: bool) -> void:
	needs.layers = maxi(needs.layers, 2 if write else 1)
	lower._helpers_used["Layers"] = true


func _layer_set(e: Dictionary, field: String, op: String, value: int, pad: String, out: Array) -> void:
	_layers_read(true)
	var area: bool = info.base in ["SimulatedArea3D", "SimulatedArea2D"]
	var v := "0x%x" % value
	var text: String = {"set": v, "on": "layers.%s | %s" % [field, v], "off": "layers.%s & ~%s" % [field, v]}[op]
	out.append({"text": "%slayers.%s = %s;" % [pad, field, text], "line": e.line})
	out.append({"text": "%sGodot.SetFilter(filter, layers.layer, %s, %s);" % [pad,
		"Godot.Hears(layers)" if area else "layers.mask" if lower.BASES.get(info.base, "") in ["Dynamic", ""] else "0", "true" if area else "false"], "line": e.line})
	if field == "mask" and info.base in ["SimulatedCharacterBody2D", "SimulatedCharacterBody3D"]:
		if lower.flat:
			needs.character = 2
		else:
			needs.character3d = 2
		out.append({"text": "%scharacter.meets = layers.mask;" % pad, "line": e.line})


# `collision_layer = 4`, `collision_mask |= 0b10`: a number written there
func _layer_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var field := _is_layer_name(s.target)
	if field == "":
		return false
	var v := _layer_given(s, field)
	if v >= 0:
		_layer_set(s, field, "set" if s.op == "=" else "on", v, pad, out)
	return true


# The number a line gives a body's layer or mask, below 0 where it's said to be none it can take
func _layer_given(s: Dictionary, field: String) -> int:
	var v := _const_int(s.value)
	if v < 0 or not s.op in ["=", "|="]:
		err(s, "PGD0090", "Set `collision_%s` with a literal or call `set_collision_%s_value(3, true)`." % [field, field])
		return -1
	return v


# `set_collision_layer_value(n, on)`, `set_collision_mask_value(n, on)`, on this body
func _layer_call(s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call":
		return false
	var c: Dictionary = e.callee
	var name := PurrLowerOrder.own_name(c)
	var other := []
	if name == "" and c.k == "attr" and c.name in ["set_collision_layer_value", "set_collision_mask_value"]:
		other = expr(c.obj)
		if other[0] == "":
			return true
		if _other_layer(other[1], c.name.trim_prefix("set_").trim_suffix("_value")) == "":
			return false
		name = c.name
	if not name in ["set_collision_layer_value", "set_collision_mask_value"] or other.is_empty() and not body_class:
		return false
	var field := "layer" if name == "set_collision_layer_value" else "mask"
	var n := _const_int(e.args[0]) if e.args.size() == 2 else -1
	if n < 1 or n > 32 or e.args[1].k != "bool":
		err(e, "PGD0090", "`%s` needs a constant layer number and `true` or `false`, e.g. `%s(3, true)`." % [name, name])
		return true
	if not other.is_empty() and not _is_me(other[0]):
		_other_layer_set(e, other[0], field, "on" if e.args[1].value else "off", 1 << (n - 1), pad, out)
	else:
		_layer_set(e, field, "on" if e.args[1].value else "off", 1 << (n - 1), pad, out)
	return true


# `match x:` as an if/else chain on x, worked out once: the first branch whose value equals it (or whose `when` holds)
# runs, `_` is the rest. As in GDScript, no branch falls through to the next
func _match(s: Dictionary, pad: String, depth: int, out: Array) -> void:
	if s.subject.k == "array":
		_match_list(s, pad, depth, out)
		return
	var subject := expr(s.subject)
	if subject[0] == "":
		return
	var value: String = subject[0]
	# (a field too, where what a `when` calls may change it)
	var late := _late(s.subject)
	var changes: int = 0 if late == "" else lower.order.changed_by(s.branches.map(func(b: Dictionary): return b.guard), fname).get(late, 0)
	if s.subject.k != "name" or changes != 0 and not (PurrLower.by_reference(subject[1]) and changes & PurrLowerOrder.EDITED != 0):
		var t: String = subject[1]
		if t == "" or (t not in ["PlayerID", "PackedScene"] and not TYPES.has(t) and not t.begins_with("Entity") and not t.begins_with("Enum:") and not t.begins_with("Array[")):
			err(s.subject, "PGD0041", "`match` can't use this %s. Use an int, float, bool, vector, enum or node." % (t if t != "" else "value of unknown type"))
			return
		value = "matched_%d" % s.line
		out.append({"text": "%s%s %s = %s;" % [pad, lower.purr_of_ctx(t), value, subject[0]], "line": s.line})
	_matched[value] = [nobody_key(s.subject), _place_text(s.subject)]
	_match_branches(s, func(p: Dictionary, binds: Dictionary): return _pattern_test(p, value, subject[1], binds), pad, depth, out)


# `match [a, b]:`: the parts of the list written there, each worked out once
func _match_list(s: Dictionary, pad: String, depth: int, out: Array) -> void:
	var parts := []
	var given := _in_turn(s.subject.items)
	for i in s.subject.items.size():
		var r: Array = given[i]
		if r[0] == "":
			return
		if s.subject.items[i].k != "num":
			var purr := lower.purr_of_ctx(r[1])
			if purr == "":
				err(s.subject.items[i], "PGD0041", "`match` can't use this %s. Use an int, float, bool, vector, enum or node." % r[1])
				return
			out.append({"text": "%s%s matched_%d_%d = %s;" % [pad, purr, s.line, i, r[0]], "line": s.line})
			r = ["matched_%d_%d" % [s.line, i], r[1]]
		_matched[r[0]] = [nobody_key(s.subject.items[i]), _place_text(s.subject.items[i])]
		parts.append(r)
	_match_branches(s, func(p: Dictionary, binds: Dictionary): return _parts_test(p, parts, binds), pad, depth, out)


# Each branch of a `match`: `test` gives a pattern's tests, none where it takes any value and null where it was refused,
# and puts what it names in `binds`
func _match_branches(s: Dictionary, test: Callable, pad: String, depth: int, out: Array) -> void:
	var first := true
	var nest := 0
	var all_taken := false
	for b in s.branches:
		if all_taken:   # by a `_` with no `when` above, as in GDScript
			_never_run(b.body, "a `_` above it takes every value")
			effects.let_be([b.patterns, b.guard])
			continue
		var tests := []
		var rest := false
		var binds := {}   # name -> [what it is, its type]
		for p in b.patterns:
			var asked = test.call(p, binds)
			if asked == null:
				return
			if asked.is_empty():
				rest = true
			elif b.patterns.size() > 1 and asked.size() > 1:
				tests.append("(%s)" % " && ".join(asked))
			else:
				tests.append(" && ".join(asked))
		var had := {}
		for n in binds:
			had[n] = [locals.get(n), renamed.get(n)]
			locals[n] = binds[n][1]
			renamed[n] = binds[n][0]
		var from := _ahead.size()
		var cond := ""
		if not rest:
			cond = " || ".join(tests) if tests.size() > 0 else "false"
			if tests.size() > 1 and b.guard != null:
				cond = "(" + cond + ")"
		if b.guard != null:
			var guards := _ahead.size()
			var g := _yes(b.guard, true)
			if cond == "":
				cond = g[0]
			elif _ahead.size() > guards and g[0] != "":
				cond = _only_where(cond, "&&", g[0], guards, b.guard, "takes")
			else:
				cond = "%s && %s" % [cond, _under(g[0], _HOLDS["&&"])]
		# What a pattern names is a local of its branch: its value as the branch began
		var names := []
		for n in binds:
			renamed.erase(n)
			if PurrLower._uses_change_value(b.body, n):
				names.append({"text": "%s %s = %s;" % [lower.purr_of_ctx(binds[n][1]), n, binds[n][0]], "line": b.line})
		if first and _ahead.size() > from:   # after what the match asks of, which its own lines hold
			for l in _ahead.slice(from):
				out.append({"text": pad + l.text, "line": l.line})
			_ahead.resize(from)
		var at := pad + "    ".repeat(nest)
		if cond == "" and first and names.is_empty():
			out.append_array(block(b.body, depth))   # `_` first: every value runs it
			_unbind(had)
			because("its first branch takes every value, whose lines are written as they are")
			all_taken = true
			continue
		if cond == "" and not first:
			out.append({"text": at + "else", "line": b.line})
		elif cond != "":
			nest = _chain_test(first, cond, from, pad, nest, b.line, out)
			at = pad + "    ".repeat(nest)
		out.append({"text": at + "{", "line": b.line})
		for l in names:
			out.append({"text": at + "    " + l.text, "line": l.line})
		out.append_array(block(b.body, depth + nest + 1))
		out.append({"text": at + "}", "line": b.line})
		_unbind(had)
		first = false
		all_taken = cond == ""
	_close_chain(pad, nest, s.line, out)


func _unbind(had: Dictionary) -> void:
	for n in had:
		if had[n][0] == null:
			locals.erase(n)
		else:
			locals[n] = had[n][0]
		if had[n][1] == null:
			renamed.erase(n)
		else:
			renamed[n] = had[n][1]


# The tests of one pattern on `value`: none for `_` and `var n`, null where it was refused
func _pattern_test(p: Dictionary, value: String, type: String, binds: Dictionary):
	if p.k == "name" and p.id == "_":
		return []
	if p.k == "bind":
		lower.check_name(p)
		binds[p.name] = [value, type]
		_nobody_as[p.name] = _matched.get(value, [""])[0]
		return []
	if p.k == "array_pattern":
		if not type.begins_with("Array["):
			err(p, "PGD0041", "This pattern is an array, and the match is on one value. Write the value (`3:`), or match several at once: `match [a, b]:`.")
			return null
		var elem: String = PurrLower.parse_generic(type)[1]
		var tests := ["%s.count %s %d" % [value, ">=" if p.more else "==", p.items.size()]]
		for i in p.items.size():
			var of: Array = _matched.get(value, ["", ""])
			_matched["%s[%d]" % [value, i]] = [of[0] + "[]" if of[0] != "" else "", of[1]]
			var part = _pattern_test(p.items[i], "%s[%d]" % [value, i], elem, binds)
			if part == null:
				return null
			tests.append_array(part)
		return tests
	if type.begins_with("Array["):
		err(p, "PGD0041", "The match is on an array, so match its parts: `[1, var next]:`, or `[1, ..]:` for any that begins so.")
		return null
	var r := expr(p)
	if r[0] == "":
		return null
	if type == "PackedScene" and r[1] == "Null":
		return ["%s == %s" % [value, _kept_as(r, type)]]
	if type == "PlayerID" and r[1] == "int":
		note_nobody(_matched.get(value, [""])[0], _matched.get(value, ["", ""])[1], p)
		return ["%s == %s" % [value, _as_player_id(r)]]
	if type == "int" and r[1] == "PlayerID":
		return ["%s == %s" % [_as_player_id([value, "int"]), r[0]]]
	if type.begins_with("Entity") and r[1] == "Null":
		return ["!" + _exists(value, type)]
	if type.begins_with("Enum:") and r[1] == "int":
		return ["%s == %s(%s)" % [value, lower.purr_of_ctx(type), r[0]]]
	if type == "int" and r[1].begins_with("Enum:"):
		return ["%s(%s) == %s" % [lower.purr_of_ctx(r[1]), value, r[0]]]
	if PurrLowerLists._apart(type, r[1]):   # `match` tells an int from a float, which `==` doesn't
		err(p, "PGD0041", "The match is on %s and this pattern is %s, so Godot never takes it. Write one of the same type%s." % [
			PurrLowerLists._a(type), PurrLowerLists._a(r[1]), ": `%s.0`" % r[0] if type == "float" and r[0].is_valid_int() else ""])
		return null
	return ["%s == %s" % [value, r[0]]]


# The tests of one pattern on the parts of `match [a, b]:`
func _parts_test(p: Dictionary, parts: Array, binds: Dictionary):
	if p.k == "name" and p.id == "_":
		return []
	if p.k != "array_pattern":
		err(p, "PGD0041", "The match is on %d values, so match each: `[%s]:`." % [parts.size(), ", ".join(parts.map(func(_p): return "_"))])
		return null
	if p.items.size() > parts.size() or (p.items.size() < parts.size() and not p.more):
		err(p, "PGD0041", "The match is on %d values and this pattern has %d, so it never matches. Write `_` for one that can be anything." % [parts.size(), p.items.size()])
		return null
	var tests := []
	for i in p.items.size():
		var part = _pattern_test(p.items[i], parts[i][0], parts[i][1], binds)
		if part == null:
			return null
		tests.append_array(part)
	return tests


# Typed container local declarations: `var hits: Array[int] = []`, `var score: Dictionary[int, int] = {1: 2}`
func _container_var(s: Dictionary, pad: String, out: Array, lkey := "") -> bool:
	var type: String = s.type
	var promoted: String = lower._player_types.get(lkey, "") if lkey != "" else ""
	var is_promoted_container: bool = promoted.begins_with("Array[") or promoted.begins_with("Dictionary[")
	if not is_promoted_container and (type == "" or (not type.begins_with("Array[") and not type.begins_with("Dictionary["))):
		return false
	var ct: String = promoted if is_promoted_container else lower._ctx_type(type, _ctx_cls())
	var purr := lower.purr_of_ctx(ct)
	if ct == "" or purr == "":
		lower._type_error(s.line, s.col, "PGD0008", "`%s`" % s.name, type, "var %s: Array[int] = []" % s.name)
		return true
	var mut_kw := "mut " if assigned.has(s.name) or (s.value != null and s.value.k == "dictionary" and not s.value.pairs.is_empty()) else ""
	locals[s.name] = ct
	if lkey != "":
		local_keys[s.name] = lkey
	_nobody_as.erase(s.name)
	if s.value != null and PurrLower.has_player_type(ct):
		note_nobody(lkey, s.name, s.value)
	if s.value == null:
		out.append({"text": "%s%s%s %s = [];" % [pad, mut_kw, purr, s.name], "line": s.line})
		return true
	if s.value.k == "array":
		var g := PurrLower.parse_generic(ct)
		var elem_ctx: String = g[1] if g.size() == 2 else ""
		var items_r := []
		var next_elem := elem_ctx
		for r: Array in _in_turn(s.value.items):
			if r[0] == "":
				return true
			items_r.append(r)
			if PurrLower.has_player_type(r[1]):
				next_elem = PurrLower.merge_player_type(next_elem, r[1])
		if next_elem != elem_ctx and lkey != "" and not planning:
			var next_ct := "Array[%s]" % next_elem
			lower.note_player(lkey, ct, next_ct)
			ct = next_ct
			elem_ctx = next_elem
			purr = lower.purr_of_ctx(ct)
			locals[s.name] = ct
		var items := PackedStringArray()
		for r in items_r:
			items.append(_as_player_id(r) if elem_ctx == "PlayerID" and r[1] == "int" else _kept_as(r, elem_ctx))
		out.append({"text": "%s%s%s %s = [%s];" % [pad, mut_kw, purr, s.name, ", ".join(items)], "line": s.line})
		return true
	if s.value.k == "dictionary":
		var g := PurrLower.parse_generic(ct)
		var k_ctx: String = g[1] if g.size() == 3 else ""
		var v_ctx: String = g[2] if g.size() == 3 else ""
		var pairs_r := []
		var next_k := k_ctx
		var next_v := v_ctx
		for pair in _pairs_in_turn(s.value.pairs):
			var k: Array = pair[0]
			var v: Array = pair[1]
			if k[0] == "" or v[0] == "":
				return true
			pairs_r.append([k, v])
			if PurrLower.has_player_type(k[1]):
				next_k = PurrLower.merge_player_type(next_k, k[1])
			if PurrLower.has_player_type(v[1]):
				next_v = PurrLower.merge_player_type(next_v, v[1])
		if (next_k != k_ctx or next_v != v_ctx) and lkey != "" and not planning:
			var next_ct := "Dictionary[%s, %s]" % [next_k, next_v]
			lower.note_player(lkey, ct, next_ct)
			ct = next_ct
			k_ctx = next_k
			v_ctx = next_v
			purr = lower.purr_of_ctx(ct)
			locals[s.name] = ct
		out.append({"text": "%s%s%s %s = [];" % [pad, mut_kw, purr, s.name], "line": s.line})
		for pr in pairs_r:
			var kcode: String = _as_player_id(pr[0]) if k_ctx == "PlayerID" and pr[0][1] == "int" else _kept_as(pr[0], k_ctx)
			var vcode: String = _as_player_id(pr[1]) if v_ctx == "PlayerID" and pr[1][1] == "int" else _kept_as(pr[1], v_ctx)
			out.append({"text": "%s%s[%s] = %s;" % [pad, s.name, kcode, vcode], "line": s.line})
		return true
	var r := expr(s.value)
	if r[0] == "":
		return true
	if r[1].begins_with("Query:") and ct in ["Array[Entity:%s]" % r[1].substr(6), "Array[Entity]"]:
		# `var coins: Array[Coin] = Simulated.find_all(Coin)`: the match's coins as they are now, in a list of its own
		out.append({"text": "%smut %s %s = [];" % [pad, purr, s.name], "line": s.line})
		out.append({"text": "%sforeach (var %s__row in %s) %s.Add(%s__row.entity);" % [pad, s.name, r[0], s.name, s.name], "line": s.line})
		return true
	if r[1].begins_with("Query:"):
		err(s.value, "PGD0008", "`%s` is an `%s`, and `Simulated.find_all(%s)` finds %s nodes: `var %s: Array[%s] = Simulated.find_all(%s)`." % [s.name, type, r[1].substr(6), r[1].substr(6), s.name, r[1].substr(6), r[1].substr(6)])
		return true
	if PurrLower.has_player_type(r[1]) and PurrLower.merge_player_type(ct, r[1]) != ct:
		var next_ct := PurrLower.merge_player_type(ct, r[1])
		if lkey != "" and not planning:
			lower.note_player(lkey, ct, next_ct)
		ct = next_ct
		purr = lower.purr_of_ctx(ct)
		locals[s.name] = ct
	out.append({"text": "%s%s%s %s = %s;" % [pad, mut_kw, purr, s.name, _kept_as(r, ct)], "line": s.line})
	return true


# `Match.time_scale = v`: the match's scale, which purrc repairs (Time.SetScale)
func _match_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	if t.k != "attr" or t.obj.k != "name" or t.obj.id != "Match":
		return false
	if t.name != "time_scale":
		err(t, "PGD0100", "`Match.%s` is read-only. Only `Match.time_scale` can be set." % t.name)
		return true
	if s.op == "=":
		var lit := _const_float_lit(s.value)
		if lit.size() == 1:
			var val: float = lit[0]
			if val < 0.0:
				err(s.value, "PGD0100", "`Match.time_scale` can't be negative. Use 0 to pause and 1 for full speed.")
				return true
			if val > 1.0:
				err(s.value, "PGD0100", "`Match.time_scale` can't be above 1. Use 0 to pause and 1 for full speed.")
				return true
	var v := expr(s.value)
	if v[0] == "":
		return true
	needs.time_scale = 2
	var wanted: String = v[0]
	if s.op != "=":
		wanted = "timeScale.value %s (%s)" % [s.op.substr(0, s.op.length() - 1), v[0]]
	out.append({"text": "%sTime.SetScale(timeScale, %s, \"Match.time_scale\");" % [pad, wanted], "line": s.line})
	return true


static func _const_float_lit(e: Dictionary) -> Array:
	if e.k == "num":
		return [float(e.text)]
	if e.k == "unary" and e.op == "-" and e.e.k == "num":
		return [-float(e.e.text)]
	return []


# `await get_tree().physics_frame`: true when awaiting one match tick
func _is_physics_frame(e: Dictionary) -> bool:
	if e.k != "attr" or e.name != "physics_frame" or e.obj.k != "call":
		return false
	var c: Dictionary = e.obj
	return (c.callee.k == "name" and c.callee.id == "get_tree") or \
		(c.callee.k == "attr" and c.callee.name == "get_tree" and c.callee.obj.k == "name" and c.callee.obj.id == "self")


# `await get_tree().create_timer(t).timeout`: the wait it is, "" for anything else. The match's seconds, which its time
# scale slows, or the ticks' own with Godot's `ignore_time_scale`
func _timer(e: Dictionary) -> String:
	if e.k != "attr" or e.name != "timeout" or e.obj.k != "call":
		return ""
	var c: Dictionary = e.obj
	if c.callee.k != "attr" or c.callee.name != "create_timer" or c.args.is_empty():
		return ""
	var seconds: String = expr(c.args[0])[0]
	var ignoring: String = expr(c.args[3])[0] if c.args.size() > 3 else "false"
	if ignoring not in ["true", "false"]:
		err(c.args[3], "PGD0062", "Write `true` or `false` for the timer's `ignore_time_scale`: `get_tree().create_timer(1.0, true, false, true)` waits at normal speed whatever `Match.time_scale` is.")
	return "Wait.%s(%s)" % ["UnscaledSeconds" if ignoring == "true" else "Seconds", seconds] if seconds != "" else ""


static func _stmts_have_await(stmts: Array) -> bool:
	return _all_stmts(stmts).any(func(pair: Array) -> bool: return pair[0].k == "await")


# `await flee()`, `await self.flee()` or `await other.flee()`: a call of a function that awaits, or one a class under its
# own writes again so. "" for anything else
func _await_helper_call(e: Dictionary) -> String:
	if e.k != "call" or info.is_empty():
		return ""
	var callee: Dictionary = e.callee
	var name: String = callee.id if callee.k == "name" else callee.get("name", "")
	if callee.k != "name" and callee.k != "attr":
		return ""
	if callee.k == "attr" and not (callee.obj.k == "name" and callee.obj.id == "self"):
		if not _variants(_node_class_of(callee.obj), name).any(func(v: Array) -> bool: return _stmts_have_await(v[1].body)):
			return ""
		return "await " + _at_call if expr(e)[0] != "" else ""
	var run := lower.nearest_run(info.name, name)
	if run.is_empty() or not PurrLower._is_plain_helper(lower._classes[run[0]], run[1]) \
			or not _variants(info.name, name).any(func(v: Array) -> bool: return _stmts_have_await(v[1].body)):
		return ""
	called[name] = true
	var call: String = _helper_call(e, run[1], run[0])[0]
	return "await " + call if call != "" and _stmts_have_await(run[1].body) else call   # (This class's is over at once)


# ---------------------------------------------------------------------------
# Workers: a function this machine's code starts with `await Simulated.worker(fn, ...)`

## What `Simulated` has for workers, each this machine's code's: a start that is awaited, one that gives a handle, and
## a worker's priority
const WORKER_CALLS := ["worker", "start_worker", "worker_priority", "native"]


func _is_worker_start(e: Dictionary) -> bool:
	if e.k != "call" or e.callee.k != "attr" or not e.callee.name in WORKER_CALLS:
		return false
	return e.callee.obj.k == "name" and e.callee.obj.id == "Simulated" and not locals.has("Simulated")


# `Simulated.worker(fn, ...)`, `Simulated.start_worker(fn, ...)` or `Simulated.worker_priority(fn, ...)` written in
# simulated code: each machine finishes a worker when it can, so no tick can wait for one, and a worker's priority is
# this machine's as the worker is
func _worker_start(e: Dictionary) -> Array:
	var named := "it names"
	if not e.args.is_empty() and e.args[0].k == "name":
		named = "`%s`" % e.args[0].id
	elif not e.args.is_empty() and e.args[0].k == "attr" and e.args[0].obj.k == "name":
		named = "`%s.%s`" % [e.args[0].obj.id, e.args[0].name]
	var starter: String = e.callee.name
	if starter == "native":
		err(e, "PGD0110", "Call Simulated.native from host code. Move shared arithmetic into a plain helper.")
	elif starter == "worker_priority":
		if worker:
			err(e, "PGD0109", "`%s` is a worker, so it can't set the priority of the worker %s: a worker has only what it is passed. Set it in `_ready`, or in the code that starts the worker." % [fname, named])
		else:
			err(e, "PGD0110", "Simulated code can't set the priority of the worker %s: a worker and its priority are this machine's, and simulated code runs the same on every machine. Set it in `_ready`, or in this machine's code that starts the worker (`_process`, a local handler)." % named)
	elif worker:
		err(e, "PGD0109", "`%s` is a worker, so it can't start the worker %s: a worker runs to its end without waiting. Move what both need to a helper, and call that." % [fname, named])
	else:
		err(e, "PGD0110", "Simulated code can't start the worker %s, because every machine would finish it at a different time. %s it in this machine's code (`_process`, a local handler), and send a command with what it made if the match needs it." % [named, "Start" if starter == "start_worker" else "Await"])
	return ["", ""]


# The call that starts this worker, as the project writes it
func _worker_started() -> String:
	return "`%sSimulated.%s(%s, ...)`" % ["await " if worker_call == "worker" else "", worker_call, fname]


# A plain call of the function `f` that `cls` has: said, and true, where it is a worker, which is only awaited
func _worker_called(e: Dictionary, f: Dictionary, cls: String) -> bool:
	if not lower.is_worker(f, cls):
		return false
	if lower.worker_call(f, cls) == "native":
		err(e, "PGD0110", "Call %s with Simulated.native from host code. Move shared arithmetic into a plain helper." % f.name)
	elif worker:
		err(e, "PGD0109", "`%s` is a worker, so it can't call the worker `%s`: a worker is only awaited, by this machine's code. Move what both need to a helper, and call that from both." % [fname, f.name])
	else:
		err(e, "PGD0110", "Simulated code can't call `%s`: `Simulated.%s(%s, ...)` starts it, so it is a worker, which is only awaited by this machine's code. Move what both need to a helper, and call that from both." % [f.name, lower.worker_call(f, cls), f.name])
	return true


# A worker has only what it is passed. What the statement lowered last reached for beyond that, of its node or of the
# match, is said at that statement, once; `next` is what is about to be lowered ({} at the function's end).
func _worker_reach(next: Dictionary) -> void:
	var n := needs
	var reached := ""
	var fix := "Pass what it needs as a parameter: `Simulated.%s(%s, ..., value)`." % [worker_call, fname]
	if n.random:
		reached = "uses the match's random numbers"
		fix = "Pass a seed as a parameter, and work its numbers out from that."
	elif n.comp > 0 or not n.parents.is_empty():
		reached = "reads or writes its script's fields"
	elif not n.statics.is_empty():
		reached = "reads or writes a `static var` of the match"
	elif n.devices or n.actions:
		reached = "reads Input"
	elif n.time or n.time_scale > 0 or n.view_time:
		reached = "reads the match's clock"
	elif n.xf > 0 or n.character > 0 or n.character3d > 0 or n.vehicle > 0 or n.layers > 0 or n.animator > 0 or n.agent > 0 or n.me:
		reached = "reaches its node"
	elif n.world > 0 or n.physics or not n.queries.is_empty() or n.chunks_streaming > 0:
		reached = "reaches the match"
	if reached != "":
		if not _worker_at.is_empty() and not _worker_said:
			if worker_call == "native":
				err(_worker_at, "PGD0109", "Native function `%s` %s. Pass its inputs as arguments and keep host calls outside the function." % [fname, reached])
			else:
				err(_worker_at, "PGD0109", "`%s` is a worker, so it has only what it is passed, and this line %s. %s" % [fname, reached, fix])
		needs = _Needs.new()
		needs.local_sites = n.local_sites
	_worker_said = false
	_worker_at = next


# ---------------------------------------------------------------------------
# A scene instantiated: `var b := scene.instantiate() as Bullet`, its fields set, then add_child(b): one Spawn

func _spawn_start(s: Dictionary, cls: String, scene: String, rest: Array, pad: String, out: Array) -> void:
	if not lower._classes.has(cls):
		err(s, "PGD0064", "Type the scene root, e.g. `%s`." % ("add_child(scene.instantiate() as Enemy)" if s.has("unnamed") else "var %s := scene.instantiate() as Enemy" % s.name))
		locals[s.name] = "Failed"
		return
	if _emitting() and not lower._spawned.has(cls):
		lower._spawned[cls] = {"file": lower._file, "line": s.line, "col": s.col}
	# A 2D node is put at a Vector2 and turned by its rotation, a float
	var flat := PurrLower.put_flat(lower._classes[cls].base)
	var sp := {"cls": cls, "scene": scene, "position": "%s__position" % s.name, "rotation": "%s__rotation" % s.name,
		"owner": "", "fields": false,
		"viewer": "", "needs_ent": false, "ent": "%s__ent" % s.name, "parent": "", "goes": "",
		"line": s.line, "col": s.col, "done": false, "made": false, "flat": flat, "spawns": [], "outer": false, "asked": [], "gives": false}
	PurrLowerMade.once(self, sp, rest, s.name)
	PurrLowerMade.plan(self, sp, rest, s.name)
	# What the lines after it set, before the node is added, in a branch or a loop too
	# Both APIs write the same group. Capture the last executed value before add_child,
	# and keep the returned entity for calls after it, even in a system without a parent.
	var stmts := _all_stmts(rest).map(func(pair: Array) -> Dictionary: return pair[0])
	var sets_position := false
	var sets_rotation := false
	var sets_angles := false
	for i in stmts.size():
		var r: Dictionary = stmts[i]
		if r.k == "expr" and r.e.k == "call" and not r.e.args.is_empty() \
				and r.e.args[0].k == "name" and r.e.args[0].id == s.name:
			var callee: Dictionary = r.e.callee
			if callee.k == "attr" and callee.obj.k == "name" and r.e.args.size() == 2 \
					and ((callee.obj.id == "Visibility" and callee.name == "set_group") \
					or (callee.obj.id == "Chunks" and callee.name == "attach")):
				sp.needs_ent = true
				if PurrLowerMade.with_spawn(sp, stmts, i):
					sp.group_var = "%s__group" % s.name
		var place := PurrLowerMade.first_of(r.target, s.name) if r.k == "assign" else {}
		if not place.is_empty():
			match place.name:
				"position", "global_position": sets_position = true
				"quaternion" when not flat: sets_rotation = true
				"rotation", "global_rotation" when flat: sets_rotation = true
				"rotation", "rotation_degrees" when not flat:
					sets_rotation = true
					sets_angles = lower.made_angles(cls)
				"process_mode":
					sp.mode = "%s__mode" % s.name
					sp.needs_ent = true
				_:
					sp.fields = true
					sp.gives = sp.gives or PurrLowerMade.scenes_own(self, sp, place.name) and PurrLowerMade.with_spawn(sp, stmts, i)
		elif r.k == "expr" and r.e.k == "call" and r.e.callee.k == "attr" and r.e.callee.obj.k == "name" \
				and r.e.callee.obj.id == s.name and r.e.callee.name == "give_ownership":
			if PurrLowerMade.with_spawn(sp, stmts, i):
				sp.owner = "%s__owner" % s.name
		elif r.k == "expr" and PurrLower._assigned([r]).has(s.name):   # `b.items.append(3)`
			sp.fields = true
		elif r.k == "expr" and r.e.k == "call" and r.e.callee.k == "attr" and r.e.callee.obj.k == "name" \
				and r.e.callee.obj.id == "Chunks" and r.e.callee.name == "set_viewer" and r.e.args.size() >= 2 \
				and r.e.args[0].k == "name" and r.e.args[0].id == s.name:
			sp.needs_ent = true
			if PurrLowerMade.with_spawn(sp, stmts, i):
				sp.viewer = "%s__viewer" % s.name
	_spawns[s.name] = sp
	locals[s.name] = "Spawn:" + cls
	renamed.erase(s.name)
	# Which scene it is, is asked twice, here and as it's spawned
	if not scene.is_valid_int() and (_runs_code(s.value) or PurrLowerMade.changes(self, rest, s.value)):
		sp.scene = "%s__scene" % s.name
		out.append({"text": "%svar %s = %s;" % [pad, sp.scene, scene], "line": s.line})
	# Read both defaults alongside the fields in the same scene lookup. A branch may leave either untouched.
	var pos_out := "out mut var " if sets_position else "out var "
	var rot_out := "out mut var " if sets_rotation else "out var "
	out.append({"text": "%s%s%s %s = GodotScenes.%s(%s, %s, %s);" % [pad, "mut " if sp.fields else "", cls,
		s.name, cls, sp.scene, pos_out + sp.position, rot_out + sp.rotation], "line": s.line})
	if sets_angles:
		sp.angles = "%s__angles" % s.name
		out.append({"text": "%smut Godot.KeptAngles %s = default;" % [pad, sp.angles], "line": s.line})
	if sp.gives:   # which of the fields the scene has a node of its own in were set, to nothing too
		out.append({"text": "%smut int %s__given = 0;" % [pad, s.name], "line": s.line})
	if sp.outer:   # one of the blocks after it spawns it, and a line past that uses it
		out.append({"text": "%smut Entity<%s> %s = default;" % [pad, cls, sp.ent], "line": s.line})
	if sp.owner != "":   # set where the lines give it, in a branch or a loop too: owned as they run
		out.append({"text": "%smut PlayerID %s = default;" % [pad, sp.owner], "line": s.line})
		out.append({"text": "%smut bool %s__owned = false;" % [pad, s.name], "line": s.line})
	if sp.get("mode", "") != "":
		out.append({"text": "%smut int %s = -1;" % [pad, sp.mode], "line": s.line})
	if sp.get("group_var", "") != "":
		out.append({"text": "%smut VisibilityGroup %s = default;" % [pad, sp.group_var], "line": s.line})
		out.append({"text": "%smut bool %sed = false;" % [pad, sp.group_var], "line": s.line})
	if sp.viewer != "":
		out.append({"text": "%smut Chunks.Viewer %s = default;" % [pad, sp.viewer], "line": s.line})
		out.append({"text": "%smut bool %sed = false;" % [pad, sp.viewer], "line": s.line})


# The node a spawned node of class `cls` is added under, `add_child(x)`, `other.add_child(x)` or `add_sibling(x)`: [an
# entity with a Transform, as the match names it, or "" for the world (a physics body is in the world, under nothing), what
# the script calls it on, the line that says which scene it's in, "%s" for the node, where it isn't this node's]. The Godot
# node is where the script added it, as spawning.md says.
func _added_under(e: Dictionary, how: String, cls: String) -> Array:
	var to: String = PurrLowerMade.tree_of(e.callee.obj) if e.callee.k == "attr" else ""
	if to != "" and not (to == "owner" and (locals.has("owner") and e.callee.obj.get("id", "") == "owner" or PurrLowerAgent.is_owner(self, PurrLowerMade.uncast(e.callee.obj)))):
		return _added_in_tree(e, how, cls, to)
	return _added_to(e, how, cls) + [""]


# ...where it's added to one of the tree's own nodes: `get_tree().root`, which no scene change frees, the scene the match has,
# or the `owner` of a node, the root of the scene that was placed in
func _added_in_tree(e: Dictionary, how: String, cls: String, to: String) -> Array:
	var beside := how == "add_sibling"
	if beside and to == "root":
		err(e, "PGD0061", "Nothing can be beside `%s`. Use `%s.add_child(%s)`." % [PurrLowerMade.text(e.callee.obj), PurrLowerMade.text(e.callee.obj), PurrLowerMade.text(e.args[0])])
		return ["", "", ""]
	if to == "owner":
		var of: Dictionary = PurrLowerMade.owned_by(e.callee.obj)
		var its: Array = [me(), "Entity:" + info.get("name", "")] if of.is_empty() else expr(of)
		var body: bool = PurrLower.BASES.get(lower._classes[cls].base, "") != ""
		if its[0] == "" or body and not (beside and lower.levels_change):
			return ["", its[0], ""]
		if not its[1].begins_with("Entity"):
			err(of, "PGD0061", "`%s` isn't a node of the match, so it has no `owner` here." % PurrLowerMade.text(of))
			return ["", "", ""]
		lower.asks_owner = true
		needs.world = maxi(needs.world, 1)
		var asked: String = its[0] + (", true" if lower._classes.get(its[1].trim_prefix("Entity:"), {}).get("base", "") == "SimulatedComponent" else "")
		var above := "" if body else "Godot.%s(world, %s)" % ["AboveOwner" if beside else "OwnerOf", asked]
		if not beside:
			return [above, its[0], ""]
		if not body:
			PurrLowerPlain.beside(lower, cls, "")
		if lower.levels_change:   # (the owner may be the scene's own root)
			lower.keeps_beside_owner = true
		return [above, its[0], "Godot.KeepBesideOwner(world, %%s, %s);" % asked.replace("%", "%%") if lower.levels_change else ""]
	if not lower.levels_change:   # (one scene all through)
		return ["", "", ""]
	if to == "root" or beside:
		return ["", "", "Godot.KeepMade(%s);"]
	if not lower.keeps_any:
		return ["", "", ""]
	lower.levels_joined = true
	needs.statics[PurrLower.SCENES] = maxi(needs.statics.get(PurrLower.SCENES, 0), 1)
	return ["", "", "Godot.Levels.Join(%s, sceneLoads);"]


func _added_to(e: Dictionary, how: String, cls: String) -> Array:
	var body: bool = PurrLower.BASES.get(lower._classes[cls].base, "") != ""
	if e.callee.k == "name" or (e.callee.k == "attr" and e.callee.obj.k == "name" and e.callee.obj.id == "self"):
		if body or info.is_empty() or not lower._classes.has(info.get("name", "")) or not info.get("base", "") in ["SimulatedIdentity", "SimulatedIdentity2D"]:
			return ["", ""]
		if how == "add_child":
			return [me(), me()]
		needs.world = maxi(needs.world, 1)
		PurrLowerPlain.beside(lower, cls, info.name)
		return ["world.Parent(%s)" % me(), me()]
	if e.callee.k != "attr" or body and not _runs_code(e.callee.obj):
		return ["", ""]
	var o := expr(e.callee.obj)
	if body or o[0] == "" or not o[1].begins_with("Entity") or _physics_body_of(e.callee.obj, o[1], false) != "":
		return ["", o[0]]
	if how == "add_child":
		if o[0].begins_with("world.Parent("):   # (`get_parent().add_child(x)`)
			var of: Dictionary = e.callee.obj.get("callee", {})
			PurrLowerPlain.beside(lower, cls, _quietly(of.obj)[1] if of.has("obj") else info.get("name", ""))
		return [o[0], o[0]]
	needs.world = maxi(needs.world, 1)
	PurrLowerPlain.beside(lower, cls, o[1])
	return ["world.Parent(%s)" % o[0], o[0]]


# The statements of `stmts` and of every block in them, each with whether it's in one: [[statement, nested], ...]
static func _all_stmts(stmts: Array, nested := false) -> Array:
	var all := []
	for st in stmts:
		all.append([st, nested])
		for block in blocks_in(st):
			all.append_array(_all_stmts(block, true))
	return all


## The blocks of statements that a statement has right in it
static func blocks_in(st: Dictionary) -> Array:
	match st.k:
		"if":
			return st.branches.map(func(b: Array) -> Array: return b[1]) + ([st.else_body] if st.else_body != null else [])
		"while", "for", "for_place":
			return [st.body]
		"match":
			return st.branches.map(func(b: Dictionary) -> Array: return b.get("body", []))
	return []


func _spawn_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	for of: String in _spawns:   # `b.position.x = 3.0`, `b.items[2] = 4`
		if t.k in ["attr", "index"] and not _spawns[of].made and not is_same(PurrLowerMade.first_of(t, of), t) and not PurrLowerMade.first_of(t, of).is_empty():
			var place := expr(t)
			var given := expr(s.value)
			if place[0] != "" and given[0] != "":
				out.append({"text": pad + _changed(place[0], place[1], s.op, given), "line": s.line})
			return true
	if t.k != "attr" or t.obj.k != "name" or not _spawns.has(t.obj.id) or _spawns[t.obj.id].made:
		return false
	var sp: Dictionary = _spawns[t.obj.id]
	if t.name == "process_mode":
		PurrLowerOff.made(self, s, sp, pad, out)
		return true
	var v := expr(s.value)
	var name: String = t.name
	var target := ""
	if name == "position" or name == "global_position":
		target = sp.position
		if name == "global_position" and sp.done and sp.parent != "":   # added, so it's a place in the world
			needs.world = maxi(needs.world, 1)
			lower._extra_helpers["PlaceUnder"] = "    float3 PlaceUnder(World world, Entity above, float3 at) // A place in the world, as a node under another has it\n    {\n        return world.Has<Transform>(above) ? Math.Transform(Math.Inverse(world.LocalToWorld(above)), at) : at;\n    }"
			v[0] = ("float3(%s, 0.0)" % v[0]) if sp.flat else v[0]
			v[0] = "Godot.PlaceUnder(world, %s, %s)" % [sp.parent, v[0]]
			v[0] = PurrLowerPlain.at_beside(lower, sp.parent, v[0])
			if sp.flat:
				v[0] += ".xy"
	elif (name == "quaternion" and not sp.flat) or (name in ["rotation", "global_rotation"] and sp.flat):
		target = sp.rotation
		if sp.flat:
			lower.angles.set_by(s, [sp.cls], false)
	elif name in ["rotation", "rotation_degrees"] and s.op == "=":
		target = sp.rotation
		lower.angles.set_by(s, [sp.cls], false)
		v[0] = ("Godot.Turned(%s, %%s)" % sp.angles if sp.has("angles") else "quaternion.Euler(%s)") % ("(%s) * 0.017453292519943295" % v[0] if name == "rotation_degrees" else v[0])
	elif lower._classes[sp.cls].fields.has(name):
		target = "%s.%s" % [t.obj.id, name]
		var f_ctx := lower.field_ctx_type(lower._classes[sp.cls].fields[name], sp.cls)
		if s.op != "=" and (f_ctx == "PlayerID" or v[1] == "PlayerID"):
			_player_arith_err(s, s.op)
			return true
		if s.op == "=" and PurrLower.has_player_type(v[1]) and PurrLower.merge_player_type(f_ctx, v[1]) != f_ctx:
			if not planning:
				lower.note_player("field:%s.%s" % [sp.cls, name], f_ctx, v[1])
			return true
		if s.op == "=" and PurrLower.has_player_type(f_ctx):
			note_nobody("field:%s.%s" % [sp.cls, name], name, s.value)
		if s.op == "=" and f_ctx == "PlayerID" and v[1] == "int":
			v = [_as_player_id(v), "PlayerID"]
		if sp.gives and PurrLowerMade.scenes_own(self, sp, name):
			out.append({"text": "%s%s__given |= %d;" % [pad, t.obj.id, lower.given_bit(sp.cls, name)], "line": s.line})
	else:
		_name(t.obj, false)   # (said)
		return true
	out.append({"text": "%s%s %s %s;" % [pad, target, s.op, v[0]], "line": s.line})
	return true


func _spawn_call(s: Dictionary, pad: String, out: Array) -> bool:
	var e: Dictionary = s.e
	if e.k != "call" or (e.callee.k != "attr" and e.callee.k != "name"):
		return false
	var name: String = e.callee.name if e.callee.k == "attr" else e.callee.id
	if e.callee.k == "attr" and e.callee.obj.k == "name" and _spawns.has(e.callee.obj.id) and not _spawns[e.callee.obj.id].made:
		var sp: Dictionary = _spawns[e.callee.obj.id]
		if name == "set_multiplayer_authority":
			err(e, "PGD0100", "Use `give_ownership(player)` or `remove_ownership()` instead of `set_multiplayer_authority` on a simulated node.")
			return true
		if name == "give_ownership":
			var pv := expr(e.args[0]) if not e.args.is_empty() else ["default", "PlayerID"]
			var pid := _as_player_id(pv)
			out.append({"text": "%s%s = %s;" % [pad, sp.owner, pid], "line": s.line})
			out.append({"text": "%s%s__owned = true;" % [pad, e.callee.obj.id], "line": s.line})
			return true
		if name == "remove_ownership":
			if sp.owner != "":
				out.append({"text": "%s%s = default;" % [pad, sp.owner], "line": s.line})
				out.append({"text": "%s%s__owned = false;" % [pad, e.callee.obj.id], "line": s.line})
			else:
				because("nothing has given it an owner")
			return true
	if e.callee.k == "attr" and e.callee.obj.k == "name" and e.args.size() == 2 \
			and e.args[0].k == "name" and _spawns.has(e.args[0].id) \
			and ((e.callee.obj.id == "Visibility" and name == "set_group") or (e.callee.obj.id == "Chunks" and name == "attach")):
		var spc: Dictionary = _spawns[e.args[0].id]
		var group: String = expr(e.args[1])[0]
		if name == "attach":
			lower.uses_chunks = true
			group += ".group"
		else:
			lower.uses_visibility = true
		if spc.made:
			out.append({"text": "%s%s.PatchVisibility(Visibility { group = %s });" % [pad, spc.ent, group], "line": s.line})
		else:
			out.append({"text": "%s%s = %s;" % [pad, spc.group_var, group], "line": s.line})
			out.append({"text": "%s%sed = true;" % [pad, spc.group_var], "line": s.line})
		return true
	if e.callee.k == "attr" and e.callee.obj.k == "name" and e.callee.obj.id == "Chunks" and name == "set_viewer" \
			and e.args.size() >= 2 and e.args.size() <= 4 and e.args[0].k == "name" and _spawns.has(e.args[0].id):
		var sx: String = e.args[0].id
		var spc: Dictionary = _spawns[sx]
		lower.uses_chunks = true
		var parts := PackedStringArray(["player = " + _as_player_id(expr(e.args[1]))])
		if e.args.size() >= 3:
			parts.append("radius = " + expr(e.args[2])[0])
		if e.args.size() >= 4:
			parts.append("dimension = " + expr(e.args[3])[0])
		var viewer_lit := "Chunks.Viewer { %s }" % ", ".join(parts)
		if spc.made:
			out.append({"text": "%s%s.Add(%s);" % [pad, spc.ent, viewer_lit], "line": s.line})
		else:
			out.append({"text": "%s%s = %s;" % [pad, spc.viewer, viewer_lit], "line": s.line})
			out.append({"text": "%s%sed = true;" % [pad, spc.viewer], "line": s.line})
		return true
	if name in ["add_child", "add_sibling"] and e.args.size() >= 1 and e.args[0].k == "name" and _spawns.has(e.args[0].id):
		PurrLowerMade.add(self, _spawns[e.args[0].id], e, name, pad, out)
		return true
	return false


# What a function of this node handles in the match, as the script names it: [what, the signal to emit or
# ""], [] for a function that handles nothing
func _handled_by(fn: String) -> Array:
	for b in (info if not info.is_empty() else lower._systems.get(fclass, {})).get("bindings", []):
		if b.get("fn", "") != fn:
			continue
		var sig: String = b.get("sig_name", "")
		if lower._signals.get(sig, {}).has("called"):   # (its node may be another's: only what is said to all of the match is emitted by name)
			return ["the signal `%s`" % lower.signal_said(sig), lower.signal_said(sig) if b.kind == "world_signal" else ""]
		match b.kind:
			"signal":
				return ["the signal `%s`" % sig, sig]
			"world_signal":
				var world: String = lower._signals.get(sig, {}).get("world", "Events")
				return ["the signal `%s.%s`" % [world, sig], "%s.%s" % [world, sig]]
			"global_event":
				return ["`Simulated.%s`" % ("player_joined" if b.purr_event == "PlayerJoined" else "player_left"), ""]
		return ["`%s`" % (sig if sig != "" else str(b.get("purr_event", "an event"))), ""]
	return []


func _scope_cls() -> String:
	return scope_class if scope_class != "" else info.get("name", fclass)


func _player_arith_err(at: Dictionary, op: String) -> void:
	err(at, "PGD0014", "A player isn't a number to do arithmetic on (`%s`). Compare players with `==` or `!=`, use them as keys in a `Dictionary`, or keep a separate `int` counter." % op)


# Simulated class name of an expression without mutating `needs` or emitting errors, or ""
func _node_class_of(e: Dictionary) -> String:
	var cur := e
	while cur.k == "paren":
		cur = cur.e
	if cur.k == "binary" and cur.op == "as" and cur.r.k == "name" and lower._classes.has(cur.r.id):
		return cur.r.id
	if cur.k == "name":
		var id: String = cur.id
		if id == "self":
			return info.get("name", "")
		if sys_params.has(id):
			return sys_params[id].cls
		if _spawns.has(id):
			return _spawns[id].cls
		var lt: String = locals.get(id, "")
		if lt.begins_with("Entity:"):
			return lt.substr(7)
		if lt.begins_with("Row:"):
			return lt.substr(4)
		if not info.is_empty():
			var fo := lower.declaring(info.name, "fields", id)
			if fo != "":
				var ft := lower._ctx_type(lower._classes[fo].fields[id].type, fo)
				if ft.begins_with("Entity:"):
					return ft.substr(7)
			var so := lower.declaring(info.name, "statics", id)
			if so != "":
				var st := lower._ctx_type(lower._classes[so].statics[id].type, so)
				if st.begins_with("Entity:"):
					return st.substr(7)
	elif cur.k == "attr":
		if cur.obj.k == "name" and not locals.has(cur.obj.id) and lower._classes.has(cur.obj.id):
			var so := lower.declaring(cur.obj.id, "statics", cur.name)
			if so != "":
				var st := lower._ctx_type(lower._classes[so].statics[cur.name].type, so)
				if st.begins_with("Entity:"):
					return st.substr(7)
		var owner_cls := _node_class_of(cur.obj)
		if owner_cls != "":
			var fo := lower.declaring(owner_cls, "fields", cur.name)
			if fo != "":
				var ft := lower._ctx_type(lower._classes[fo].fields[cur.name].type, fo)
				if ft.begins_with("Entity:"):
					return ft.substr(7)
	elif cur.k == "call" and cur.callee.k in ["name", "attr"]:   # `nearest().heal()`: what a helper returns
		var fn: String = cur.callee.id if cur.callee.k == "name" else cur.callee.name
		var run := lower.nearest_run(info.get("name", "") if cur.callee.k == "name" else _node_class_of(cur.callee.obj), fn)
		var rt: String = "" if run.is_empty() else lower.ret_ctx_type(run[0], fn, run[1].ret)
		if rt.begins_with("Entity:"):
			return rt.substr(7)
	return ""


# Current ctx type of a slot expression without side effects, or ""
func _slot_type(e: Dictionary) -> String:
	var cur := e
	while cur.k == "paren":
		cur = cur.e
	if cur.k == "name":
		var id: String = cur.id
		if locals.has(id):
			return locals[id]
		if not info.is_empty():
			var fo := lower.declaring(info.name, "fields", id)
			if fo != "":
				return lower.field_ctx_type(lower._classes[fo].fields[id], fo)
			var so := lower.declaring(info.name, "statics", id)
			if so != "":
				return lower.field_ctx_type(lower._classes[so].statics[id], so)
	elif cur.k == "attr":
		if cur.obj.k == "name" and cur.obj.id == "self" and not info.is_empty():
			var fo := lower.declaring(info.name, "fields", cur.name)
			if fo != "":
				return lower.field_ctx_type(lower._classes[fo].fields[cur.name], fo)
			var so := lower.declaring(info.name, "statics", cur.name)
			if so != "":
				return lower.field_ctx_type(lower._classes[so].statics[cur.name], so)
		if cur.obj.k == "name" and not locals.has(cur.obj.id) and lower._classes.has(cur.obj.id):
			var so := lower.declaring(cur.obj.id, "statics", cur.name)
			if so != "":
				return lower.field_ctx_type(lower._classes[so].statics[cur.name], so)
		var owner_cls := _node_class_of(cur.obj)
		if owner_cls != "":
			var fo := lower.declaring(owner_cls, "fields", cur.name)
			if fo != "":
				return lower.field_ctx_type(lower._classes[fo].fields[cur.name], fo)
		var held := _data_class_of(cur.obj)
		if held != "":
			return lower.shared_types[held].fields.get(cur.name, "")
	elif cur.k == "index":
		var ot := _slot_type(cur.obj)
		var g := PurrLower.parse_generic(ot)
		if g.size() == 2 and g[0] == "Array":
			return g[1]
		if g.size() == 3 and g[0] == "Dictionary":
			return g[2]
	return ""


# The player-slot key a target directly names (`field:<Class>.<f>`, `static:<Class>.<f>`, `local:...`, `param:...`), or ""
func _slot_key(t: Dictionary) -> String:
	var cur := t
	while cur.k == "paren":
		cur = cur.e
	if cur.k == "name":
		var id: String = cur.id
		if sys_params.has(id):
			return ""
		if local_keys.has(id):
			return local_keys[id]
		if locals.has(id) or renamed.has(id) or info.is_empty():
			return ""
		var fo := lower.declaring(info.name, "fields", id)
		if fo != "":
			return "field:%s.%s" % [fo, id]
		var so := lower.declaring(info.name, "statics", id)
		if so != "":
			return "static:%s.%s" % [so, id]
		return ""
	if cur.k == "attr":
		if cur.obj.k == "name" and cur.obj.id == "self" and not info.is_empty():
			var fo := lower.declaring(info.name, "fields", cur.name)
			if fo != "":
				return "field:%s.%s" % [fo, cur.name]
			var so := lower.declaring(info.name, "statics", cur.name)
			if so != "":
				return "static:%s.%s" % [so, cur.name]
			return ""
		if cur.obj.k == "name" and not locals.has(cur.obj.id) and lower._classes.has(cur.obj.id):
			var so := lower.declaring(cur.obj.id, "statics", cur.name)
			return "static:%s.%s" % [so, cur.name] if so != "" else ""
		var owner_cls := _node_class_of(cur.obj)
		if owner_cls != "":
			var fo := lower.declaring(owner_cls, "fields", cur.name)
			return "field:%s.%s" % [fo, cur.name] if fo != "" else ""
		var held := _data_class_of(cur.obj)
		if held != "":
			return "data:%s.%s" % [held, cur.name]
	return ""


# The data class an expression is an object of (`rows[i]`, `best`), or ""
func _data_class_of(e: Dictionary) -> String:
	var t := _slot_type(e).trim_suffix("?")
	return t if lower.data != null and lower.data.types.has(t) else ""


# Records a player-type observation on a slot expression (including nested indexing `groups[k]`).
func _record_slot(e: Dictionary, cur_type: String, incoming: String) -> bool:
	if planning or incoming == "":
		return false
	var cur := e
	while cur.k == "paren":
		cur = cur.e
	if cur.k == "index":
		var ot := _slot_type(cur.obj)
		if ot.begins_with("Array["):
			return _record_slot(cur.obj, ot, "Array[%s]" % incoming)
		if ot.begins_with("Dictionary["):
			return _record_slot(cur.obj, ot, "Dictionary[?, %s]" % incoming)
		return false
	var key := _slot_key(cur)
	if key == "":
		return false
	lower.note_player(key, cur_type, incoming)
	return true


# A target as the script wrote it, for a message: `seeker`, `self.seeker`, `node.seeker`
func _gd_text(t: Dictionary) -> String:
	match t.k:
		"name":
			return t.get("said", t.id)
		"attr":
			return "%s.%s" % [_gd_text(t.obj), t.name]
		"data_raw":
			return _gd_text(_kept[t.text]) if _kept.has(t.text) else "it"
	return "it"


# A place that holds players as the script wrote it: `seats[...]` for one of a list's
func _place_text(t: Dictionary) -> String:
	if t.k == "paren":
		return _place_text(t.e)
	if t.k == "index":
		return _place_text(t.obj) + "[...]"
	if t.k == "call":
		return (_place_text(t.callee.obj) + "." + t.callee.name if t.callee.k == "attr" else str(t.callee.get("id", "it"))) + "()"
	return _gd_text(t)


# `Combat.Melee.Stats` as the script wrote it, or "" for what isn't names alone or begins with a local
func _dotted(e: Dictionary) -> String:
	if e.k == "name":
		return "" if locals.has(e.id) else e.id
	var of := _dotted(e.obj) if e.k == "attr" else ""
	return of + "." + e.name if of != "" else ""


# Whether `name` is what GDScript can't have of the project's .purr files, which it says at `e`, with why and what to do
func _without(e: Dictionary, name: String) -> bool:
	if not lower.shared_without.has(name):
		return false
	err(e, "PGD0123", lower.shared_without[name])
	return true


# An enum's value where a number is worked out: an int in GDScript, which Purr takes only as `int(value)`
static func _number(r: Array) -> Array:
	return ["int(%s)" % r[0], "int"] if r[1].begins_with("Enum:") and r[0] != "" else r


# The same beside another number: a bool is 1 or 0 there
static func _count(r: Array, beside: String) -> Array:
	if r[1] == "bool" and r[0] != "" and (beside in ["int", "float"] or beside.begins_with("Enum:")):
		return ["(%s ? 1 : 0)" % r[0], "int"]
	return _number(r)


# A value as a place of the type `type` keeps it, with what Godot changes on the way: an enum's as a number where that's
# an int or a float, an int as the enum's where it's one, a float cut to an int
func _kept_as(r: Array, type: String) -> String:
	if type == "PackedScene":
		r = _maybe_no_scene(r)
	if r[0] == "" or r[1] == type:
		return r[0]
	if type == "Array[PackedScene]" and r[1] == "Array[Null]":   # `[null, null]`, or one such list or another
		var scenes: String = r[0]
		# (a text may say the same, and `due[default]` is a dictionary's)
		var lists := RegEx.create_from_string("\"(?:\\\\.|[^\"])*\"|(?<![\\w\\])])\\[\\(*default\\)*(?:, \\(*default\\)*)*\\]").search_all(scenes)
		lists.reverse()
		for list in lists:
			if list.get_string().begins_with("["):
				scenes = scenes.left(list.get_start()) + list.get_string().replace("default", "-1") + scenes.substr(list.get_end())
		return scenes
	if lower.resources.is_under(type, r[1]) or lower.resources.is_under(r[1], type):   # (one of a class under it is one)
		return lower.resources.as_of(r[0], r[1], type)
	if (_unlike(r[1], type) or (lower.resources.is_one(type) or lower.resources.is_one(r[1])) and not r[1] in ["Null", "?", ""] and type != "?") and not _now.is_empty():
		err(_now, "PGD0008", "This gives %s where %s goes. Write a value of that type." % [_type_said(r[1]), _type_said(type)])
		return r[0]
	if type in ["int", "float"]:
		r = _count(r, type)
		return "int(%s)" % r[0] if type == "int" and r[1] == "float" else r[0]
	if type.begins_with("Enum:") and r[1] == "int":
		return "%s(%s)" % [lower.purr_of_ctx(type), r[0]]
	if type == "bool" and r[1] in ["int", "float"]:
		return _truth(r)[0]
	if type in ["Vector2i", "Vector3i", "Vector4i"] and r[1] == type.trim_suffix("i") or type in ["Vector2", "Vector3", "Vector4"] and r[1] == type + "i":
		return "%s(%s)" % [lower.purr_of_ctx(type), r[0]]
	return r[0]


# `null` where a scene goes: a scene is its number, from 0 on, and -1 is none
static func _maybe_no_scene(r: Array) -> Array:
	return ["-1", "PackedScene"] if r[1] == "Null" else r


# Whether a value of the one type is never one of the other. Godot finds that out as the line runs where a type isn't
# written, and simulated code as it's built. What isn't told apart here is neither
static func _unlike(a: String, b: String) -> bool:
	var one := _sort_of(a)
	var other := _sort_of(b)
	return one != other and one != "" and other != ""


static func _sort_of(type: String) -> String:
	if type in ["bool", "int", "float"] or type.begins_with("Enum:"):
		return "number"
	if type in ["String", "Vector2", "Vector3", "Vector4"]:
		return type
	if type in ["Vector2i", "Vector3i", "Vector4i"]:
		return type.trim_suffix("i")
	for sort in ["Array[", "Dictionary[", "Entity:"]:
		if type.begins_with(sort):
			return sort
	return ""


# `x as int`: what `int(x)` gives. Godot refuses the ones a type can't be made from
func _made_as(e: Dictionary, r: Array, type: String) -> Array:
	var held := lower._ctx_type(type, _ctx_cls())
	if held == "PackedScene":
		r = _maybe_no_scene(r)
	if r[1] == "Null" or held == r[1] or (held.begins_with("Array") and r[1] == "EmptyArray") or (held.begins_with("Dictionary") and r[1] == "EmptyDictionary"):
		return [r[0], held]
	var numbers := ["bool", "int", "float"]
	if (r[1] in numbers or r[1].begins_with("Enum:")) and (held in numbers or held.begins_with("Enum:")) \
			or held.trim_suffix("i") == r[1].trim_suffix("i") and held.begins_with("Vector"):
		if held.begins_with("Enum:"):
			r = [_kept_as(r, "int"), "int"]
		return ["float(%s)" % r[0] if held == "float" and r[1] == "int" else _kept_as(r, held), held]
	err(e, "PGD0067", "A %s can't be made a `%s` with `as`.%s" % [_type_said(r[1]), type,
		" Use `%s(...)`, which reads the text, or `str(...)`." % type if r[1] == "String" and held in ["int", "float"] else " Use `str(...)`." if held == "String" else ""])
	return ["", ""]


# A type as the script writes it
func _type_said(type: String) -> String:
	if type.begins_with("Enum:") or type.begins_with("Entity:") or type.begins_with("Row:"):
		return "`%s`" % type.substr(type.find(":") + 1)
	return "node" if type == "Entity" else "player" if type == "PlayerID" else "`%s`" % type


# `e` as a place of the type `type` takes it: the enum values written in a list or a dictionary of ints are ints, and a
# null among scenes is no scene
func _numbers_in(e: Dictionary, type: String) -> Dictionary:
	e = lower.resources.wanted(e, type)
	var g := PurrLower.parse_generic(type) if type.contains("[") else []
	var held := g.slice(1)
	if not held.any(func(t: String) -> bool: return t in ["int", "float", "PackedScene"]):
		return e
	var item := func(i: Dictionary, t: String) -> Dictionary:
		if t == "PackedScene" and PurrLowerLists.written(i).k == "null":
			return _raw(i, _kept_as(["default", "Null"], t), t)
		return {"k": "number", "e": i, "line": i.get("line", 0), "col": i.get("col", 0)} if t in ["int", "float"] and i.k in ["attr", "name", "call", "paren", "ternary", "index"] else i
	if e.k == "array" and g.size() == 2:
		return e.merged({"items": e.items.map(func(i: Dictionary) -> Dictionary: return item.call(i, held[0]))}, true)
	if e.k == "dictionary" and g.size() == 3:
		return e.merged({"pairs": e.pairs.map(func(p: Array) -> Array: return [item.call(p[0], held[0]), item.call(p[1], held[1])])}, true)
	return e


var _nobody_as := {}   # a loop's variable, or a name a pattern binds: the place it is taken from (nobody_key)
var _matched := {}     # what a `match` is on: [its place, its name]


## `seeker = 0`, `seeker == -1` and `seeker = other`: what the place `slot`, called `name`, is given or compared with, for
## the number that is nobody there (PurrLowerNobody)
func note_nobody(slot: String, name: String, value: Dictionary) -> void:
	if slot == "" or planning:
		return
	match value.k:
		"paren":
			note_nobody(slot, name, value.e)
			return
		"ternary":
			note_nobody(slot, name, value.a)
			note_nobody(slot, name, value.b)
			return
		"array":
			for item in value.items:
				note_nobody(slot + "[]", name, item)
			return
		"dictionary":
			for pair in value.pairs:
				note_nobody(slot + "{}", name, pair[0])
				note_nobody(slot + "[]", name, pair[1])
			return
		"data_raw":
			if _kept.has(value.text):
				note_nobody(slot, name, _kept[value.text])
			return
	var n = nobody_number(value)
	if n is int:
		lower.nobody.note(lower, slot, name, n, value.get("line", 0), value.get("col", 0))
		return
	var other := nobody_key(value)
	if other != "":
		for part in ["", "[]", "{}"]:
			lower.nobody.join(lower, slot + part, other + part, value.get("line", 0), value.get("col", 0))


## The whole number `e` is where that's written there or in a constant of a script's, null for any other
func nobody_number(e: Dictionary) -> Variant:
	if e.k == "name" and not locals.has(e.id):
		return PurrLowerNobody.constant(lower, info.name if info.has("name") else const_class, e.id)
	if e.k == "attr" and e.obj.k == "name" and not locals.has(e.obj.id):
		return PurrLowerNobody.constant(lower, e.obj.id, e.name)
	if e.k == "unary" and e.op == "-":
		var n = nobody_number(e.e)
		return -n if n is int else null
	return _whole(e) if e.k in ["num", "unary", "paren", "binary"] else null


## The place whose players `e` gives, "" for none: `_slot_key`'s, what a list has in it (`<place>[]`), a dictionary's keys
## (`<place>{}`) and what a function returns
func nobody_key(e: Dictionary) -> String:
	if e.k == "paren":
		return nobody_key(e.e)
	if e.k == "name":
		if e.id == "owner_id" and not locals.has(e.id):
			return PurrLowerNobody.OWNER
		return _nobody_as.get(e.id, _slot_key(e))
	if e.k == "index":
		var of := nobody_key(e.obj)
		return of + "[]" if of != "" else ""
	if e.k == "attr":
		if e.name == "owner_id":
			return PurrLowerNobody.OWNER
		return _slot_key(e)
	if e.k == "call":
		var callee: Dictionary = e.callee
		if callee.k == "attr" and callee.name in PurrLowerNobody._ITEMS:
			var of := nobody_key(callee.obj)
			if of != "":
				return of + "[]"
		var cls: String = info.get("name", "") if callee.k == "name" else _node_class_of(callee.obj) if callee.k == "attr" else ""
		var run: Array = lower.nearest_run(cls, callee.id if callee.k == "name" else callee.name) if cls != "" else []
		return "ret:%s.%s" % [run[0], run[1].name] if not run.is_empty() else ""
	return ""


# What a script's constant is by its name in the match (`Rules_NOBODY`) where it's a whole number, null for anything else
func _constant_named(text: String) -> Variant:
	if text.is_valid_identifier():
		for cls: String in lower._classes.keys() + lower._systems.keys():
			var n = PurrLowerNobody.constant(lower, cls, text.trim_prefix(cls + "_")) if text.begins_with(cls + "_") else null
			if n is int:
				return n
	return null


func _as_player_id(r: Array) -> String:
	if r[1] == "PlayerID" or r[0] == "default" or r[0] == "":
		return r[0]
	if r[1] == "int":
		var known = _constant_named(r[0])   # `NOBODY`: a field's first value has to be written out
		if known is int:
			r = [str(known), "int"]
		# Godot exposes 1-based player IDs (0 = none, 1 = P1, 2 = P2), whereas Purr's PlayerID(index) takes a 0-based index.
		if r[0] == "0":
			return "default"
		if r[0].is_valid_int():
			var idx := int(r[0])
			return "default" if idx <= 0 else "PlayerID(%d)" % (idx - 1)
		lower._extra_helpers["PlayerOfInt"] = "    PlayerID PlayerOfInt(int id)\n    {\n        return id <= 0 ? default : PlayerID(id - 1);\n    }"
		return "Godot.PlayerOfInt(%s)" % r[0]
	return r[0]


# ---------------------------------------------------------------------------
# Expressions

func expr(e: Dictionary, target := false) -> Array:
	var r := _expr(e, target)
	if r.size() != 2 or not r[0] is String or not r[1] is String:
		lower._stopped(e.get("line", lower.doing), "an expression wasn't finished")
		return ["", ""]
	if r[0] == "" and r[1] == "" and _reason == "" and lower.errors.is_empty():
		_valueless = true
	return r


func _expr(e: Dictionary, target := false) -> Array:
	if not target and e.k in ["call", "attr", "name", "binary", "unary", "paren"]:
		var asked := _screen_root(e)
		if not asked.is_empty():
			return asked
	match e.k:
		"num":
			if not e.is_float and e.text.length() >= 10:
				if e.text == "-2147483648":
					return ["(-2147483647 - 1)", "int"]
				if not _fits(e, _whole(e)):
					return ["", ""]
			return [e.text, "float" if e.is_float else "int"]
		"bool":
			return ["true" if e.value else "false", "bool"]
		"null":
			return ["default", "Null"]
		"data_raw":
			return [e.text, e.type]
		"data_make":
			var given := PackedStringArray()
			for f in e.fields:
				var of: String = lower.shared_types.get(e.type, {}).get("fields", {}).get(f[0], "")
				var first := expr(f[1])
				if PurrLower.has_player_type(of):
					note_nobody("data:%s.%s" % [e.type, f[0]], f[0], f[1])
				elif PurrLower.has_player_type(first[1]) and not planning:
					lower.note_player("data:%s.%s" % [e.type, f[0]], of, first[1])
				var v := _as_player_id(first) if of == "PlayerID" else _kept_as(first, of)
				if v == "":
					return ["", ""]
				given.append("%s = %s" % [PurrLower.word(f[0]), v])
			return ["%s { %s }" % [e.type, ", ".join(given)] if not given.is_empty() else e.type + " { }", e.type]
		"data_some":
			if target:
				return _taken_out(e, e.type)
			var r := expr(e.e)
			return [r[0] + "!", e.type] if r[0] != "" else r
		"data_get":
			if target:
				return _taken_out(e, e.type + "?")
			var map := expr(e.obj)
			var key := expr(e.index)
			if map[0] == "" or key[0] == "":
				return ["", ""]
			return ["%s.Get(%s)" % [map[0], _as_player_id(key) if map[1].begins_with("Dictionary[PlayerID,") else key[0]], e.type + "?"]
		"data_there":
			var r := expr(e.e)
			return ["(%s %s null)" % [r[0], "!=" if e.there else "=="], "bool"] if r[0] != "" else r
		"str":
			for i in e.text.length():
				if e.text.unicode_at(i) < 32 and not e.text[i] in ["\n", "\t", "\r"]:
					err(e, "PGD0029", "This text has a control character (number %d), which the match's text can't hold. Leave it out, or use `\\n` or `\\t`." % e.text.unicode_at(i))
					return ["", ""]
			return ["\"%s\"" % PurrLower._escape_str(e.text), "String"]
		"paren":
			var r := expr(e.e)
			return ["(" + r[0] + ")", r[1]]
		"number":
			return _number(expr(e.e))
		"yes":
			return _yes(e.e)
		"unary":
			var op: String = {"not": "!", "!": "!", "-": "-", "+": "+"}.get(e.op, e.op)
			var r := _yes(e.e, true) if op == "!" else _there(expr(e.e))
			if op == "+":
				return r
			if op == "-" and r[1] == "PlayerID":
				_player_arith_err(e, "-")
				return ["", ""]
			if op in ["-", "~"]:
				r = _count(r, "int")
				if r[1] == "int" and not _fits(e, _whole(e)):
					return ["", ""]
				if r[1] == "String" or r[1] == "float" and op == "~" or r[1] in ["Null", "bool"] or r[1].begins_with("Array[") or r[1].begins_with("Dictionary["):
					err(e, "PGD0014", "`%s` needs a number. This is a %s." % [op, _type_said(r[1])])
					return ["", ""]
			if r[0] == "":
				return r
			if op == "-" and r[0].begins_with("-"):
				return ["-(" + r[0] + ")", r[1]]
			if op == "!" and r[0].begins_with("!") and r[0].substr(1).is_valid_identifier():
				return [r[0].substr(1), "bool"]   # `not hit.is_empty()`
			# GDScript's `not` holds less than a comparison, Purr's `!` more
			return [op + _under(r[0], _SIGN), "bool" if op == "!" else r[1]]
		"binary":
			return _binary(e)
		"ternary":
			var c := _yes(e.cond)
			var from := _ahead.size()
			var a := expr(e.a)
			var second := _ahead.size()
			var b := expr(e.b)
			for sides in [[a, b], [b, a]]:   # `[] if c else [null]`: an empty one is of the other's type
				if sides[0][1] == "EmptyArray" and sides[1][1].begins_with("Array[") or sides[0][1] == "EmptyDictionary" and sides[1][1].begins_with("Dictionary["):
					sides[0][1] = sides[1][1]
			if "Null" in [a[1], b[1]] and not e.has("data"):   # `x if c else null`: a node, or none
				var held: String = b[1] if a[1] == "Null" else a[1]
				if PurrLower.TYPES.has(held) or held in ["EmptyArray", "EmptyDictionary"] or ["Enum:", "Array[", "Dictionary["].any(held.begins_with):
					err(e, "PGD0008", "%s can't be null in the match. Only a node, an object or a scene can: use a value that means none, or keep a `bool` beside it." % _type_said(held.trim_prefix("Empty")))
					return ["", ""]
				a = [_kept_as(a, held), held]
				b = [_kept_as(b, held), held]
			if e.has("data"):   # an object, or null: a local given the one or the other
				a[1] = e.data
				lower.purr_of_ctx(a[1])
			elif a[1] != b[1] and (a[1].begins_with("Enum:") or b[1].begins_with("Enum:")):
				a = _number(a)
				b = _number(b)
			elif "Array[Null]" in [a[1], b[1]] and "Array[PackedScene]" in [a[1], b[1]]:   # `scenes if c else [null]`
				a = [_kept_as(a, "Array[PackedScene]"), "Array[PackedScene]"]
				b = [_kept_as(b, "Array[PackedScene]"), "Array[PackedScene]"]
			var both: String = lower.resources.common(a[1], b[1])
			if both != "":
				a[1] = both
				b[1] = both
			if _unlike(a[1], b[1]):
				err(e, "PGD0008", "This gives %s or %s. Give one type both ways." % [_type_said(a[1]), _type_said(b[1])])
				return ["", ""]
			if (_ahead.size() > from or e.has("data")) and a[0] != "" and b[0] != "" and lower.purr_of_ctx(a[1]) != "":
				# What a side needs ahead runs only where that side is the one taken
				var lines_a := _ahead.slice(from, second)
				var lines_b := _ahead.slice(second)
				_ahead.resize(from)
				var one := _named_once("one__%d_%d" % [e.line, e.col])
				_ahead.append({"text": "mut %s %s = default;" % [lower.purr_of_ctx(a[1]), one], "line": e.line})
				_ahead_block("if (%s)" % c[0], lines_a, "%s = %s;" % [one, a[0]], e.line)
				_ahead_block("else", lines_b, "%s = %s;" % [one, b[0]], e.line)
				if _runs_code(e):
					_ran += 1
				return [one, a[1]]
			if a[1] == "PlayerID" and b[1] == "int":
				return ["(%s ? %s : %s)" % [c[0], a[0], _as_player_id(b)], "PlayerID"]
			if b[1] == "PlayerID" and a[1] == "int":
				return ["(%s ? %s : %s)" % [c[0], _as_player_id(a), b[0]], "PlayerID"]
			return ["(%s ? %s : %s)" % [c[0], a[0], b[0]], a[1]]
		"name":
			return _name(e, target)
		"attr":
			return _attr(e, target)
		"call":
			return _call(e)
		"index":
			if e.obj.k == "name" and locals.get(e.obj.id, "") == "Ray" and e.index.k == "str" and not target:
				return _ray_field(e, e.obj.id, e.index.text)
			if e.obj.k == "name" and locals.get(e.obj.id, "") == "ShapeHit" and e.index.k == "str":   # `r["collider"]`
				return _shape_hit_field(e, e.obj.id, e.index.text, target)
			if PurrLowerAgent.tells(self, e.obj):
				return PurrLowerAgent.detail(self, e, target)
			# cast_motion's [safe, unsafe] fractions, one in the match
			if e.obj.k == "name" and locals.get(e.obj.id, "") == "Motion" and e.index.k == "num" and not e.index.is_float and not target:
				return ["%s_fraction" % e.obj.id, "float"]
			var both := _in_turn([e.obj, e.index], func(i: int) -> Array: return expr(e.index) if i == 1 else expr(e.obj, target), {0: true} if target else {})
			var o: Array = both[0]
			var idx: Array = both[1]
			if o[0] == "" or idx[0] == "":
				return ["", ""]
			if o[1].begins_with("Array["):
				if idx[1] == "PlayerID":
					err(e.index, "PGD0014", "A player isn't an array index. Use a `Dictionary[int, ...]` keyed by player instead of indexing an `Array` with one.")
					return ["", ""]
				o[0] = _under(o[0], _ALONE)
				if not target and _has_call(e.obj) and not _above_zero(e.index, e.obj):
					o[0] = _once(e, o[0], o[1], "list")
				var g := PurrLower.parse_generic(o[1])
				return ["%s[%s]" % [o[0], _at_index(e.index, idx, o[0] + ".count", e.obj)], g[1]]
			if o[1].begins_with("Vector"):   # `v[0]`: its x
				if e.index.k != "num" or e.index.is_float or e.index.text.begins_with("-") or e.index.text.to_int() >= o[1].substr(6, 1).to_int():
					err(e.index, "PGD0022", "The match reads a part of a %s by its name or by a number written there: `v.x`, `v[0]`." % o[1])
					return ["", ""]
				return ["%s.%s" % [o[0], "xyzw"[e.index.text.to_int()]], "int" if o[1].ends_with("i") else "float"]
			if o[1].begins_with("Dictionary["):
				var g := PurrLower.parse_generic(o[1])
				var k_ctx: String = g[1]
				var v_ctx: String = g[2]
				if k_ctx == "PlayerID":
					_note_nobody_in(e.obj, "{}", e.index)
				if (k_ctx == "int" or k_ctx == "?") and idx[1] == "PlayerID":
					_record_slot(e.obj, o[1], "Dictionary[PlayerID, ?]")
				elif k_ctx == "?" and idx[1] != "" and idx[1] != "?":
					_record_slot(e.obj, o[1], "Dictionary[%s, ?]" % idx[1])
				elif k_ctx == "PlayerID" and idx[1] == "int":
					idx = [_as_player_id(idx), "PlayerID"]
				else:
					idx = [_kept_as(idx, k_ctx), k_ctx]
				return ["%s[%s]" % [o[0], idx[0]], v_ctx]
			if o[1] == "String":
				if target:
					err(e, "PGD0029", "String characters can't be assigned. Build a new String instead.")
					return ["", ""]
				o[0] = _under(o[0], _ALONE)
				if _has_call(e.obj) and not _above_zero(e.index, e.obj):
					o[0] = _once(e, o[0], "String", "text")
				return ["%s.Substring(%s, 1)" % [o[0], _at_index(e.index, idx, o[0] + ".length", e.obj)], "String"]
			err(e, "PGD0014", "`[...]` reads an `Array[T]`, a `Dictionary[K, V]`, a `String` or a vector. This is a %s." % _type_said(o[1]))
			return ["", ""]
		"array":
			if e.items.is_empty():
				return ["[]", "EmptyArray"]
			var items_r := []
			var elem := ""
			for r: Array in _in_turn(e.items):
				if r[0] == "":
					return ["", ""]
				items_r.append(r)
				if _unlike(elem, r[1]):
					err(e, "PGD0008", "This array has %s and %s in it. Keep one type in an array." % [_type_said(elem), _type_said(r[1])])
					return ["", ""]
				var both: String = lower.resources.common(elem, r[1])
				if both != "":
					elem = both
				elif elem == "" or (elem == "int" and r[1] == "float"):   # `[1, 2.5]`: floats
					elem = r[1]
				elif elem != r[1] and "Enum:" in [elem.left(5), r[1].left(5)] and _number([elem, elem])[1] in ["int", "float"] and _number(r)[1] in ["int", "float"]:
					elem = "float" if "float" in [elem, r[1]] else "int"   # `[Mood.CHASE, 7]`: ints
				elif elem == "Null" and r[1] == "PackedScene":   # `[null, big]`
					elem = r[1]
				else:
					elem = PurrLower.merge_player_type(elem, r[1])
			var parts := PackedStringArray()
			for r in items_r:
				parts.append(_as_player_id(r) if elem == "PlayerID" and r[1] == "int" else (_number(r)[0] if elem in ["int", "float"] else _kept_as(r, elem) if elem == "PackedScene" else r[0]))
			e["texts"] = parts   # (PurrLowerLists.sought)
			e["types"] = PackedStringArray(items_r.map(func(r: Array) -> String: return r[1]))
			return ["[%s]" % ", ".join(parts), "Array[%s]" % elem]
		"dictionary":
			if e.pairs.is_empty():
				return ["[]", "EmptyDictionary"]
			return _dictionary(e)
		"await":
			if _is_worker_start(e.e):
				return _worker_start(e.e)
			if worker:
				err(e, "PGD0109", "`%s` is a worker, so it can't await: it runs to its end on a worker thread. Await in the code that starts it, before or after %s." % [fname, _worker_started()])
				return ["", ""]
			err(e, "PGD0062", "Simulated code takes no awaited value. Await on a line of its own: a timer, `get_tree().physics_frame` or an async helper on this script.")
			return ["", ""]
	if e.k == "scene_node":
		err(e, "PGD0035", PurrLowerObstacle.no_node(self, e) + ("`$` isn't supported here. Name a wheel with a field of the script and its type: `@onready var front_left: VehicleWheel3D = $FrontLeft`. For another simulated node" if e.car
			else "`$` isn't supported here. For a collision shape, write `$CollisionShape3D.disabled` or give it a field with its type: `@onready var door: CollisionShape3D = $Door`. For another simulated node")
			+ ", assign an `@export` field in the Inspector or use `Simulated.find_all(Class)`. Access scene-only nodes in `_process`.", e.text)
		return ["", ""]
	err(e, "PGD0013", "Unsupported simulated expression. Move local work to `Simulated.view(func(): ...)` or `_process`.")
	return ["", ""]


# An index as Purr takes it: Godot counts one below 0 from the end, wherever it comes from. `count`: how many there are,
# of the list written `of`
func _at_index(e: Dictionary, r: Array, count: String, of: Dictionary) -> String:
	e = PurrLowerLists.written(e)
	if e.k == "num" and e.text.begins_with("-") and not e.is_float:   # `tags[-1]`
		return "%s - %s" % [count, e.text.substr(1)]
	var at := _kept_as(r, "int")
	if _above_zero(e, of) or r[1].begins_with("Enum:") and lower._enums[r[1].substr(5)].members.values().all(func(v) -> bool: return int(v) >= 0):
		return at
	lower._extra_helpers["At"] = "    int At(int index, int count) // An index below 0 counts from the end\n    {\n        return index < 0 ? index + count : index;\n    }"
	return "Godot.At(%s, %s)" % [at, count]


# Whether an index is never below 0, or is `of.size() - 1`, whose -1 is of an empty list and out of it either way
func _above_zero(e: Dictionary, of := {}) -> bool:
	e = PurrLowerLists.written(e)
	match e.k:
		"num":
			return not e.text.begins_with("-")
		"name":
			if locals.has(e.id):
				return _from_zero.has(e.id)
			var owner := lower.declaring(const_class, "consts", e.id)
			return owner != "" and _above_zero(lower._classes[owner].consts[e.id].value)
		"data_raw":
			return e.get("above", false)
		"binary":
			if e.op in ["+", "*", "/", ">>"]:
				return _above_zero(e.l) and (e.op == ">>" or _above_zero(e.r))
			if e.op == "&":
				return _above_zero(e.l) or _above_zero(e.r)
			if e.op == "%":
				return _above_zero(e.l)
			if e.op == "-" and e.r.k == "num" and e.r.text == "1" and not of.is_empty():
				var size := PurrLowerLists.written(e.l)
				return size.k == "call" and size.callee.k == "attr" and size.callee.name in ["size", "length"] and _same_place(size.callee.obj, of)
		"ternary":
			return _above_zero(e.a, of) and _above_zero(e.b, of)
		"call":
			var fn: String = e.callee.id if e.callee.k == "name" else (e.callee.name if e.callee.k == "attr" else "")
			if e.callee.k == "attr":
				return fn in ["size", "length"] and e.args.is_empty()
			match fn:
				"randi", "len":
					return true
				"abs", "absi":
					return e.args.size() == 1
				"int", "floori", "ceili", "roundi":
					return e.args.size() == 1 and _above_zero(e.args[0])
				"posmod":
					return e.args.size() == 2 and _above_zero(e.args[1])
				"max", "maxi":
					return e.args.any(_above_zero)
				"min", "mini":
					return e.args.all(_above_zero)
				"randi_range", "wrapi":
					return e.args.size() >= 2 and e.args.slice(-2).all(_above_zero)
				"clamp", "clampi":
					return e.args.size() == 3 and _above_zero(e.args[1])
	return false


# Whether two places are written the same, names alone
static func _same_place(a: Dictionary, b: Dictionary) -> bool:
	a = PurrLowerLists.written(a)
	b = PurrLowerLists.written(b)
	if a.k != b.k:
		var own := PurrLowerOrder.own_name(a)
		return own != "" and own == PurrLowerOrder.own_name(b)
	match a.k:
		"name":
			return a.id == b.id
		"attr":
			return a.name == b.name and _same_place(a.obj, b.obj)
		"num":
			return a.text == b.text
		"index":
			return _same_place(a.index, b.index) and _same_place(a.obj, b.obj)
	return false


# Whether anything is called to find a place, in an index of it too: `list[at()].bag`
static func _has_call(e: Dictionary) -> bool:
	while e.k in ["attr", "index", "paren", "data_some"] or e.k == "binary" and e.op == "as":
		if e.k == "index" and _calls(e.index):
			return true
		e = e.e if e.k in ["paren", "data_some"] else e.l if e.k == "binary" else e.obj
	return not e.k in ["name", "data_raw"]


# Whether anything is called in an expression
static func _calls(node) -> bool:
	if node is Array:
		return node.any(_calls)
	return node is Dictionary and (node.get("k", "") == "call" or node.values().any(_calls))


# A whole number written in the script, or worked out from ones: null where it isn't known here
func _whole(e: Dictionary) -> Variant:
	match e.k:
		"num":
			if e.is_float:
				return null
			var minus: bool = e.text.begins_with("-")
			var digits: String = e.text.trim_prefix("-")
			var many: int = {"0x": 16, "0b": 64}.get(digits.left(2), 19)
			if digits.trim_prefix("0x").trim_prefix("0b").lstrip("0").length() > (18 if many == 19 else many - (0 if many == 16 else 0)):
				return INF
			var n: int = digits.hex_to_int() if many == 16 else digits.bin_to_int() if many == 64 else digits.to_int()
			return -n if minus else n
		"paren":
			return _whole(e.e)
		"unary":
			var n = _whole(e.e)
			return null if n == null or n is float or not e.op in ["-", "~", "+"] else -n if e.op == "-" else ~n if e.op == "~" else n
		"binary":
			if not e.op in ["+", "-", "*", "<<", ">>", "|", "&", "^"]:
				return null
			var l = _whole(e.l)
			var r = _whole(e.r)
			if l == null or r == null or l is float or r is float:
				return null
			match e.op:
				"+": return l + r
				"-": return l - r
				"*": return l * r if l == 0 or absi(r) <= 4611686018427387904 / absi(l) else INF
				"<<": return INF if l != 0 and r > 31 or r < 0 else l << r if r <= 31 else 0
				">>": return l >> mini(r, 63) if r >= 0 else INF
				"|": return l | r
				"&": return l & r
			return l ^ r
	return null


# Whether a number known here fits the match's int, said where it doesn't
func _fits(e: Dictionary, n: Variant) -> bool:
	if n == null or (n is int and n >= -2147483648 and n <= 2147483647):
		return true
	err(e, "PGD0103", "This number doesn't fit a simulated int, which has 32 bits (-2147483648 to 2147483647). Use a smaller value or a float.")
	return false


# Whether `x + 1 in list` needs its left side worked out ahead: Godot does that first, and Purr's `list.Contains(x + 1)`
# the list, which tells where a function that one of the two calls changes the other. A variable alone is read last in both
func _in_order(e: Dictionary) -> bool:
	if PurrLowerLists.written(e.l).k in ["name", "num", "str", "bool", "null"]:
		return false
	if _changed_by(e.l, e.r) or _changed_by(e.r, e.l):
		return true
	if _runs_code(e.r):
		return not _settled(e.l, {}, [e.r])
	var list := PurrLowerLists.written(e.r)
	return _runs_code(e.l) and not (list.items if list.k == "array" else [e.r]).all(func(i: Dictionary) -> bool: return _settled(i, {}, [e.l]))


# Why `x == null` asks nothing of a value of this type, and what to write instead: Godot says no of each, and the match has
# no null for one. "" where it may be null.
func _never_null(e: Dictionary, type: String) -> String:
	if not _is_value(type):
		return ""
	var said := _place_text(e)
	if type == "String" or type.ends_with("]"):
		return "`%s` is %s `%s`, which is never `null`. Use `%s.is_empty()`." % [said, "an" if type[0] == "A" else "a", type, said]
	if type == "PlayerID":
		return "`%s` is a player's number, which is never `null`. No player is 0: use `%s == 0`." % [said, said]
	return "`%s` is %s, which is never `null`. Keep whether it has a value in a `bool` of its own." % [said, _type_said(type)]


func _is_value(type: String) -> bool:
	return type.begins_with("Array[") or type.begins_with("Dictionary[") or type.begins_with("Vector") or type.begins_with("Enum:") \
		or type in ["String", "int", "float", "bool", "Color", "Quaternion", "PlayerID"]


# ---- What a dictionary or an array gives where it has none ----

const _MAY_GIVE_NONE := {"get": 1, "front": 0, "back": 0, "pop_front": 0, "pop_back": 0, "pop_at": 1, "max": 0, "min": 0, "pick_random": 0}

var _maybe := {}   # a local that holds what one of those gave, or null: the type of what it holds. A `T?` in Purr

# `bag.get(3)`, `line.pop_front()`, of a list or a dictionary of values, which is null in Godot where there's none: the call,
# with the value's type at `gives`. {} for every other expression (a node or a scene has a none of its own)
func _may_give_none(e: Dictionary) -> Dictionary:
	var call := PurrLowerLists.written(e)
	if call.k != "call" or call.callee.k != "attr" or not _MAY_GIVE_NONE.has(call.callee.name):
		return {}
	if call.callee.name == "get" and call.args.size() == 2 and PurrLowerLists.written(call.args[1]).k == "null":
		call = call.merged({"args": [call.args[0]]}, true)
	if call.args.size() != _MAY_GIVE_NONE[call.callee.name]:
		return {}
	var on := PurrLower.parse_generic(_quietly(call.callee.obj)[1])
	if on.size() != (3 if call.callee.name == "get" else 2) or not on[0] in ["Array", "Dictionary"] or not _is_value(on[-1]):
		return {}
	return call.merged({"gives": on[-1]}, true)


# The lines that put what such a call gives in the local `into`, a `T?` that has none yet
func _put_maybe(call: Dictionary, into: String) -> Array:
	if call.callee.name == "get":
		var got := expr(call.merged({"maybe": true}))
		return [] if got[0] == "" else ["%s = %s;" % [into, got[0]]]
	var of: Dictionary = call.callee.obj
	var args := _given_ahead(of, call.args)   # (what it's called on comes last: _called)
	if not args.is_empty():
		var at := expr(args[0])
		if at[0] == "":
			return []
		var named := PurrLowerOrder.names_in(args[0]).has(into)   # `next = line.pop_at(next)`, which has none by the time it's asked
		args = [_raw(args[0], _kept_ahead(args[0], at[0], at[1], "at") if named else _once(args[0], at[0], at[1], "at"), at[1])]
	var taken: bool = call.callee.name in PurrLower.MUTATING_METHODS
	if taken and _runs_code(of) or PurrLowerOrder.names_in(of).has(into):
		of = _settled_place(of)
	_put_backs.append([])
	var list := _receiver(of, call.callee.name)
	var backs: Array = _put_backs.pop_back()
	if list[0] == "" or taken and PurrLowerAliases.changes_given(self, call, call.callee.obj, call.callee.name):
		return []
	var root := of
	while root.k in ["paren", "attr", "index", "data_get", "data_some"]:
		root = root.e if root.k in ["paren", "data_some"] else root.obj
	var on := _raw(call, list[0] if taken and root.k == "name" else _once(of, list[0], list[1], "list"), list[1])   # (a place itself, as a copy of it would be what's changed)
	var there := "%s.count > 0" % on.text
	if not args.is_empty():
		there = "%s >= -%s.count && %s < %s.count" % [args[0].text, on.text, args[0].text, on.text]
	var got := expr(call.merged({"callee": call.callee.merged({"obj": on}, true), "args": args}, true))
	if got[0] == "":
		return []
	backs.reverse()
	return ["if (%s) %s = %s;" % [there, into, got[0]]] + backs.map(func(those: Dictionary) -> String: return those.back)


# `bag.get(3) == null`, `line.pop_front() != null`, and of a local that holds one. [] where `of` is never null, or isn't one
func _asks_none(e: Dictionary, of: Dictionary) -> Array:
	of = PurrLowerLists.written(of)
	if of.k == "name" and _maybe.has(of.id) and not of.has("own"):
		return ["%s %s null" % [of.id, e.op], "bool"]
	var call := _may_give_none(of)
	if call.is_empty():
		return []
	if call.callee.name == "get":
		var got := expr(call.merged({"maybe": true}))
		return ["", ""] if got[0] == "" else ["%s %s null" % [got[0], e.op], "bool"]
	if not call.callee.name.begins_with("pop"):
		var empty := expr(call.merged({"callee": call.callee.merged({"name": "is_empty"}, true)}, true))
		return ["" if empty[0] == "" else empty[0] if e.op == "==" else "!" + empty[0], "bool"]
	var taken := _named_once("taken__%d_%d" % [call.line, call.col])
	var lines := _put_maybe(call, taken)
	if lines.is_empty():
		return ["", ""]
	_ahead.append({"text": "mut %s? %s = null;" % [lower.purr_of_ctx(call.gives), taken], "line": call.line})
	for line in lines:
		_ahead.append({"text": line, "line": call.line})
	_put += 1
	return ["%s %s null" % [taken, e.op], "bool"]


# `var next = line.pop_front()` that a later line asks for null: a `T?`, which the other lines read as its value
func _maybe_var(s: Dictionary, rest: Array, pad: String, out: Array) -> bool:
	_maybe.erase(s.name)
	if s.type != "" or s.value == null or not _asked_for_null(rest, s.name):
		return false
	var call := _may_give_none(s.value)
	if call.is_empty() or PurrLower.by_reference(call.gives):
		return false
	var lines := _put_maybe(call, s.name)
	if lines.is_empty():
		locals[s.name] = "Failed"
		return true
	var purr := lower.purr_of_ctx(call.gives)
	if lines[0].begins_with(s.name + " = "):
		out.append({"text": "%s%s%s? %s" % [pad, "mut " if assigned.has(s.name) else "", purr, lines[0]], "line": s.line})
	else:
		lines.push_front("mut %s? %s = null;" % [purr, s.name])
		for line in lines:
			out.append({"text": pad + line, "line": s.line})
	_maybe[s.name] = call.gives
	locals[s.name] = call.gives
	local_keys[s.name] = "local:%s.%s.%d.%s" % [_scope_cls(), fname, s.line, s.name]
	if call.gives == "PlayerID":
		note_nobody(local_keys[s.name], s.name, s.value)
	renamed[s.name] = s.name + "!"
	return true


# A block is over: the next one's local of the same name is another
func _maybes_over(stmts: Array) -> void:
	for s: Dictionary in stmts:
		if s.k == "var" and _maybe.erase(s.name):
			renamed.erase(s.name)


static func _asked_for_null(code: Variant, name: String) -> bool:
	if code is Array:
		return code.any(func(part): return _asked_for_null(part, name))
	if not code is Dictionary:
		return false
	if code.get("k", "") == "binary" and code.op in ["==", "!="]:
		var sides := [PurrLowerLists.written(code.l), PurrLowerLists.written(code.r)]
		if sides.any(func(e): return e.k == "null") and sides.any(func(e): return e.k == "name" and e.id == name):
			return true
	return code.values().any(func(part): return _asked_for_null(part, name))


# `next = line.pop_front()`, `next = null`, `next += 1`, `next.x = 2` of such a local
func _maybe_assign(s: Dictionary, pad: String, depth: int, out: Array) -> void:
	var name: String = PurrLower._place_base(s.target).id
	var type: String = _maybe[name]
	var value := PurrLowerLists.written(s.value)
	if s.target.k != "name":
		var part := _named_once("part__%d_%d" % [s.line, s.col])
		out.append({"text": "%smut %s %s = %s!;" % [pad, lower.purr_of_ctx(type), part, name], "line": s.line})
		_maybe.erase(name)
		renamed[name] = part
		out.append_array(_block([s], depth))
		_maybe[name] = type
		renamed[name] = name + "!"
		out.append({"text": "%s%s = %s;" % [pad, name, part], "line": s.line})
		return
	if s.op == "=" and value.k == "null":
		out.append({"text": "%s%s = null;" % [pad, name], "line": s.line})
		return
	var call := _may_give_none(value) if s.op == "=" else {}
	if not call.is_empty() and call.gives == type:
		var lines := _put_maybe(call, name)
		if not lines.is_empty() and not lines[0].begins_with(name + " = "):
			lines.push_front("%s = null;" % name)
		for line in lines:
			out.append({"text": pad + line, "line": s.line})
		return
	if s.op != "=":
		value = {"k": "binary", "op": s.op.trim_suffix("="), "l": s.target, "r": s.value, "line": s.line, "col": s.col}
	var v := expr(value)
	if v[0] == "":
		return
	if v[1] != type and not (v[1] in ["int", "float"] and type in ["int", "float"]) and not (type == "PlayerID" and v[1] == "int"):
		err(s, "PGD0008", "`%s` was given %s and this gives it %s, and in the match it keeps one type." % [name, PurrLowerLists._a(type), PurrLowerLists._a(v[1])])
		return
	out.append({"text": "%s%s = %s;" % [pad, name, _as_player_id(v) if type == "PlayerID" and v[1] == "int" else _kept_as(v, type)], "line": s.line})


func _binary(e: Dictionary) -> Array:
	var op: String = {"and": "&&", "or": "||", "&&": "&&", "||": "||"}.get(e.op, e.op)
	if op == "is" or op == "as":
		return _is_as(e, op)
	if op in ["==", "!=", "in"] and PurrLowerObstacle.never_same(self, e):
		return ["", ""]
	if op in ["==", "!="] and (PurrLowerLists.written(e.l).k == "null") != (PurrLowerLists.written(e.r).k == "null"):
		var none := _asks_none(e, e.r if PurrLowerLists.written(e.l).k == "null" else e.l)
		if not none.is_empty():
			return none
	if op in ["==", "!="]:
		e = lower.resources.beside(self, e)
		var l_rw: bool = e.l.k == "name" and locals.get(e.l.id, "") == "RewindSpace"
		var r_rw: bool = e.r.k == "name" and locals.get(e.r.id, "") == "RewindSpace"
		if (l_rw and e.r.k == "null") or (r_rw and e.l.k == "null"):
			var sid: String = e.l.id if l_rw else e.r.id
			return [("!" if op == "==" else "") + sid + "_ok", "bool"]
		if e.l.k == "str" or e.r.k == "str":
			var str_left: bool = e.l.k == "str"
			var other := expr(e.r if str_left else e.l)
			if other[1] == "String":
				var lit := "\"%s\"" % PurrLower._escape((e.l if str_left else e.r).text)
				return ["%s %s %s" % [lit if str_left else other[0], op, other[0] if str_left else lit], "bool"]
	if op == "*":
		var placed := _placed(e)
		if not placed.is_empty():
			return placed
	if op == "%" and e.l.k == "str":
		return _format(e)
	if op == "in" and PurrLowerAgent.tells(self, e.r) and e.l.k == "str":
		return PurrLowerAgent.has(self, e.r, e.l.text)
	if op == "in" and PurrLowerLists.is_range(e.r):
		return PurrLowerLists.in_range(self, e)
	var truth: bool = op in ["&&", "||"]
	var l: Array
	var r: Array
	var from := _ahead.size()
	if truth:
		l = _yes(e.l, true)
		from = _ahead.size()
		r = _yes(e.r, true)
	elif op == "in":   # (a field alone on the left is read last in Purr too)
		l = expr(e.l)
		from = _ahead.size()
		var put := _put
		r = expr(e.r)
		if l[0] != "" and _late(e.l) == "" and not _of_its_class(e.l) and (_done_since(put, from) or _in_order(e)):
			l = _kept_before(l, e, from, "left")
	else:
		var both := _in_turn([e.l, e.r], func(i: int) -> Array: return _there(expr(e.r if i == 1 else e.l)))
		l = both[0]
		r = both[1]
	if l[0] == "" or r[0] == "":
		return ["", ""]
	if "void" in [l[1], r[1]]:
		err(e, "PGD0014", "One side of this `%s` is a function that returns nothing. Write what it returns after its name: `-> int:`." % e.op)
		return ["", ""]
	if truth and _ahead.size() > from:
		if _runs_code(e.l):
			_put += 1
		elif _runs_code(e.r):
			_ran += 1
		return [_only_where(l[0], op, r[0], from, e), "bool"]
	if op == "+" and l[1].begins_with("Array[") and r[1].begins_with("Array["):
		var joined := _kept_ahead(e, l[0], l[1], "joined")
		_join_ahead(e, joined, l[1], r)
		return [joined, l[1]]
	if op in ["==", "!="] and "PackedScene" in [l[1], r[1]]:
		l = _maybe_no_scene(l)
		r = _maybe_no_scene(r)
	if op in ["==", "!="] and l[0].ends_with(".there") and r[1] == "Null":
		return [("!" if op == "==" else "") + l[0], "bool"]
	if op in ["==", "!="] and [l[1], r[1]].has("Null") and [l[1], r[1]].any(func(t: String) -> bool: return t == PurrLowerTiles.DATA or lower.resources.is_one(t)):
		return ["%s %s %s" % [l[0], op, r[0]], "bool"]
	if op in ["==", "!="] and [l[1], r[1]].has("Null") and (l[1].begins_with("Entity") or r[1].begins_with("Entity")):
		return [("!" if op == "==" else "") + (_exists(l[0], l[1]) if r[1] == "Null" else _exists(r[0], r[1])), "bool"]
	if op in ["==", "!="] and [l[1], r[1]].has("Null"):
		var why := _never_null(e.l if r[1] == "Null" else e.r, l[1] if r[1] == "Null" else r[1])
		if why != "":
			err(e, "PGD0014", why)
			return ["", ""]
	# Two of one enum are compared as they are, and one with an int as the enum's (below)
	if not op in ["==", "!=", "<", ">", "<=", ">=", "in"] or (l[1] != r[1] and op != "in" and not (op in ["==", "!="] and "int" in [l[1], r[1]])):
		l = _number(l)
		r = _number(r)
	if not truth and op != "in":
		var beside: String = l[1]
		l = _count(l, r[1] if r[1] != "bool" or op in ["==", "!="] else "int") if l[1] == "bool" else l
		r = _count(r, beside if beside != "bool" or op in ["==", "!="] else "int") if r[1] == "bool" else r
	if l[1] == "int" and r[1] == "int":
		if not _fits(e, _whole(e)):
			return ["", ""]
		if op in ["<<", ">>"]:
			var by = _whole(e.r)
			if by != null and (by is float or by > 31 or by < 0):
				err(e.r, "PGD0103", "A simulated int has 32 bits, so it is shifted by 0 to 31.")
				return ["", ""]
	if op == "**":
		if "PlayerID" in [l[1], r[1]]:
			_player_arith_err(e, "**")
			return ["", ""]
		return _power(l, r)
	if op in ["==", "!="] and _by_parts(l[1]) and _by_parts(r[1]):
		return _same_parts(e, op, l, r)
	if op in ["<", ">", "<=", ">="] and not "PlayerID" in [l[1], r[1]] and not (l[1] in ["int", "float", "?"] and r[1] in ["int", "float", "?"]) and not (l[1] == "String" and r[1] == "String"):
		if l[1].begins_with("Vector") and l[1] == r[1]:   # by x, then by y, then by z
			return ["Godot.Order(%s, %s) %s 0" % [l[0], r[0], op], "bool"]
		var enums: bool = l[1].begins_with("Enum:") and l[1] == r[1]
		if not enums:
			err(e, "PGD0014", "The match compares two numbers or two Strings with `%s`. This is a %s and a %s." % [op, _type_said(l[1]), _type_said(r[1])])
			return ["", ""]
	if op == "in":
		if l[1] == "PlayerID" and e.r.k == "array":   # `holder in [-1, other]`
			for item in e.r.items:
				note_nobody(nobody_key(e.l), _place_text(e.l), item)
		if r[1].begins_with("Array["):
			r = PurrLowerLists.sought(self, e.r, r, e.l, l)
			if r[0] == "":
				return r
			if l[1] == "PackedScene" and r[1] == "Array[Null]":   # `held in [null]`
				r = [_kept_as(r, "Array[PackedScene]"), "Array[PackedScene]"]
			var elem_ctx: String = PurrLower.parse_generic(r[1])[1]
			if elem_ctx == "PlayerID":
				_note_nobody_in(e.r, "[]", e.l)
			if PurrLowerRects.TYPES.has(elem_ctx) or _by_parts(elem_ctx):
				return ["(%s >= 0)" % PurrLowerRects.found(self, r[0], elem_ctx, l[0]), "bool"]
			if (elem_ctx == "int" or elem_ctx == "?") and l[1] == "PlayerID":
				_record_slot(e.r, r[1], "Array[PlayerID]")
			elif elem_ctx == "?" and l[1] != "" and l[1] != "?":
				_record_slot(e.r, r[1], "Array[%s]" % l[1])
			elif PurrLower.has_player_type(l[1]) and PurrLower.merge_player_type(elem_ctx, l[1]) != elem_ctx:
				_record_slot(e.r, r[1], "Array[%s]" % l[1])
			elif elem_ctx == "PlayerID" and l[1] == "int":
				return ["%s.Contains(%s)" % [r[0], _as_player_id(l)], "bool"]
			return ["%s.Contains(%s)" % [r[0], _kept_as(l, elem_ctx)], "bool"]
		if r[1].begins_with("Dictionary["):
			var k_ctx: String = PurrLower.parse_generic(r[1])[1]
			if k_ctx == "PlayerID":
				_note_nobody_in(e.r, "{}", e.l)
			if (k_ctx == "int" or k_ctx == "?") and l[1] == "PlayerID":
				_record_slot(e.r, r[1], "Dictionary[PlayerID, ?]")
			elif k_ctx == "?" and l[1] != "" and l[1] != "?":
				_record_slot(e.r, r[1], "Dictionary[%s, ?]" % l[1])
			elif k_ctx == "PlayerID" and l[1] == "int":
				return ["%s.Has(%s)" % [r[0], _as_player_id(l)], "bool"]
			return ["%s.Has(%s)" % [r[0], _kept_as(l, k_ctx)], "bool"]
		if r[1] == "String":
			return [_looked_for("Contains", r[0], l[0]), "bool"]
		if r[1] in ["EmptyArray", "EmptyDictionary"]:
			err(e.r, "PGD0014", "This is empty, so nothing is ever in it.")
			return ["", ""]
		err(e, "PGD0014", "`in` needs an `Array[T]`, `Dictionary[K, V]` or `String`. This is a %s." % r[1])
		return ["", ""]
	if op == "%" and l[1] == "String":
		err(e, "PGD0107", "A format in simulated code is text written before `%`, so its places are known when the game is built: `\"%.2f s\" % seconds`. Write the format there instead of keeping it in a variable.")
		return ["", ""]
	if l[1] == "String" and r[1] == "String" and op in ["<", ">", "<=", ">="]:
		return ["(%s.CompareTo(%s) %s 0)" % [l[0], r[0], op], "bool"]
	if op in ["<", ">", "<=", ">="] and "PlayerID" in [l[1], r[1]]:
		err(e, "PGD0014", "A player is compared with `==` or `!=` only: who joined first isn't in its number. Count joins in a field (`joined += 1`) to order them.")
		return ["", ""]
	if op in ["+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>"] and "PlayerID" in [l[1], r[1]]:
		_player_arith_err(e, op)
		return ["", ""]
	if op in ["+", "-", "*", "/", "%"] and (l[1] == "?" or r[1] == "?"):
		return ["%s %s %s" % [l[0], op, r[0]], r[1] if l[1] == "?" else l[1]]
	if op in ["==", "!="]:
		if l[1] == "PlayerID":
			note_nobody(nobody_key(e.l), _place_text(e.l), e.r)
		elif r[1] == "PlayerID":
			note_nobody(nobody_key(e.r), _place_text(e.r), e.l)
		if l[1] == "PlayerID" and r[1] == "int":
			return ["%s %s %s" % [l[0], op, _as_player_id(r)], "bool"]
		if r[1] == "PlayerID" and l[1] == "int":
			return ["%s %s %s" % [_as_player_id(l), op, r[0]], "bool"]
		if l[1].begins_with("Enum:") and r[1] == "int":
			return ["%s %s %s(%s)" % [l[0], op, lower.purr_of_ctx(l[1]), r[0]], "bool"]
		if r[1].begins_with("Enum:") and l[1] == "int":
			return ["%s(%s) %s %s" % [lower.purr_of_ctx(r[1]), l[0], op, r[0]], "bool"]
	var type: String = l[1]
	if op in ["==", "!=", "<", ">", "<=", ">=", "&&", "||"]:
		type = "bool"
	elif op == "+" and (l[1] == "String" or r[1] == "String"):
		type = "String"
	elif l[1] == "int" and r[1] == "float":
		type = "float"
	elif l[1] in ["int", "float"] and r[1].begins_with("Vector"):
		type = r[1]
	elif l[1] == "Quaternion" and r[1] == "Vector3":
		type = "Vector3"
	if _HOLDS.has(op):
		l[0] = _under(l[0], _HOLDS[op])
		r[0] = _under(r[0], _HOLDS[op] + 1)
	# Purr compares before masking. Keep the mask together even for an implicit != 0 in _truth.
	if op in ["&", "^", "|"]:
		return ["(%s %s %s)" % [l[0], op, r[0]], type]
	return ["%s %s %s" % [l[0], op, r[0]], type]


# `a ** b`: an int in Godot where both are, cut toward zero
static func _power(l: Array, r: Array) -> Array:
	if l[1] == "int" and r[1] == "int":
		return ["Godot.PowInt(%s, %s)" % [l[0], r[0]], "int"]
	return ["Math.Pow(%s, %s)" % [l[0], r[0]], "float"]


static func _by_parts(type: String) -> bool:
	return type.begins_with("Array[") or type.begins_with("Dictionary[") or type in ["EmptyArray", "EmptyDictionary"]


# Two arrays or two dictionaries compared: Godot compares what they hold
func _same_parts(e: Dictionary, op: String, l: Array, r: Array) -> Array:
	for pair in [[l, r], [r, l]]:
		if pair[0][1].begins_with("Empty") and pair[1][1].begins_with(pair[0][1].substr(5)):
			return ["(%s.count %s 0)" % [_under(pair[1][0], _ALONE), op], "bool"]
	var g := PurrLower.parse_generic(l[1])
	if l[1] != r[1] or g.slice(1).any(func(t: String) -> bool: return not t in PurrLowerLists.VALUES and not t.begins_with("Enum:") and not t.begins_with("Entity") and t != "PlayerID"):
		err(e, "PGD0014", "The match compares two arrays, or two dictionaries, that hold the same numbers, texts, vectors, enums or nodes. This is a %s and a %s. Loop over them and compare what they hold." % [_type_said(l[1]), _type_said(r[1])])
		return ["", ""]
	var types := g.slice(1).map(func(t: String) -> String: return lower.purr_of_ctx(t))
	var fn: String
	if types.size() == 1:
		fn = _same_lists(types[0])
	else:
		fn = "SameMap_%s_%s" % [_mangle_type(types[0]), _mangle_type(types[1])]
		lower._extra_helpers[fn] = "    bool %s(Map<%s, %s> a, Map<%s, %s> b)\n    {\n        if (a.count != b.count) return false;\n        foreach (var entry in a) if (!b.Has(entry.key) || b[entry.key] != entry.value) return false;\n        return true;\n    }" % [fn, types[0], types[1], types[0], types[1]]
	return ["%sGodot.%s(%s, %s)" % ["" if op == "==" else "!", fn, l[0], r[0]], "bool"]


# The Purr that compares two lists of `purr`, which `==` doesn't
func _same_lists(purr: String) -> String:
	var fn := "Same_" + _mangle_type(purr)
	lower._extra_helpers[fn] = "    bool %s(List<%s> a, List<%s> b)\n    {\n        if (a.count != b.count) return false;\n        for (mut int i = 0; i < a.count; i++) if (a[i] != b[i]) return false;\n        return true;\n    }" % [fn, purr, purr]
	return fn


# A value as `print` and `str` write it: an enum's as its number, and an array or a dictionary by what it holds
func _written_out(e: Dictionary, r: Array) -> Array:
	r = _player_number(e, _number(r))
	if r[1] == "Color":
		lower._extra_helpers["ColorText"] = "    string ColorText(Color c)\n    {\n        return $\"({c.r}, {c.g}, {c.b}, {c.a})\";\n    }"
		return ["Godot.ColorText(%s)" % r[0], "String"]
	if r[1] in ["Rect2", "Rect2i", "AABB"]:
		var fn: String = r[1] + "Text"
		lower._extra_helpers[fn] = "    string %s(Godot.%s box)\n    {\n        return $\"[P: {box.position}, S: {box.size}]\";\n    }" % [fn, r[1]]
		return ["Godot.%s(%s)" % [fn, r[0]], "String"]
	if not _by_parts(r[1]):
		return r
	if r[1].begins_with("Empty"):
		return ["\"%s\"" % ("[]" if r[1] == "EmptyArray" else "{  }"), "String"]
	var g := PurrLower.parse_generic(r[1])
	var parts := []
	for t: String in g.slice(1):
		if not t in PurrLowerLists.VALUES or t in ["Quaternion", "Color"]:
			if not t.begins_with("Enum:"):
				err(e, "PGD0107", "The match writes an array or a dictionary of numbers, bools, Strings, vectors or enums as text. This is a %s. Write the parts you want to show: `for one in %s: print(one)`." % [_type_said(r[1]), _gd_text(e) if _gd_text(e) != "it" else "list"])
				return ["", ""]
	for i in range(1, g.size()):
		var one: String = "one" if g.size() == 2 else ["entry.key", "entry.value"][i - 1]
		parts.append("\"\\\"\" + %s + \"\\\"\"" % one if g[i] == "String" else "$\"{%s}\"" % ("int(%s)" % one if g[i].begins_with("Enum:") else one))
	var types := g.slice(1).map(func(t: String) -> String: return lower.purr_of_ctx(t))
	var fn := "Text_" + "_".join(types.map(func(t: String) -> String: return _mangle_type(t)))
	if types.size() == 1:
		lower._extra_helpers[fn] = "    string %s(List<%s> list)\n    {\n        mut string text = \"\";\n        foreach (var one in list) text += (text == \"\" ? \"\" : \", \") + %s;\n        return \"[\" + text + \"]\";\n    }" % [fn, types[0], parts[0]]
	else:
		lower._extra_helpers[fn] = "    string %s(Map<%s, %s> map)\n    {\n        mut string text = \"\";\n        foreach (var entry in map) text += (text == \"\" ? \"\" : \", \") + %s + \": \" + %s;\n        return \"{ \" + text + \" }\";\n    }" % [fn, types[0], types[1], parts[0], parts[1]]
	return ["Godot.%s(%s)" % [fn, r[0]], "String"]


# A player `r` that `e` gives, as the number the script has for it, to be written as text: its place's own for nobody.
# Purr writes one as `PlayerID(0)`, counted from 0
func _player_number(e: Dictionary, r: Array) -> Array:
	if r[1] != "PlayerID" or r[0] == "":
		return r
	_int_of("")   # Godot.ToInt
	lower._extra_helpers["NumberOf"] = "    int NumberOf(PlayerID player, int nobody)\n    {\n        return player == default ? nobody : Godot.ToInt($\"{player}\") + 1;\n    }"
	return ["Godot.NumberOf(%s, %s)" % [r[0], lower.nobody.written(nobody_key(e))], "int"]


# `other.hp -= 1` of a node held in a variable, a parameter or a field, or that anything else gives (`other.target.hp`,
# `all[0].hp`, `nearest().hp`), typed with a simulated class: its component edited through the World where it is,
# `world.Edit<Target>(other, edited) { edited.hp -= 1; }`. Nothing happens when it's gone, as GDScript's would fail on a
# freed node.
func _other_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var part := ""   # One axis of it, `other.position.y = v`
	if t.k == "attr" and t.obj.k == "attr" and t.name in ["x", "y", "z", "w"] and not _quietly(t.obj)[1].begins_with("Entity"):
		part = "." + t.name
		t = t.obj
	if t.k != "attr":
		return false
	var holder: Dictionary = t.obj
	while holder.k == "paren":
		holder = holder.e
	var id := "node"
	var o := []
	var found := ""
	if holder.k != "name":   # `(body as Player).score += 1`
		if holder.k != "binary":
			if not _sets_of(_quietly(holder)[1], t.name):
				return false
			id = _gd_text(holder)
		o = expr(holder)
		if o[0] == "":
			return true
		found = o[0] if not _kept.has(o[0]) else _quietly(_kept[o[0]])[0]
		if _has_call(holder):   # once, however often the edit names it
			o = [_once(holder, o[0], o[1], "node"), o[1]]
	elif holder.id == "self":
		return false
	else:
		id = holder.id
		if sys_params.has(id):
			return false
		if not (renamed.has(id) or locals.has(id) or (not info.is_empty() and lower.declaring(info.name, "fields", id) != "")):
			return false
		o = _name(holder, false)
		if _own_pedals(holder):
			return false
	# Its place, `other.global_position = v`: its body's or its Transform's, set through the World
	var places := {"global_position": "PositionOf", "position": "LocalPositionOf", "quaternion": "RotationOf"}
	var flat_node: bool = o[1].begins_with("Entity") and _flat_node(o[1])
	if flat_node:
		places = {}
		for name in PLACES_2D:
			places[name] = PLACES_2D[name][0]
	if t.name == "scale" and not lower.plain.is_empty() and not _other_body(o[1], "scale").is_empty():
		places["scale"] = "ScaleOf2D" if flat_node else "ScaleOf"
	var place: String = places.get(t.name, "")
	var degrees: bool = flat_node and PLACES_2D.has(t.name) and PLACES_2D[t.name][1]
	if (place != "" or t.name in ["rotation", "scale"]) and o[1].begins_with("Entity") and not lower.declaring(o[1].substr(7), "fields", t.name) and not _is_me(o[0]):
		if t.name in ["position", "quaternion", "rotation", "rotation_degrees", "scale"] and (_reparented_keep.has(o[0]) or _reparented_keep.has(found)):
			err(t, "PGD0105", "Reparenting overwrites `%s.%s`. Use `%s.reparent(parent, false)` to keep local coordinates." % [id, t.name, id])
			return true
		if not "global" in t.name:
			PurrLowerPlain.note(lower, o[1])
		if place == "":
			if _other_body(o[1], t.name).is_empty():
				return false
		else:
			var v := expr(s.value)
			if v[0] == "":
				return true
			var value: String = v[0]
			lower._helpers_used["Set" + place] = true
			if t.name == "scale":
				lower.note_place(o[1].substr(7), s, info.get("file", ""), true)
			_note_type(o[0], o[1])
			needs.world = 2
			var held := _kept_set(s, t, t.name, o[0], o[1]) if ANGLES.has(t.name) else ""
			if not flat_node and t.name in ["global_position", "quaternion"]:
				_lets_go(t, o[0], o[1])
			if part != "":
				lower._helpers_used[place] = true
				var at := "placed_%d_%d" % [t.line, t.col]
				out.append({"text": "%s{ mut var %s = Godot.%s(world, %s); %s%s %s %s; Godot.Set%s(world, %s, %s); }" % [
					pad, at, place, o[0], at, part, s.op, v[0], place, o[0], at], "line": s.line})
				return true
			if s.op != "=":
				lower._helpers_used[place] = true
				var now := "Godot.%s(world, %s)" % [place, o[0]]
				value = "%s %s (%s)" % [_angle_2d(t.name, now, held) if ANGLES.has(t.name) else now, s.op.substr(0, s.op.length() - 1), v[0]]
			if degrees:
				value = "(%s) * 0.017453292519943295" % value
			if held != "":
				value = "Godot.Faced(%s, %s)" % [held, value]
			out.append({"text": "%sGodot.Set%s(world, %s, %s);" % [pad, place, o[0], value], "line": s.line})
			return true
	var of_body := _other_body(o[1], t.name)
	if not of_body.is_empty() and not _is_me(o[0]):
		if of_body[2] == "Transform":
			lower.note_place(o[1].substr(7), s, info.get("file", ""), true)
			_note_type(o[0], o[1])
		var given := expr(s.value)
		if given[0] != "":
			needs.world = 2
			var change := "edited.%s%s %s %%s;" % [of_body[0], part, s.op]
			if of_body.size() > 3 and part == "":   # a 2D value in a 3D one: its third axis kept
				var now := "float2(edited.%s.x, edited.%s.y)" % [of_body[0], of_body[0]]
				var value := "%s" if s.op == "=" else "%s %s (%%s)" % [now, s.op.substr(0, s.op.length() - 1)]
				change = "{ float2 v = %s; edited.%s = float3(v.x, v.y, edited.%s.z); }" % [value, of_body[0], of_body[0]]
			out.append({"text": pad + _edited(of_body[2], o[0], change, [given[0]]), "line": s.line})
		return true
	var of_layers := _other_layer(o[1], t.name)
	if of_layers != "" and part == "" and not _is_me(o[0]):
		var bits := _layer_given(s, of_layers)
		if bits >= 0:
			_other_layer_set(s, o[0], of_layers, "set" if s.op == "=" else "on", bits, pad, out)
		return true
	if not o[1].begins_with("Entity:") or lower.declaring(o[1].substr(7), "fields", t.name) == "":
		return false
	if o[1].substr(7) == info.get("name", "") and _is_me(o[0]):
		return false
	var cls: String = lower.declaring(o[1].substr(7), "fields", t.name)
	if part != "" and lower._ctx_type(lower._classes[cls].fields[t.name].type, cls).begins_with("Entity"):
		return false   # `other.target.x = v`: a field of the node that one holds
	var v := expr(s.value)
	if v[0] == "":
		return true
	needs.world = 2
	var f_ctx := lower.field_ctx_type(lower._classes[cls].fields[t.name], cls)
	if part == "" and not PurrLowerAliases.stored(self, s, f_ctx):
		return true
	if part == "" and s.op != "=" and (f_ctx == "PlayerID" or v[1] == "PlayerID"):
		_player_arith_err(s, s.op)
		return true
	if part == "" and s.op == "=" and PurrLower.has_player_type(f_ctx):
		note_nobody("field:%s.%s" % [cls, t.name], t.name, s.value)
	if part == "" and s.op == "=" and PurrLower.has_player_type(v[1]) and PurrLower.merge_player_type(f_ctx, v[1]) != f_ctx:
		if not planning:
			lower.note_player("field:%s.%s" % [cls, t.name], f_ctx, v[1])   # the field holds a player (PurrLower.lower)
		return true
	elif part == "" and s.op == "=" and f_ctx == "PlayerID" and v[1] == "int":
		v = [_as_player_id(v), "PlayerID"]
	elif part == "" and s.op == "=" and v[1] in ["Null", "Array[Null]"]:
		v = [_kept_as(v, f_ctx), f_ctx]
	# (the value goes in as `_edited`'s own, so it is only named here)
	var to := "edited.%s%s" % [t.name, part]
	var to_type: String = f_ctx if part == "" else "int" if f_ctx.ends_with("i") else "float"
	out.append({"text": pad + _edited(cls, o[0], _changed(to, to_type, s.op, ["%s", _number(v)[1]]).replace("%", "%%").replace("%%s", "%s"), [_number(v)[0]]), "line": s.line})
	return true


# A .purr function that changes a component it's given, called with the node that has it: a helper of Godot's which edits
# the component where it is. Nothing happens for a node that's gone, as with _other_assign, and what it gives is a default
func _changing(helper: Dictionary) -> String:
	var called: String = "Shared_" + helper.name.replace(".", "_")
	var gives: String = lower.purr_of_ctx(helper.result) if helper.result != "void" else ""
	var takes := PackedStringArray()
	var given := PackedStringArray()
	var edits := PackedStringArray()
	for p: Dictionary in helper.params:
		takes.append("%s %s" % ["Entity" if p.has("mut") else lower.purr_of_ctx(p.as), "given_" + p.name])
		given.append(("edited_" if p.has("mut") else "given_") + p.name)
		if p.has("mut"):
			edits.append("world.Edit<%s>(given_%s, edited_%s)" % [p.as, p.name, p.name])
	var body: String = "%s { %s%s(%s); }" % [", ".join(edits), "result = " if gives != "" else "", helper.name, ", ".join(given)]
	if gives != "":
		body = "mut %s result = default;\n        %s\n        return result;" % [gives, body]
	lower._extra_helpers[called] = "    %s %s(mut World world, %s)\n    {\n        %s\n    }" % [gives if gives != "" else "void", called, ", ".join(takes), body]
	return called


# A line that changes a part of another node's field, `other.bag.append(3)` or `other.bag[0] = 3`: lowered as it is, inside
# the edit of that node's component, where the field is `edited.bag` (_attr). What it reads of the World is worked out first
func _part_edited(s: Dictionary, pad: String, depth: int, out: Array) -> bool:
	if not _editing.is_empty() or s.k == "expr" and not (s.e.k == "call" and s.e.callee.k == "attr" and s.e.callee.name in PurrLower.MUTATING_METHODS):
		return false
	var place: Dictionary = s.target if s.k == "assign" else s.e.callee.obj
	var field := place
	while field.k in ["attr", "index", "paren"]:
		if field.k == "attr":
			var type: String = _quietly(field.obj)[1]
			if type.begins_with("Entity:") and lower.declaring(type.substr(7), "fields", field.name) != "":
				break
		field = field.e if field.k == "paren" else field.obj
	if field.k != "attr" or is_same(field, place) and s.k == "assign":
		return false
	if _is_me(_quietly(field.obj)[0]):   # (asked before anything goes ahead, as its own is an ordinary line)
		return false
	if s.k == "expr":
		s = s.merged({"e": s.e.merged({"args": _given_ahead(place, s.e.args)}, true)}, true)
	var o := expr(field.obj)
	if o[0] == "":
		return true
	var its := field
	if _runs_code(field.obj):
		o = [_kept_ahead(field.obj, o[0], o[1], "node"), o[1]]
		its = field.merged({"obj": _raw(field.obj, o[0], o[1])}, true)
	var first := func(e: Dictionary) -> Dictionary:
		var r := _quietly(e) if e.k != "lambda" else ["", ""]
		if not ("world." in r[0] or "(world" in r[0] or ") at " in r[0]):
			return e
		r = expr(e)
		return _raw(e, _kept_ahead(e, r[0], r[1], "given"), r[1])
	var now := _indexed_first(place, field, its, first)
	if s.k == "assign":
		s = s.merged({"target": now, "value": first.call(s.value)}, true)
	else:
		s = s.merged({"e": s.e.merged({"callee": s.e.callee.merged({"obj": now}, true), "args": s.e.args.map(first)}, true)}, true)
	_editing = {"line": field.line, "col": field.col, "name": field.name}
	var lines := block([s], depth)
	_editing = {}
	needs.world = 2
	if not lines.is_empty():
		out.append({"text": "%sworld.Edit<%s>(%s, edited)" % [pad, lower.declaring(o[1].substr(7), "fields", field.name), o[0]], "line": s.line})
		out.append({"text": pad + "{", "line": s.line})
		out.append_array(lines.map(func(l: Dictionary) -> Dictionary: return l.merged({"text": "    " + l.text}, true)))
		out.append({"text": pad + "}", "line": s.line})
	return true


# The place `e` with `its` for `field`, and each index past that as `first` gives it
func _indexed_first(e: Dictionary, field: Dictionary, its: Dictionary, first: Callable) -> Dictionary:
	if is_same(e, field):
		return its
	if e.k == "paren":
		return e.merged({"e": _indexed_first(e.e, field, its, first)}, true)
	var now := {"obj": _indexed_first(e.obj, field, its, first)}
	if e.k == "index":
		now["index"] = first.call(e.index)
	return e.merged(now, true)


# Notes the type of a node that a line moves or frees, by the words that line names it by: the Purr has none (PurrLowerWho)
func _note_type(entity: String, type: String) -> void:
	var cls := type.get_slice(":", 1) if type.begins_with("Entity:") else ""
	lower.typed.get_or_add(entity, {})[cls if lower._classes.has(cls) else "body" if PurrLower.moving_body(cls) != "" else ""] = true


# Whether another node of this type has what `name` says for code to set: its place, its body's, its layers or a field
func _sets_of(type: String, name: String) -> bool:
	if not type.begins_with("Entity"):
		return false
	return name in ["global_position", "position", "quaternion", "rotation", "scale"] or _flat_node(type) and PLACES_2D.has(name) \
		or not _other_body(type, name).is_empty() or _other_layer(type, name) != "" \
		or type.begins_with("Entity:") and lower.declaring(type.substr(7), "fields", name) != ""


# Another node's component edited where it is: `change` with each %s one of `values`. A value that reads the World is
# worked out first, as the edit would read the component it is changing (`other.hp -= other.poison`).
func _edited(component: String, entity: String, change: String, values: Array) -> String:
	var before := ""
	var named := []
	for value: String in values:
		if "world." in value or "(world" in value or ") at " in value:
			before += "var given%d = %s; " % [named.size(), value]
			named.append("given%d" % named.size())
		else:
			named.append(value)
	var edit := "world.Edit<%s>(%s, edited) { %s }" % [component, entity, change % named]
	return "{ %s%s }" % [before, edit] if before != "" else edit


# What another node's rigid body has beside its place, by Godot's name: [the Body's field, its type], [] for anything
# else. A field the class itself declares by that name isn't there to mix up: Godot refuses the script.
## [its field in the component, Godot's type, the component, the Purr type when it's a 2D value kept in a 3D one]
## A CharacterBody's `velocity` and a node's `scale` are Godot's properties of any node, so another
## node's are read and set as its own are, whole or one axis.
func _other_body(type: String, name: String) -> Array:
	if not type.begins_with("Entity:"):
		return []
	var base: String = lower._classes[type.substr(7)].base if lower._classes.has(type.substr(7)) else PurrLower.moving_body(type.substr(7))
	match base:
		"SimulatedRigidBody3D", "SimulatedVehicleBody3D":
			return {"linear_velocity": ["velocity", "Vector3", "Box3D.Body"], "angular_velocity": ["angularVelocity", "Vector3", "Box3D.Body"], "mass": ["mass", "float", "Box3D.Body"]}.get(name, [])
		"SimulatedRigidBody2D":
			return {"linear_velocity": ["velocity", "Vector2", "Box2D.Body"], "angular_velocity": ["spin", "float", "Box2D.Body"]}.get(name, [])
		"SimulatedCharacterBody3D":
			return {"velocity": ["velocity", "Vector3", "Godot.Character3D"]}.get(name, [])
		"SimulatedCharacterBody2D":
			return {"velocity": ["velocity", "Vector2", "Godot.Character2D"]}.get(name, [])
		"SimulatedIdentity":
			return {"scale": ["localScale", "Vector3", "Transform"]}.get(name, [])
		"SimulatedIdentity2D":
			return {"scale": ["localScale", "Vector2", "Transform", "float3"]}.get(name, [])
	return []


# `x is Player`: whether the entity has the class; `x as Bullet`: the same value, of that class, or none (_as_one)
func _is_as(e: Dictionary, op: String) -> Array:
	var r: Dictionary = e.r
	var l := expr(lower.resources.wanted(e.l, r.id) if op == "as" and r.k == "name" else e.l)
	if op == "is" and lower.resources.is_one(l[1]):   # (the row says of which class)
		var asks: String = lower.resources.is_of(l[0], l[1], _gd_text(r))
		return [asks if asks != "" else "%s != default" % _under(l[0], _HOLDS["=="]), "bool"]
	if op == "as" and lower.resources.common(l[1], _gd_text(r)) != "":
		return [lower.resources.as_of(l[0], l[1], _gd_text(r)), _gd_text(r)]
	if op == "as" and l[0] != "" and not l[1].begins_with("Entity") and not l[1].begins_with("Instance") and not l[1].begins_with("Shape:"):
		return _made_as(e, l, _gd_text(r))
	if r.k != "name":
		err(r, "PGD0067", "`%s` needs a class name." % op)
		return ["", ""]
	var cls: String = r.id
	var of_shape := PurrLowerShape.is_as(self, l, op, cls)
	if not of_shape.is_empty():
		return of_shape
	if op == "as":
		if l[1] == "Instance" or l[1].begins_with("Instance:"):
			return [l[0], "Instance:" + cls]
		if l[1].begins_with("Entity"):
			return [_as_one(e, l, cls), "Entity:" + cls if lower._classes.has(cls) or cls == "VehicleWheel3D" or PurrLower.moving_body(cls) != "" or cls in PurrLowerShape.TYPES or cls in PurrLowerRay.TYPES or cls in PurrLowerObstacle.TYPES or cls == PurrLowerTiles.LAYER else "Entity"]
		return l
	if not l[1].begins_with("Entity"):
		if l[1] != "":
			err(e, "PGD0067", "`is` only checks other nodes. This is a %s." % l[1])
		return ["", ""]
	var is_one := _is_one(e, l[0], cls)
	return [is_one, "bool" if is_one != "" else ""]


# Whether `node` is a `cls`, as `is` and `as` ask: "" where the match can't tell, which is said
func _is_one(e: Dictionary, node: String, cls: String) -> String:
	needs.world = maxi(needs.world, 1)
	if lower._classes.has(cls):
		return "world.Has<%s>(%s)" % [cls, node]
	if cls in PurrLowerShape.TYPES:
		return "world.Has<Godot.CollisionShape>(%s)" % node
	if cls in PurrLowerRay.TYPES and cls.ends_with("2D") == lower.flat:
		lower.physics = true
		lower.rays_asked = true
		return "world.Has<Godot.RayCast>(%s)" % node
	if cls in PurrLowerObstacle.TYPES:
		lower.navigation.named[cls] = true
		return "world.Has<%s>(%s)" % [PurrLowerObstacle.component_of(cls), node]
	if cls == PurrLowerTiles.LAYER:
		PurrLowerTiles.uses(lower)
		return "world.Has<Godot.TileMapLayer>(%s)" % node
	if cls in PurrLower.NODE_TYPES and cls.ends_with("D") and cls.ends_with("2D") != lower.flat_places:
		return "false"
	if cls == "VehicleWheel3D":
		lower.uses_vehicles = true
		return "world.Has<Vehicles.VehicleWheel>(%s)" % node
	var kind := cls.left(-2)
	if kind.trim_prefix("Simulated") in ["Area", "RigidBody", "VehicleBody", "StaticBody", "AnimatableBody", "CharacterBody"] and cls in PurrLower.NODE_TYPES:
		lower._body_tags[kind] = cls.trim_prefix("Simulated")
		return "world.Has<Godot.%s>(%s)" % [kind, node]
	if kind in ["PhysicsBody", "CollisionObject"] and cls in PurrLower.NODE_TYPES:
		if not lower.physics:
			return "false"
		if kind == "CollisionObject":
			return "world.Has<%s.Body>(%s)" % [lower.box(), node]
		lower._body_tags["Area"] = "Area2D" if lower.flat else "Area3D"
		lower._helpers_used["IsPhysicsBody"] = true
		return "Godot.IsPhysicsBody(world, %s)" % node
	if cls in PurrLower.NODE_TYPES and not cls.begins_with("Marker"):   # (the match has a marker's place, not what it was)
		return _exists(node)
	var dimension := "2D" if lower.flat else "3D"
	var without := " Or leave `as %s` out, and it's any node." % cls if e.op == "as" else ""
	err(e.r, "PGD0067", "`%s %s` isn't supported. Simulation can't check plain script classes. Use a body check like `body %s StaticBody%s` or check for a simulated class.%s" % [e.op, cls, e.op, dimension, without])
	return ""


# The node `x as Player` gives: x where `x is Player`, and none where it's something else, as Godot's `as`. It's x with no
# test where its type says so already, and where a member of it is asked at once (`asked`). A helper asks, so x is worked
# out once, in its turn, and only where the line gets to it
func _as_one(e: Dictionary, l: Array, cls: String) -> String:
	var of: String = l[1].substr(7)
	if e.get("asked", false) or of == cls or lower._classes.has(of) and cls in lower._classes[of].chain:
		return l[0]
	var world: int = needs.world
	var is_one := _is_one(e, "e", cls)
	if is_one in ["", _exists("e")]:   # `x as Node3D`: any node of the match is one
		needs.world = world
		return l[0]
	var asks := PurrLower._in_name(cls) + "_as"
	lower._class_helpers[asks] = "Entity %s(World world, Entity e)\n{\n    return %s ? e : default;\n}" % [asks, is_one]
	return "%s(world, %s)" % [asks, l[0]]


# `alive` of `var alive: bool: get: ...`: its getter, called
func _property_read(e: Dictionary, name: String, callee: Dictionary, target: bool) -> Array:
	if target:
		err(e, "PGD0038", "`%s` has only a getter, so it can't be set. Set the fields its getter reads." % name)
		return ["", ""]
	return expr({"k": "call", "callee": callee, "args": [], "line": e.line, "col": e.col})


# `other.alive`'s getter, as a call of that node's function names it
static func _getter_of(e: Dictionary) -> Dictionary:
	return {"k": "attr", "obj": e.obj, "name": PurrGDParser.GETTER % e.name, "line": e.line, "col": e.col}


func _name(e: Dictionary, target: bool) -> Array:
	var id: String = e.id
	if e.has("own"):   # `self.hp`: the node's, whatever local has the name
		var had := {id: [locals.get(id), renamed.get(id)]}
		locals.erase(id)
		renamed.erase(id)
		var own := _name({"k": "name", "id": id, "line": e.line, "col": e.col}, target)
		_unbind(had)
		return own
	if sys_params.has(id):
		var sp: Dictionary = sys_params[id]
		if sp.kind == "agent":
			return [id, PurrLowerAgent.TYPE]
		return [me(), "Entity:" + sp.cls if sp.cls != "" else "Entity"]
	if locals.get(id, "") == "Failed":
		return ["", ""]   # its problem is said where it was declared
	if str(locals.get(id, "")).begins_with("Input:"):
		return _input_value(e, renamed.get(id, id), locals[id], target)
	if locals.get(id, "") == "Alias":
		return expr(aliases[id], target)
	if PurrLowerAgent.tells(self, e):
		err(e, PurrLowerAgent.CODE, "`%s` says what happened, and code can only read it here, by its keys. Take what you need of it: `%s.position`." % [id, id])
		return ["", ""]
	if renamed.has(id):
		return [renamed[id], locals.get(id, "")]
	if input_self != "" and not locals.has(id):
		if id == "self":
			return _input_value(e, input_self, "Input:" + fclass, target)
		if lower.input_named(fclass).fields.has(id):
			return _input_field(e, fclass, input_self, id, target)
	if locals.has(id):
		var t: String = locals[id]
		if t.begins_with("Row:"):
			return [id + ".entity", "Entity:" + t.substr(4)]
		if t.begins_with("Spawn:"):
			err(e, "PGD0065", "`%s` isn't in the match before it's added. Move this line after `add_child(%s)`." % [id, id])
			return ["", ""]
		if t == "Ray":
			return [id + "_found", "bool"]   # `if hit:`, as a Dictionary that isn't empty
		if t == "Collision" and not target:
			return [id + ".there", "bool"]   # `if hit:`, and `hit != null`; its methods are read in _call
		if t == "RewindSpace":
			return [id + "_ok", "bool"]   # `if space:` / `if not space:`
		if t == "Space" or t == "RayQuery":
			err(e, "PGD0077", "`%s` can only be passed to `intersect_ray` in simulated code." % id)
			return ["", ""]
		if t == "ShapeQuery" or t.begins_with("Shape:") or t == "Motion":
			err(e, "PGD0089", "Use `%s` only with `intersect_shape` or `cast_motion`%s." % [id, " and read its fraction as `%s[0]`" % id if t == "Motion" else ""])
			return ["", ""]
		if t == "ShapeHits":
			return ["(%s.count > 0)" % id, "bool"]   # `if hits:`, as an Array that isn't empty
		if id == delta_name:
			delta_used = true
			if sys_delta_direct:
				needs.time = true
				return ["time.delta", "float"]
		return [id, t]
	var of_resource := lower.resources.own(self, e, target)
	if not of_resource.is_empty():
		return of_resource
	var k := _const(const_class, id)
	if not k.is_empty():
		return k
	if not info.is_empty() and lower.has_property(info.name, id):
		return _property_read(e, id, {"k": "name", "id": PurrGDParser.GETTER % id, "line": e.line, "col": e.col}, target)
	if not info.is_empty() and info.get("animators", {}).has(id):
		lower.uses_animator = true
		return ["anim", "PurrAnimator"]
	if PurrLowerAgent.of_class(self, id):
		return PurrLowerAgent.own(self)
	if target and _own_pedals(e):
		err(e, "PGD0128", "`%s` is the PurrCar right under this node, so it can't become another. Keep another car's in a field of its own: `var other: PurrCar`." % id)
		return ["", ""]
	if not info.is_empty() and info.fields.has(id):
		needs.comp = 2 if target else maxi(needs.comp, 1)
		_made_after(info.fields[id], e)
		var t := lower.field_ctx_type(info.fields[id], info.name)
		return ["%s.%s" % [comp, id], t]
	# An ancestor's field (`extends Enemy`): its component, which this entity has too
	var owner := lower.declaring(info.get("name", ""), "fields", id)
	if owner != "":
		needs.parents[owner] = 2 if target else maxi(needs.parents.get(owner, 0), 1)
		_made_after(lower._classes[owner].fields[id], e)
		return ["%s.%s" % [PurrLower._comp_name(owner), id], lower.field_ctx_type(lower._classes[owner].fields[id], owner)]
	# Simulated `static var` on this class or an ancestor (`<Class>Statics` singleton)
	# Its own tree, or an ancestor's: _form_place says whose code may run it
	for a in [info.get("name", "")] + info.get("chain", []):
		if lower._behavior_trees.has("%s.%s" % [a, id]):
			return ["", "BehaviorTree:%s.%s" % [a, id]]
	var st_owner := lower.declaring(info.get("name", ""), "statics", id)
	if st_owner != "":
		if target:
			if lower._classes[st_owner].statics[id].get("in_match", false):
				err(e, "PGD0031", "`%s` is a constant and can't be changed. Change a copy: `var mine := %s.duplicate()`." % [id, id])
				return ["", ""]
			lower.statics_set["%s.%s" % [st_owner, id]] = true
		needs.statics[st_owner] = 2 if target else maxi(needs.statics.get(st_owner, 0), 1)
		return ["%sStatics.%s" % [PurrLower._comp_name(st_owner), id], lower.field_ctx_type(lower._classes[st_owner].statics[id], st_owner)]
	if not info.is_empty() and info.local_fields.has(id):
		err(e, "PGD0074", "`%s` is local. Read it in a view or remove the leading underscore to simulate it." % id, id)
		return ["", ""]
	if not info.is_empty() and info.local_statics.has(id):
		err(e, "PGD0074", "`%s` is local. Read it in a view or remove the leading underscore to simulate it." % id, id)
		return ["", ""]
	if not info.is_empty() and lower.declaring(info.name, "signals", id) != "":
		return [me(), "Signal:" + id]
	if id == "owner_id" and not info.is_empty():
		if target:
			err(e, "PGD0100", "`owner_id` is read-only. Call `give_ownership(player)` or `remove_ownership()`.")
			return ["", ""]
		needs.world = maxi(needs.world, 1)
		lower._helpers_used["OwnerOf"] = true
		return ["Godot.OwnerOf(world, %s)" % me(), "PlayerID"]
	if id == "process_mode" and not info.is_empty():
		return PurrLowerOff.read(self, e, [me(), "Entity:" + info.get("name", "")], target)
	var hears := PurrLowerMonitoring.read_own(self, e, id, target)
	if not hears.is_empty():
		return hears
	var mode := PurrLowerOff.constant(self, e)
	if not mode.is_empty():
		return mode
	if id == "is_owner" and not info.is_empty():
		err(e, "PGD0100", "Read `is_owner` in a view. Compare `owner_id` in simulated code.", id)
		return ["", ""]
	if id == "mine" and not info.is_empty():
		err(e, "PGD0100", "`mine` was renamed to `is_owner`. Read it in a view or `_process`.")
		return ["", ""]
	var layer := _is_layer_name(e)
	if layer != "":
		if target:
			err(e, "PGD0090", "Set `collision_%s` on its own line (`collision_%s = 4`) or call `set_collision_%s_value(3, true)`." % [layer, layer, layer])
			return ["", ""]
		_layers_read(false)
		return ["int(layers.%s)" % layer, "int"]   # Layer 32 doesn't fit a simulated int (Purr's is 32-bit)
	var xf := _transform(id, e, target)
	if not xf.is_empty():
		return xf
	match id:
		"PI", "TAU":
			return ["Math." + id, "float"]
		"SIDE_LEFT", "SIDE_TOP", "SIDE_RIGHT", "SIDE_BOTTOM":
			return [str(["SIDE_LEFT", "SIDE_TOP", "SIDE_RIGHT", "SIDE_BOTTOM"].find(id)), "int"]
		"INF":
			return [PurrLower._float(INF), "float"]   # The largest float, as in simulated C#
		"NAN":
			err(e, "PGD0016", "`NAN` isn't allowed in the match, since it can differ between machines. Start from a number: `0.0`, or `INF` for the largest one.")
			return ["", ""]
		"self":
			return [me(), "Entity:" + info.get("name", "")]
		"multiplayer":
			return ["", "Multiplayer"]
	if kind == "const":
		err(e, "PGD0017", "`%s` can't be used in a field's initial value. Use a literal such as `2.0` or `Vector3(0, 1, 0)`." % id)
		return ["", ""]
	if id == "mass" and info.get("base", "") == "SimulatedRigidBody2D":
		err(e, "PGD0018", "SimulatedRigidBody2D uses the Inspector mass, but simulated code can't read it. For force calculations, declare `@export var pod_mass := 1.0` and keep it equal to Mass.")
		return ["", ""]
	if lower.outside.has(id):
		err(e, "PGD0123", lower.outside_said(id), id)
		return ["", ""]
	if _without(e, id):
		return ["", ""]
	if PurrLower.INSTEAD.has(id):
		err(e, "PGD0018", lower.instead("This", id), id)
		return ["", ""]
	if PurrLowerAgent.godots(id) != "":
		err(e, PurrLowerAgent.CODE, PurrLowerAgent.godots(id), id)
		return ["", ""]
	err(e, "PGD0018", "Unknown simulation value `%s`. Declare a field or read local values in a view." % id, id)
	return ["", ""]


# A field that holds a wheel, a collision shape, a RayCast, an obstacle, a region or a link is used here first
func _made_after(field: Dictionary, e: Dictionary) -> void:
	var shape := PurrLowerShape.holds(field.type)
	var ray := PurrLowerRay.holds(field.type)
	var ground := PurrLowerObstacle.holds(field.type) or PurrLowerTiles.holds(field.type)
	if not shape and not ray and not ground and not field.type in PurrLowerVehicle.WHEEL_TYPES:
		return
	if not firsts.has("wheels"):
		firsts["wheels"] = {"line": e.get("line", 0), "col": e.get("col", 1), "shape": shape, "ray": ray, "ground": field.type if ground else ""}


# The node's own place: its Transform, or its body's for a physics body
func _transform(id: String, e: Dictionary, target: bool) -> Array:
	var map := {}
	if info.get("base", "") == PurrLowerVehicle.BASE:
		var told := PurrLowerVehicle.own_value(self, id)
		if not told.is_empty():
			return told
	if info.get("base", "") in PurrLower.FLAT_BASES:
		return _transform_2d(id, e, target)
	if info.get("base", "") == "SimulatedCharacterBody3D":
		if id == "velocity":
			needs.character3d = 2 if target else maxi(needs.character3d, 1)
			return ["character.velocity", "Vector3"]
		if id in ["linear_velocity", "angular_velocity"]:
			err(e, "PGD0015", "`%s` is only for a RigidBody3D. Move a CharacterBody3D with `velocity` and `move_and_slide()`." % id)
			return ["", ""]
	if info.get("base", "") == "SimulatedIdentity2D":
		map = {"position": ["transform.localPosition.xy", "Vector2"], "global_position": ["transform.position.xy", "Vector2"],
			"scale": ["transform.localScale.xy", "Vector2"]}
	elif body_class:
		map = {"position": ["body.position", "Vector3"], "global_position": ["body.position", "Vector3"],
			"quaternion": ["body.rotation", "Quaternion"], "linear_velocity": ["body.velocity", "Vector3"],
			"angular_velocity": ["body.angularVelocity", "Vector3"], "rewind": ["body.rewind", "bool"]}
		if info.get("base", "") in PurrLower.RIGID_3D:
			map["mass"] = ["body.mass", "float"]
	else:
		map = {"position": ["transform.localPosition", "Vector3"], "global_position": ["transform.position", "Vector3"],
			"quaternion": ["transform.localRotation", "Quaternion"], "scale": ["transform.localScale", "Vector3"]}
	if map.has(id):
		if info.is_empty():
			return []
		if target and not body_class and id in ["position", "quaternion", "rotation", "scale"] and _reparented_keep.has(me()):
			err(e, "PGD0105", "Reparenting overwrites `%s`. Use `reparent(parent, false)` to keep local coordinates." % id)
			return ["", ""]
		needs.xf = 2 if target else maxi(needs.xf, 1)
		if map[id][0].begins_with("transform."):
			_own_place = map[id][0]
		if target and id in ["global_position", "quaternion"] and info.get("base", "") != "SimulatedIdentity2D":
			_lets_go(e)
		return map[id] if target else [PurrLowerPlain.read(self, map[id][0], info.name), map[id][1]]
	if ANGLES.has(id) and not info.is_empty():
		if target:
			err(e, "PGD0015", "Set `%s` on its own line: `%s = ...`." % [id, id])
			return ["", ""]
		needs.xf = maxi(needs.xf, 1)
		return _angles(id, "body.rotation" if body_class else "transform.localRotation", body_class, info.get("base", "") == "SimulatedIdentity2D", _kept_read(e, id), info.name)
	if id in ["transform", "global_transform", "basis", "scale"]:
		err(e, "PGD0015", "Use position or quaternion instead of `%s`.%s" % [id, PurrLowerCarried.scaled_how(info.base) if body_class and id == "scale" else ""])
		return ["", ""]
	return []


# A 2D body's own place, turn and speeds: its Box2D.Body's (a body is in the world, under nothing, so its position is
# its global_position), and a character's velocity its Godot.Character2D's (what move_and_slide moves it by)
func _transform_2d(id: String, e: Dictionary, target: bool) -> Array:
	var map := {"position": ["body.position", "Vector2"], "global_position": ["body.position", "Vector2"],
		"rotation": ["body.angle", "float"], "global_rotation": ["body.angle", "float"], "rewind": ["body.rewind", "bool"]}
	if info.base == "SimulatedCharacterBody2D":
		if id == "velocity":
			needs.character = 2 if target else maxi(needs.character, 1)
			return ["character.velocity", "Vector2"]
		if id in ["linear_velocity", "angular_velocity"]:
			err(e, "PGD0015", "`%s` is only for a RigidBody2D. Move a CharacterBody2D with `velocity` and `move_and_slide()`." % id)
			return ["", ""]
	elif info.base != "SimulatedArea2D":
		map["linear_velocity"] = ["body.velocity", "Vector2"]
		map["angular_velocity"] = ["body.spin", "float"]
	if ANGLES.has(id) and not (target and map.has(id)):
		if target:
			err(e, "PGD0015", "Set `%s` on its own line: `%s = ...`." % [id, id])
			return ["", ""]
		needs.xf = maxi(needs.xf, 1)
		return [_angle_2d(id, "body.angle", _kept_read(e, id, "", "", true)), "float"]
	if map.has(id):
		needs.xf = 2 if target else maxi(needs.xf, 1)
		return map[id]
	if id in ["transform", "global_transform", "scale", "global_scale", "skew"]:
		err(e, "PGD0015", "Use position or rotation (radians) instead of `%s`.%s" % [id, PurrLowerCarried.scaled_how(info.base) if "scale" in id else ""])
		return ["", ""]
	return []


# Another node's place, `other.global_position`, `.position`, `.quaternion`: its body's, or its Transform's, as the
# match has it now (zero once it's gone). Read: _other_assign sets it. [] for a name that isn't one of these.
func _other_place(e: Dictionary, entity: String, name: String, target: bool, type: String) -> Array:
	if _flat_node(type):
		# A 2D node's: its body's (in the world), or its Transform's (Godot.PositionOf2D, AngleOf2D)
		var flat_helper: String = PLACES_2D.get(name, [""])[0]
		if flat_helper == "":
			return []
		if target:
			err(e, "PGD0060", "`%s` of another node is read-only here. Emit a signal and set it in that node's handler." % name)
			return ["", ""]
		if not flat_helper.contains("Global") and flat_helper != "PositionOf2D":
			PurrLowerPlain.note(lower, type)
		lower._helpers_used[flat_helper] = true
		needs.world = maxi(needs.world, 1)
		if ANGLES.has(name):
			var held := _kept_read(e, name, entity, _type_of_place(e), true)
			if held != "":
				entity = _once(e, entity, "Entity", "node")
				held = "world, " + entity
			return [_angle_2d(name, "Godot.%s(world, %s)" % [flat_helper, entity], held), "float"]
		return ["Godot.%s(world, %s)" % [flat_helper, entity], "Vector2"]
	var helper: String = {"global_position": "PositionOf", "position": "LocalPositionOf", "quaternion": "RotationOf"}.get(name, "")
	if ANGLES.has(name) and not target:
		var turned := "GlobalRotationOf" if ANGLES[name][0] else "RotationOf"
		if turned == "RotationOf":
			PurrLowerPlain.note(lower, type)
		lower._helpers_used[turned] = true
		needs.world = maxi(needs.world, 1)
		var held := _kept_read(e, name, entity, _type_of_place(e))
		if held != "":
			entity = _once(e, entity, "Entity", "node")
			held = "world, " + entity
		return _angles(name, "Godot.%s(world, %s)" % [turned, entity], true, false, held)
	if helper == "":
		return []
	if target:
		err(e, "PGD0060", "`%s` of another node is read-only here. Emit a signal and set it in that node's handler." % name)
		return ["", ""]
	if name != "global_position":
		PurrLowerPlain.note(lower, type)
	lower._helpers_used[helper] = true
	needs.world = maxi(needs.world, 1)
	return ["Godot.%s(world, %s)" % [helper, entity], "Quaternion" if name == "quaternion" else "Vector3"]


# Another 2D node's place and angle by Godot's name: [the helper that reads it (Set<helper> sets it), in degrees]
const PLACES_2D := {"position": ["LocalPositionOf2D", false], "global_position": ["PositionOf2D", false],
	"rotation": ["AngleOf2D", false], "rotation_degrees": ["AngleOf2D", true], "global_rotation": ["GlobalAngleOf2D", false],
	"global_rotation_degrees": ["GlobalAngleOf2D", true]}


# Whether another node, of the lowering's type `type`, is a 2D one: by its class, or the game's for a node of none.
# A node's place is its own class's, wherever it's read.
func _flat_node(type: String) -> bool:
	if type.begins_with("Entity:") and lower._classes.has(type.substr(7)):
		return PurrLower.put_flat(lower._classes[type.substr(7)].base)
	return lower.flat_places


# A node's angles, Godot's `rotation` and the ones beside it: whether in the world, and whether in degrees
const ANGLES := PurrLowerAngles.NAMES


# The angles kept of the node a line reads or sets them of (PurrLowerAngles), as packages/godot/angles.purr takes them: ""
# where none are, as they are worked out from how it's turned. `of`: another node, or a system's, of the lowering's type
# `type`, "" for this function's own
func _kept_of(e: Dictionary, of: String, type: String, writes: bool) -> String:
	if not lower.angles.keeps(_angle_keys(e, of, type)):
		return ""
	if of == "":
		needs.angles = 2 if writes else maxi(needs.angles, 1)
		return PurrLowerAngles.OWN
	needs.world = 2 if writes else maxi(needs.world, 1)
	return "world, " + of


func _angle_keys(e: Dictionary, of: String, type: String) -> Array:
	return PurrLowerAngles.keys_of(e, info.get("name", "") if of == "" else "", type)


# ...read, by `id`. Those in the world are always worked out: a 2D body's alone hold what code set till the physics' step
func _kept_read(e: Dictionary, id: String, of := "", type := "", body_2d := false) -> String:
	if ANGLES[id][0] and not body_2d:
		return ""
	lower.angles.read(e, _angle_keys(e, of, type), of == "")
	return _kept_of(e, of, type, false)


# The type of the node that a line reads a place of
func _type_of_place(e: Dictionary) -> String:
	return "" if e.has("angle") or e.get("k", "") != "attr" else str(_quietly(e.obj)[1])


# Godot works a node's angles out anew once the line has run, the same turn left or not. A test's line runs first: what it
# calls does it then
func _lets_go(e: Dictionary, of := "", type := "") -> void:
	if _keeps_angles:
		return
	lower.angles.let_go(_angle_keys(e, of, type), of == "")
	var held := _kept_of(e, of, type, true)
	if held == "":
		return
	var flat := PurrLower.put_flat(info.get("base", "")) if of == "" else _flat_node(type)
	var line := {"text": "Godot.%s(%s);" % ["ForgetAngle" if flat and of != "" else "Forget", held], "line": e.get("line", 0), "beside": true}   # (it says nothing of whether the line is lost)
	var s: Dictionary = _frames[-1].stmts[_frames[-1].at] if not _frames.is_empty() else {}
	var to := _after if s.get("k", "") in ["assign", "expr", "var"] else _ahead
	if to.is_empty() or to[-1].text != line.text:
		to.append(line)


var _keeps_angles := false   # the line being lowered sets the angles themselves


# A 2D node's angle by Godot's name `id`, `now` the one its body or its Transform has
func _angle_2d(id: String, now: String, held: String) -> String:
	if held != "":
		now = "Godot.Wrapped(%s)" % now if ANGLES[id][0] else "Godot.Angle(%s, %s)" % [held, now]
	return "(%s * 57.29577951308232)" % now if ANGLES[id][1] else now


# The angles of a node whose own rotation is the quaternion `q`, read: about x, y and z in Godot's order (its z alone
# for a 2D node). `in_world`: `q` is under parents of its own, which `id` may want undone. `held`: those kept of it.
# `cls`: the class whose code asks for its own
func _angles(id: String, q: String, in_world: bool, flat: bool, held := "", cls := "") -> Array:
	var text: String
	if not ANGLES[id][0] and cls != "":
		q = PurrLowerPlain.read(self, q, cls)
	if ANGLES[id][0] and not in_world:
		if flat:
			text = "Godot.GlobalAngle(%s, transform)" % _parents()
		else:
			q = "Godot.GlobalTurn(%s, transform)" % _parents()
	if text != "":
		pass
	elif flat:
		text = "Godot.Angle(%s, Godot.Angle(%s))" % [held, q] if held != "" else "Godot.Angle(%s)" % [q]
	else:
		text = "Godot.Angles(%s, %s)" % [held, q] if held != "" else "Godot.Euler(%s)" % [q]
	if ANGLES[id][1]:
		text = "(%s * 57.29577951308232)" % text
	return [text, "float" if flat else "Vector3"]


# `rotation = v`, `rotation.y += v`, `other.rotation_degrees.x = v`: the node's quaternion made again from its angles,
# which are kept too where some code reads them back (_kept_of).
func _angles_assign(s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var part := ""
	if t.k == "attr" and t.name in ["x", "y", "z"]:
		part = "." + t.name
		t = t.obj
	var id: String = t.name if t.k == "attr" else (t.id if t.k == "name" else "")
	if not ANGLES.has(id) or (t.k == "name" and (locals.has(id) or renamed.has(id))):
		return false
	var holder: Dictionary = t.obj if t.k == "attr" else {"k": "name", "id": "self"}
	while holder.k == "paren":
		holder = holder.e
	var of: String = holder.id if holder.k == "name" else _gd_text(holder)
	var base: String = sys_params[of].base if sys_params.has(of) else info.get("base", "")
	var other := ""
	var type := ""
	if holder.k != "name":   # `self.wheel`, `wheels[i]`, `(body as Wheel)`
		if not (holder.k in ["attr", "index", "call", "data_raw"] or holder.k == "binary" and holder.op == "as"):
			return false
		type = _quietly(holder)[1]
		if not type.begins_with("Entity") or _flat_node(type) or lower.declaring(type.substr(7), "fields", id) != "":
			return false
		var o := expr(holder)
		other = _once(holder, o[0], o[1], "node") if _has_call(holder) else o[0]
		if _is_me(other):
			other = ""
	elif of != "self" and not sys_params.has(of):
		if not (renamed.has(of) or locals.has(of) or (not info.is_empty() and lower.declaring(info.name, "fields", of) != "")):
			return false
		var o := _name(t.obj, false)
		if not o[1].begins_with("Entity") or _flat_node(o[1]):
			return false
		if not _is_me(o[0]):
			other = o[0]
			type = o[1]
			_note_type(o[0], o[1])
	if other == "" and base in PurrLower.FLAT_BASES:
		return part == "" and _body_angle_assign(s, t, id, sys_params.has(of) or info.is_empty(), pad, out)
	if other == "" and base in ["", "SimulatedComponent"]:
		return false
	var flat: bool = other == "" and base == "SimulatedIdentity2D"
	var q: Array
	var reads := "GlobalRotationOf" if ANGLES[id][0] else "RotationOf"
	var in_world := true
	if other != "":
		if not ANGLES[id][0]:
			PurrLowerPlain.note(lower, type)
		if _reparented_keep.has(other) or _kept.has(other) and _reparented_keep.has(_quietly(_kept[other])[0]):
			err(t, "PGD0105", "Reparenting overwrites `%s.%s`. Use `%s.reparent(parent, false)` to keep local coordinates." % [of, id, of])
			return true
		q = ["Godot.%s(world, %s)" % [reads, other], "Quaternion"]
	elif flat:
		if _reparented_keep.has(me()):
			err(t, "PGD0105", "Reparenting overwrites `%s`. Use `reparent(parent, false)` to keep local coordinates." % id)
			return true
		needs.xf = 2
		q = ["transform.localRotation", "Quaternion"]
		in_world = false
	else:
		var at := {"line": t.line, "col": t.col}
		at.merge({"k": "attr", "obj": t.obj, "name": "quaternion"} if t.k == "attr" else {"k": "name", "id": "quaternion"})
		_keeps_angles = true
		q = expr(at, true)
		_keeps_angles = false
		in_world = q[0] != "transform.localRotation"
	var system: bool = other == "" and (sys_params.has(of) or info.is_empty())
	var held := _kept_set(s, t, id, me() if system else other, type)
	var v := expr(s.value)
	if q[0] == "" or v[0] == "":
		return true
	var number: bool = flat or part != ""
	var scales: bool = s.op in ["*=", "/="] and v[1] in ["int", "float"]
	if not (v[1] in ["int", "float"] if number else v[1] == "Vector3" or scales):
		err(s.value, "PGD0021", "`%s%s` takes a %s. This is a %s." % [id, part, "float" if number else "Vector3", v[1]])
		return true
	var degrees: bool = ANGLES[id][1]
	var value: String = v[0]
	var before := pad
	var after := ""
	if s.op != "=" or part != "":
		var at := "turned_%d_%d" % [t.line, t.col]
		if other != "":
			lower._helpers_used[reads] = true
		before = "%s{ mut var %s = %s; %s%s %s %s; " % [pad, at, _angles(id, q[0], in_world, flat, held, _place_class(t))[0], at, part, s.op, v[0]]
		value = at
		after = " }"
	if degrees:
		value = "(%s) * 0.017453292519943295" % value
	var turn := "quaternion.AxisAngle(float3(0.0, 0.0, 1.0), %s)" % value if flat else "quaternion.Euler(%s)" % value
	if held != "":
		turn = "Godot.Turn(Godot.Faced(%s, %s))" % [held, value] if flat and system else "Godot.Turned(%s, %s)" % [held, value]
	if ANGLES[id][0] and not in_world:
		turn = "Godot.TurnUnder(%s, %s)" % [_parents(), value if flat else turn]
	if other != "":
		var sets := "SetGlobalRotationOf" if ANGLES[id][0] else "SetRotationOf"
		lower._helpers_used[sets] = true
		needs.world = 2
		out.append({"text": "%sGodot.%s(world, %s, %s);%s" % [before, sets, other, turn, after], "line": s.line})
	else:
		out.append({"text": "%s%s;%s" % [before, "%s = %s" % [q[0], turn] if ANGLES[id][0] else PurrLowerPlain.put(self, q[0], turn, _place_class(t)), after], "line": s.line})
	return true


# What a line that sets a node's angles says of them, and those kept of it (_kept_of). In the world they aren't the node's
# own, which Godot works out anew
func _kept_set(s: Dictionary, t: Dictionary, id: String, of: String, type: String) -> String:
	if ANGLES[id][0]:
		_lets_go(t, of, type)
		return ""
	lower.angles.set_by(s, _angle_keys(t, of, type), of == "")
	return _kept_of(t, of, type, true)


# A 2D body's angle set: its body has it, in radians, so `rotation = v` where none is kept is a place set like any other
# (_transform_2d)
func _body_angle_assign(s: Dictionary, t: Dictionary, id: String, system: bool, pad: String, out: Array) -> bool:
	var held := _kept_set(s, t, id, me() if system else "", "")
	if held == "" and not ANGLES[id][1]:
		return false
	var at := {"line": t.line, "col": t.col}
	at.merge({"k": "attr", "obj": t.obj, "name": "rotation"} if t.k == "attr" else {"k": "name", "id": "rotation"})
	var place := expr(at, true)
	var v := expr(s.value)
	if place[0] == "" or v[0] == "":
		return true
	if not v[1] in ["int", "float"]:
		err(s.value, "PGD0021", "`%s` takes a float. This is a %s." % [id, v[1]])
		return true
	var value: String = v[0]
	if s.op != "=":
		value = "%s %s (%s)" % [_angle_2d(id, place[0], held), s.op.substr(0, s.op.length() - 1), v[0]]
	if ANGLES[id][1]:
		value = "(%s) * 0.017453292519943295" % value
	if held != "":
		value = "Godot.Faced(%s, %s)" % [held, value]
	out.append({"text": "%s%s = %s;" % [pad, place[0], value], "line": s.line})
	return true


const AXES := {"x": "float3(1.0, 0.0, 0.0)", "y": "float3(0.0, 1.0, 0.0)", "z": "float3(0.0, 0.0, 1.0)"}


# The node a basis or a transform is of, as an expression of its place: `name` under what `e` names. {} where it has none
func _place_under(e: Dictionary, name: String) -> Dictionary:
	var at := {"line": e.line, "col": e.col}
	if e.k == "name" and not locals.has(e.id) and not renamed.has(e.id) and not info.get("fields", {}).has(e.id):
		at.merge({"k": "name", "id": name})
	elif e.k == "attr":
		at.merge({"k": "attr", "obj": e.obj, "name": name})
	else:
		return {}
	return at


# `transform` or `global_transform`, this node's or another's: {"global": whether in the world}, or {}
func _is_transform(e: Dictionary) -> Dictionary:
	var id: String = e.name if e.k == "attr" else (e.id if e.k == "name" else "")
	if lower.flat or not id in ["transform", "global_transform"] or _place_under(e, "quaternion").is_empty():
		return {}
	return {"global": id == "global_transform"}


# A vector turned (and scaled) by a node's basis, as Godot's `basis * v` is: `basis`, `global_basis`, and a transform's
# `basis`, this node's or another's. [] where `e` is none of these. `v` "" is for its rotation, a Quaternion
func _basis(e: Dictionary, v: String) -> Array:
	var id: String = e.name if e.k == "attr" else (e.id if e.k == "name" else "")
	if lower.flat or not id in ["basis", "global_basis"]:
		return []
	var of := e
	var global: bool = id == "global_basis"
	if e.k == "attr":
		var through := _is_transform(e.obj)
		if not through.is_empty():
			if global:
				return []
			of = e.obj
			global = through.global
	var place := _place_under(of, "quaternion")
	if place.is_empty() or (place.k == "name" and info.is_empty() and sys_params.is_empty()):
		return []
	var other := ""
	if place.k == "attr" and not (place.obj.k == "name" and (place.obj.id == "self" or sys_params.has(place.obj.id))):
		other = "%s.entity" % place.obj.id if place.obj.k == "name" and str(locals.get(place.obj.id, "")).begins_with("Row:") else ""
		if other == "":
			var o := expr(place.obj)
			if o[0] == "" or not o[1].begins_with("Entity"):
				return []
			other = o[0]
	if other != "":
		needs.world = maxi(needs.world, 1)
		var helper: String = ("GlobalRotationOf" if global else "RotationOf") if v == "" else ("GlobalBasisOf" if global else "BasisOf")
		lower._helpers_used[helper] = true
		if not global:
			PurrLowerPlain.note(lower, expr(place.obj)[1] if not str(locals.get(place.obj.get("id", ""), "")).begins_with("Row:") else "")
		if v == "":
			return ["Godot.%s(world, %s)" % [helper, other], "Quaternion"]
		return ["Godot.%s(world, %s, %s)" % [helper, other, v], "Vector3"]
	if info.get("base", "") in ["SimulatedIdentity2D", "SimulatedComponent"]:
		return []
	var was_in_world := in_world
	in_world = in_world or global
	var q := expr(place)
	var grown := PurrLowerPlain.read(self, "transform.localScale", _place_class(place)) if q[0].contains("transform") else ""
	in_world = was_in_world
	if q[1] != "Quaternion":
		return ["", ""]
	var own := grown != ""   # Else its body's, which is in the world and has no scale
	if v == "":
		return ["Godot.GlobalTurn(%s, transform)" % _parents() if own and global else q[0], "Quaternion"]
	var scaled := "(%s * %s)" % [grown, v]
	for axis: String in AXES:
		if v == AXES[axis]:
			scaled = v.replace("1.0", "%s.%s" % [grown, axis]).replace("0.0", "0")
	var text := "(%s * %s)" % [q[0], scaled if own else v]
	if own and global:
		lower._helpers_used["Above"] = true
		needs.world = maxi(needs.world, 1)
		text = "Godot.Above(world, %s, %s)" % [me(), text]
	return [text, "Vector3"]


# `basis * v`, and `transform * v`, a point under the node. [] where the left side is neither
func _placed(e: Dictionary) -> Array:
	var moves := _is_transform(e.l)
	if moves.is_empty() and not (e.l.k in ["name", "attr"] and (e.l.id if e.l.k == "name" else e.l.name) in ["basis", "global_basis"]):
		return []
	var began := _ahead.size()
	var backs := _backs_so_far()
	var l := _place_once(e.l)
	var of := l
	if not moves.is_empty():
		of = {"k": "attr", "obj": l, "name": "basis", "line": l.line, "col": l.col}
	var v := expr(e.r)
	if v[0] == "":
		return ["", ""]
	var turned := _basis(of, v[0] if e.r.k in ["name", "num", "call", "paren"] else "(%s)" % v[0]) if v[1] == "Vector3" else []
	if turned.is_empty():   # (another product: both sides are worked out again, so they run nothing here)
		_ahead.resize(began)
		_put_backs = backs
		return []
	if turned[0] == "" or moves.is_empty():
		return turned
	var from := expr(_place_under(l, "global_position" if moves.global else "position"))
	return ["(%s + %s)" % [from[0], turned[0]], "Vector3"] if from[0] != "" else ["", ""]


# A node's `transform` or `basis` whose node is worked out once, as `list.pop_front().transform` is read a part at a time.
# (A field of an object's may be named so too: that's read as it is)
func _place_once(e: Dictionary) -> Dictionary:
	if e.k != "attr" or not _has_call(e.obj):
		return e
	if not _is_transform(e.obj).is_empty():   # `list.pop_front().transform.basis`
		return e.merged({"obj": _place_once(e.obj)}, true)
	if not _quietly(e.obj)[1].begins_with("Entity"):
		return e
	var o := expr(e.obj)
	return e.merged({"obj": _raw(e.obj, _once(e.obj, o[0], o[1], "of"), o[1])}, true)


# The player's input where code names it: a tick's, so a function that waits can't have it
func _input_value(e: Dictionary, text: String, type: String, target: bool) -> Array:
	if target:
		err(e, "PGD0117", "`%s` is what the player did, which simulated code only reads. Keep your own copy in a local or a field (`var yaw := %s.yaw`)." % [e.id, e.id])
		return ["", ""]
	var own := type.trim_prefix("Input:")
	if text == lower.input_param(own) and input_self == "":
		if _waits:
			err(e, "PGD0117", "`%s` waits (`await`), and the input is a tick's. Read it in the node's tick and keep what you need in a field." % fname)
			return ["", ""]
		needs.inputs[own] = true
		if not firsts.has("input"):
			firsts["input"] = {"line": e.line, "col": e.col}
	return [text, type]


func _input_field(e: Dictionary, own: String, text: String, name: String, target: bool) -> Array:
	var given := lower.input_named(own)
	if target:
		err(e, "PGD0117", "`%s` is what the player did, which simulated code only reads. Keep your own copy in a local or a field (`var %s := ...`)." % [name, name])
		return ["", ""]
	if given.fields.has(name):
		return ["%s.%s" % [text, name], lower.field_ctx_type(given.fields[name], given.name)]
	if name.begins_with("_"):
		err(e, "PGD0117", "`%s` is this machine's own, as its name starts with `_`: it isn't sent. Remove the underscore to send it with the input." % name)
	else:
		err(e, "PGD0117", "%s has no field `%s`. It has %s." % [given.name, name, ", ".join(given.fields.keys().map(func(n): return "`%s`" % n)) if not given.fields.is_empty() else "none: declare one, e.g. `var yaw := 0.0`"])
	return ["", ""]


# `input.wish(0.5)`: a function of the input's, read from its fields
func _input_call(e: Dictionary, own: String, text: String, name: String) -> Array:
	var given := lower.input_named(own)
	var f := lower._find_func_any(given.name, name)
	if f.is_empty() or f.get("static", false) or name.begins_with("_"):
		err(e, "PGD0117", "%s has no function `%s` simulated code can call. Write `func %s() -> float:` in %s." % [given.name, name, name.lstrip("_"), given.file.get_file()])
		return ["", ""]
	if not f.read:
		var why: Dictionary = f.get("problem", {"message": "It can't be read."})
		err(e, "PGD0117", "Simulated code calls `%s.%s`, which the match can't run (%s line %d: %s)" % [given.name, name, given.file.get_file(), why.get("line", f.line), why.message])
		return ["", ""]
	if not _takes(e, f):
		return ["", ""]
	if not given.called.has(name):
		given.called[name] = {"file": lower._file, "line": e.line, "col": e.col}
	var texts := PackedStringArray([text])
	for i in e.args.size():
		var r := expr(e.args[i])
		if r[0] == "":
			return ["", ""]
		texts.append(_kept_as(r, lower.param_ctx_type(given.name, name, i, f.params[i].type)))
	texts.append_array(_defaults(e, f, given.name))
	return ["%s_%s(%s)" % [given.name, name, ", ".join(texts)], lower.ret_ctx_type(given.name, name, f.ret) if f.ret != "" else "void"]


# Whether `e` is a field that holds the PurrCar right under this node, `@onready var car: PurrCar = $PurrCar`: its fields
# are on this node's own entity, so they're read and set as an ancestor's are, with no look through the World
func _own_pedals(e: Dictionary) -> bool:
	if e.k != "name" or info.is_empty() or locals.has(e.id) or renamed.has(e.id) or sys_params.has(e.id):
		return false
	var owner := lower.declaring(info.name, "fields", e.id)
	return owner != "" and PurrLowerVehicle.holds_own_pedals(lower._classes[owner].fields[e.id])


func _attr(e: Dictionary, target: bool) -> Array:
	var obj: Dictionary = e.obj
	var name: String = e.name
	if _own_pedals(obj) and lower._classes[PurrLowerVehicle.PEDALS].fields.has(name):
		var cls := PurrLowerVehicle.PEDALS
		needs.parents[cls] = 2 if target else maxi(needs.parents.get(cls, 0), 1)
		return ["%s.%s" % [PurrLower._comp_name(cls), name], lower.field_ctx_type(lower._classes[cls].fields[name], cls)]
	if obj.k == "name" and (str(locals.get(obj.id, "")).begins_with("Input:") or (obj.id == "self" and input_self != "")):
		var held := _name(obj, false)
		return _input_field(e, held[1].trim_prefix("Input:"), held[0], name, target) if held[0] != "" else held
	var mode := PurrLowerOff.constant(self, e)
	if not mode.is_empty():
		return mode
	# Which scene the match has: get_tree().current_scene's path and name
	if obj.k == "attr" and obj.name == "current_scene" and is_get_tree(obj.obj):
		return _scene_read(e, name, target)
	if name == "current_scene" and is_get_tree(obj):
		err(e, "PGD0112", "`get_tree().current_scene` is this machine's node of the scene, which simulated code doesn't hold. Read which scene the match has with `get_tree().current_scene.scene_file_path` or `.name`, find its nodes with `Simulated.find_all(Type)`, and add one to it with `add_child`.")
		return ["", ""]
	if name in ["x", "y", "z"]:
		# A basis's columns: the node's own axes, scaled where it isn't a body
		var axis := _basis(obj, AXES[name])
		if not axis.is_empty():
			if target:
				err(e, "PGD0028", "`basis.%s` is read-only in simulated code. Set `quaternion`." % name)
				return ["", ""]
			return axis
	elif name == "origin":
		var moves := _is_transform(obj)
		if not moves.is_empty():
			return expr(_place_under(obj, "global_position" if moves.global else "position"), target)
	if obj.k == "name" and sys_params.has(obj.id):
		if sys_params[obj.id].cls != "" and lower.has_property(sys_params[obj.id].cls, name):
			return _property_read(e, name, _getter_of(e), target)
		return _sys_param_attr(e, obj.id, name, target)
	if obj.k == "name" and _spawns.has(obj.id) and not _spawns[obj.id].made and not target:
		# What it was given so far, before it's added
		var sp: Dictionary = _spawns[obj.id]
		if sp.asked.any(func(asked: Dictionary) -> bool: return is_same(asked, e)):
			return _name(obj, false)   # (said)
		if name in ["position", "global_position"]:
			return [sp.position, "Vector2" if sp.flat else "Vector3"]
		if (name in ["rotation", "global_rotation"]) if sp.flat else name == "quaternion":
			return [sp.rotation, "float" if sp.flat else "Quaternion"]
		if lower._classes[sp.cls].fields.has(name):
			return ["%s.%s" % [obj.id, name], lower.field_ctx_type(lower._classes[sp.cls].fields[name], sp.cls)]
	if obj.k == "name" and obj.id == "self":
		return _name({"k": "name", "id": name, "own": true, "line": e.line, "col": e.col}, target)
	# Match clock: delta_time, fixed_delta_time, time, fixed_time, unscaled_delta_time, unscaled_time, time_scale, tick, dt, t,
	# time_since_level_load
	if obj.k == "name" and obj.id == "Match" and not locals.has("Match"):
		match name:
			"time_scale":
				if target:
					err(e, "PGD0100", "Set `Match.time_scale` with a plain assignment: `Match.time_scale = 0.5`.")
					return ["", ""]
				needs.time_scale = maxi(needs.time_scale, 1)
				return ["timeScale.value", "float"]
			"delta_time":
				if target:
					err(e, "PGD0100", "`Match.delta_time` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.delta", "float"]
			"fixed_delta_time", "dt":
				if target:
					err(e, "PGD0100", "`Match.%s` is read-only. Only `Match.time_scale` can be set." % name)
					return ["", ""]
				needs.time = true
				return ["time.dt", "float"]
			"time":
				if target:
					err(e, "PGD0100", "`Match.time` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.now", "float"]
			"time_since_level_load":
				# The match's time since it last changed scene (Unity's Match.timeSinceLevelLoad): its time now less the
				# time SceneLoads keeps of the change, handed down as the scene's path is (_scene_read)
				if target:
					err(e, "PGD0100", "`Match.time_since_level_load` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				lower.levels_used = true
				needs.statics[PurrLower.SCENES] = maxi(needs.statics.get(PurrLower.SCENES, 0), 1)
				return ["(time.now - sceneLoads.loadedAt)", "float"]
			"fixed_time":
				if target:
					err(e, "PGD0100", "`Match.fixed_time` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.stepNow", "float"]
			"t":
				if target:
					err(e, "PGD0100", "`Match.t` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.t", "float"]
			"unscaled_delta_time":
				if target:
					err(e, "PGD0100", "`Match.unscaled_delta_time` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.dt", "float"]
			"unscaled_time":
				if target:
					err(e, "PGD0100", "`Match.unscaled_time` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.t", "float"]
			"tick":
				if target:
					err(e, "PGD0100", "`Match.tick` is read-only. Only `Match.time_scale` can be set.")
					return ["", ""]
				needs.time = true
				return ["time.tick", "int"]
			_:
				err(e, "PGD0100", "Unknown member `Match.%s`. Check the spelling or use `Match.time`, `delta_time` or `tick`." % name)
				return ["", ""]
	if obj.k == "name" and obj.id == "Session" and not locals.has("Session"):
		err(e, "PGD0100", "Read `Session.%s` in a view or `_process`. Connections are local." % name, "Session." + name)
		return ["", ""]
	if obj.k == "name" and obj.id == "Audience" and not locals.has("Audience"):
		if name == "all":
			return ["Audience.All", "Audience"]
		if name == "none":
			return ["Audience.None", "Audience"]
		err(e, "PGD0022", "`Audience` has no such constant. Use `all`, `none`, `only(player)` or `from(players)`.")
		return ["", ""]
	if obj.k == "name" and obj.id == "Chunks" and not locals.has("Chunks"):
		if name == "size" or name == "linger":
			lower.uses_chunks = true
			needs.chunks_streaming = 2 if target else maxi(needs.chunks_streaming, 1)
			return ["chunksStreaming." + name, "float" if name == "size" else "int"]
	var of_all := lower.shared_world_signal(_dotted(e)) if not lower.shared_events.is_empty() else ""
	if of_all != "":   # a .purr file's event, `Duel.hit`: the whole match's
		return ["", "WorldSignal:" + of_all]
	# An events autoload's signal (`Events.round_over`, the script extends SimulatedEvents): the whole match's
	if obj.k == "name" and not locals.has(obj.id) and lower._autoloads.has(obj.id):
		if lower._signals.get(name, {}).get("world", "") == obj.id:
			return ["", "WorldSignal:" + name]
		err(e, "PGD0083", "`%s.%s` isn't a signal of %s. Simulated code can only emit signals on an events autoload: `%s.<signal>.emit(...)`." % [obj.id, name, obj.id, obj.id])
		return ["", ""]
	if obj.k == "name" and obj.id in ["Vector3", "Vector2", "Vector3i", "Vector2i"] and not locals.has(obj.id):
		var three: bool = obj.id.begins_with("Vector3")
		var is_int: bool = obj.id.ends_with("i")
		var c := {"ZERO": "0, 0, 0", "ONE": "1, 1, 1", "UP": "0, 1, 0", "DOWN": "0, -1, 0", "LEFT": "-1, 0, 0",
			"RIGHT": "1, 0, 0", "FORWARD": "0, 0, -1", "BACK": "0, 0, 1"} if three else \
			{"ZERO": "0, 0", "ONE": "1, 1", "UP": "0, -1", "DOWN": "0, 1", "LEFT": "-1, 0", "RIGHT": "1, 0"}
		if c.has(name):
			return ["%s%d(%s)" % ["int" if is_int else "float", 3 if three else 2, c[name]], obj.id]
		var axis := ["AXIS_X", "AXIS_Y", "AXIS_Z"].find(name)   # What `max_axis_index()` gives
		if axis >= 0 and (three or axis < 2):
			return [str(axis), "int"]
		if name == "INF" and not is_int:   # Its parts are `INF`
			var far := PurrLower._float(INF)
			return ["float3(%s, %s, %s)" % [far, far, far] if three else "float2(%s, %s)" % [far, far], obj.id]
	if obj.k == "name" and obj.id == "Color" and not locals.has("Color"):   # `Color.RED`: Godot's own number for it
		var named := Color.from_string(name, Color(-1, -1, -1, -1))
		if named.r >= 0.0 and name == name.to_upper():
			return _color_text(named)
		err(e, "PGD0022", "`Color` has no constant `%s`. Write its parts: `Color(1.0, 0.5, 0.0)`." % name)
		return ["", ""]
	if obj.k == "name" and obj.id == "Quaternion" and name == "IDENTITY":
		return ["quaternion.identity", "Quaternion"]
	if obj.k == "name" and not locals.has(obj.id):
		var of_class := PurrLowerTiles.constant(obj.id, name)
		if not of_class.is_empty():
			return of_class
	# GDScript enum member read: `EnumName.MEMBER` (in this class or ancestor) or `ClassName.EnumName.MEMBER`
	if obj.k == "name" and not locals.has(obj.id):
		var ek := lower.resolve_enum(obj.id, _ctx_cls())
		if ek != "":
			if target:
				err(e, "PGD0031", "`%s.%s` is an enum value and can't be set." % [obj.id, name])
				return ["", ""]
			var einfo: Dictionary = lower._enums[ek]
			if einfo.members.has(name):
				return ["%s.%s" % [einfo.purr, PurrLower.member_of(einfo, name)], "Enum:" + ek]
			err(e, "PGD0022", "Enum `%s` has no member `%s`." % [obj.id, name])
			return ["", ""]
	if obj.k == "attr":
		var qek := _dotted(obj)   # (a shared package's has a namespace before it: `Combat.Rules.Zone`)
		if lower._enums.has(qek):
			if target:
				err(e, "PGD0031", "`%s.%s` is an enum value and can't be set." % [qek, name])
				return ["", ""]
			var einfo: Dictionary = lower._enums[qek]
			if einfo.members.has(name):
				return ["%s.%s" % [einfo.purr, PurrLower.member_of(einfo, name)], "Enum:" + qek]
			err(e, "PGD0022", "Enum `%s` has no member `%s`." % [qek, name])
			return ["", ""]
	# Another script's const or simulated static var, `Target.SWAY` / `Coin.collected`
	if obj.k == "name" and not locals.has(obj.id) and (lower._classes.has(obj.id) or lower._systems.has(obj.id) or lower.is_input(obj.id)):
		var k := _const(obj.id, name)
		if not k.is_empty():
			if target:
				err(e, "PGD0031", "`%s.%s` is a constant and can't be set." % [obj.id, name])
				return ["", ""]
			return k
		if lower._classes.has(obj.id):
			if lower._behavior_trees.has("%s.%s" % [obj.id, name]):
				return ["", "BehaviorTree:%s.%s" % [obj.id, name]]
			var st_cls := lower.declaring(obj.id, "statics", name)
			if st_cls != "":
				if target:
					if lower._classes[st_cls].statics[name].get("in_match", false):
						err(e, "PGD0031", "`%s.%s` is a constant and can't be changed. Change a copy: `var mine := %s.%s.duplicate()`." % [obj.id, name, obj.id, name])
						return ["", ""]
					lower.statics_set["%s.%s" % [st_cls, name]] = true
				needs.statics[st_cls] = 2 if target else maxi(needs.statics.get(st_cls, 0), 1)
				return ["%sStatics.%s" % [PurrLower._comp_name(st_cls), name], lower.field_ctx_type(lower._classes[st_cls].statics[name], st_cls)]
			if lower._classes[obj.id].local_statics.has(name):
				err(e, "PGD0074", "`%s.%s` is local. Use it in a view or remove the leading underscore." % [obj.id, name], name)
				return ["", ""]
	if obj.k == "name" and locals.get(obj.id, "") == "Ray":
		if target:
			err(e, "PGD0079", "A ray hit is read-only.")
			return ["", ""]
		return _ray_field(e, obj.id, name)
	# What a shape overlapped, `for r in hits: r.collider`: the entity itself
	if obj.k == "name" and locals.get(obj.id, "") == "ShapeHit":
		return _shape_hit_field(e, obj.id, name, target)
	if obj.k == "name" and obj.id == "NavigationPathQueryResult3D" and PurrLowerAgent.SEGMENTS.has(name):
		return [str(PurrLowerAgent.SEGMENTS[name]), "int"]
	if PurrLowerAgent.tells(self, obj):
		return PurrLowerAgent.detail(self, e, target)
	# A node found by Simulated.find_all: its fields read, its signals emitted
	if obj.k == "name" and str(locals.get(obj.id, "")).begins_with("Row:"):
		var cls: String = locals[obj.id].substr(4)
		var ci: Dictionary = lower._classes[cls]
		if name == "owner_id":
			if target:
				err(e, "PGD0100", "`owner_id` is read-only. Call `give_ownership(player)` or `remove_ownership()`.")
				return ["", ""]
			needs.world = maxi(needs.world, 1)
			lower._helpers_used["OwnerOf"] = true
			return ["Godot.OwnerOf(world, %s.entity)" % obj.id, "PlayerID"]
		if _asks_owner(name, cls):
			err(e, "PGD0100", "Read `%s` in a view. Compare `owner_id` in simulated code." % name, name)
			return ["", ""]
		if name == "process_mode":
			return PurrLowerOff.read(self, e, [obj.id + ".entity", "Entity:" + cls], target)
		var row_hears := PurrLowerMonitoring.read(self, e, [obj.id + ".entity", "Entity:" + cls], name, target)
		if not row_hears.is_empty():
			return row_hears
		var row_place := _other_place(e, obj.id + ".entity", name, target, "Entity:" + cls)
		if not row_place.is_empty():
			return row_place
		if lower.has_property(cls, name):
			return _property_read(e, name, _getter_of(e), target)
		if ci.fields.has(name) and not (target and _editing == {"line": e.line, "col": e.col, "name": name}):
			if target:
				err(e, "PGD0059", "`%s.%s` is read-only here. Emit a signal and change the field in that node's handler." % [obj.id, name])
				return ["", ""]
			needs.queries[cls] = true   # as the node holds it now, whatever the loop changed
			return ["%s.%s.%s" % [obj.id, PurrLower._comp_name(cls), name], lower.field_ctx_type(ci.fields[name], cls)]
		var owner := lower.declaring(cls, "fields", name)
		if owner != "" and not target:
			# A field its class inherits: the ancestor's component, through the World
			needs.world = maxi(needs.world, 1)
			return ["world.Get<%s>(%s.entity).%s" % [owner, obj.id, name], lower.field_ctx_type(lower._classes[owner].fields[name], owner)]
	var o := expr(obj, target and not _quietly(obj)[1].begins_with("Entity"))   # (what's set is another node's, and this only names that)
	if o[1] == "":
		return ["", ""]
	if o[1].begins_with("Entity:") and lower.has_property(o[1].substr(7), name):
		return _property_read(e, name, _getter_of(e), target)
	if o[1].begins_with("Vector") and name in ["x", "y", "z", "w"]:
		return ["%s.%s" % [o[0], name], "int" if o[1].ends_with("i") else "float"]
	if o[1] == "Color" and name in ["r", "g", "b", "a"]:
		return ["%s.%s" % [o[0], name], "float"]
	if PurrLowerRects.TYPES.has(o[1]):
		var part := PurrLowerRects.member(o, name)
		if not part.is_empty():
			return part
	if o[1] == "Quaternion" and name in ["x", "y", "z", "w"]:
		return ["%s.value.%s" % [o[0], name], "float"]
	var of_resource := lower.resources.attr(self, e, o, name, target)
	if not of_resource.is_empty():
		return of_resource
	if lower.shared_types.has(o[1]) and lower.shared_types[o[1]].fields.has(name):
		return [o[0] + "." + name, lower.shared_types[o[1]].fields[name]]
	if o[1] == "Geometry.Mesh":
		var gm := {"vertices": "Array[Vector3]", "normals": "Array[Vector3]", "tangents": "Array[Vector4]",
			"uvs": "Array[Vector2]", "indices": "Array[int]"}
		if gm.has(name):
			return ["%s.%s" % [o[0], name], gm[name]]
	if o[1] == "Geometry.Bounds":
		var gb := {"min": "Vector3", "max": "Vector3", "empty": "bool"}
		if gb.has(name):
			return ["%s.%s" % [o[0], name], gb[name]]
	if o[1] == "Navigation.NavMesh":
		var nm := {"vertices": "Array[Vector3]", "indices": "Array[int]", "areas": "Array[int]", "costs": "Array[float]", "built": "bool"}
		if nm.has(name):
			return ["%s.%s" % [o[0], name], nm[name]]
	if PurrLowerObstacle.VALUES.has(o[1]):
		var of_shape := PurrLowerObstacle.of_value(o, name)
		if not of_shape.is_empty():
			return of_shape
	if o[1] == "Navigation.Hit":
		if name == "hit":
			return ["%s.hit" % o[0], "bool"]
		if name == "point":
			return ["%s.point" % o[0], "Vector3"]
	if o[1] == "Navigation.NearestPoint":
		if name == "found":
			return ["%s.found" % o[0], "bool"]
		if name == "triangle":
			return ["%s.triangle" % o[0], "int"]
		if name == "point":
			return ["%s.point" % o[0], "Vector3"]
	if o[1] == "PlayerCamera":
		return _player_camera_attr(e, o[0], name, target)
	if o[1] == "TrackedTransform":
		return _tracked_attr(e, o[0], name, target)
	if o[1] == "PurrAnimator":
		return _animator_attr(e, o[0], name, target)
	if o[1] == PurrLowerAgent.TYPE:
		return PurrLowerAgent.read(self, e, o[0], name, target)
	var of_tiles := PurrLowerTiles.read(self, e, o, name, target)
	if not of_tiles.is_empty():
		return of_tiles
	if o[1] == "PurrAnimatorStateInfo":
		return _animator_state_attr(e, o[0], name, target)
	if o[1] == "PurrAnimatorTransitionInfo":
		return _animator_transition_attr(e, o[0], name, target)
	if o[1] == "Chunks.Chunk":
		lower.uses_chunks = true
		match name:
			"at": return ["%s.at" % o[0], "Vector3i"]
			"dimension": return ["%s.dimension" % o[0], "int"]
			"group": return ["%s.group" % o[0], "VisibilityGroup"]
			"audience": return ["%s.audience" % o[0], "Audience"]
			"seen": return ["%s.seen" % o[0], "int"]
			"unloading": return ["%s.unloading" % o[0], "bool"]
			"center":
				needs.chunks_streaming = maxi(needs.chunks_streaming, 1)
				return ["((float3(%s.at) + float3(0.5)) * chunksStreaming.size)" % o[0], "Vector3"]
			"key":
				return ["Chunks.Key(%s)" % o[0], "String"]
	if o[1].begins_with("Entity"):
		if name == "owner_id":
			if target:
				err(e, "PGD0100", "`owner_id` is read-only. Call `give_ownership(player)` or `remove_ownership()`.")
				return ["", ""]
			needs.world = maxi(needs.world, 1)
			lower._helpers_used["OwnerOf"] = true
			return ["Godot.OwnerOf(world, %s)" % o[0], "PlayerID"]
		if _asks_owner(name, o[1].substr(7) if o[1].begins_with("Entity:") else ""):
			err(e, "PGD0100", "Read `%s` in a view. Compare `owner_id` in simulated code." % name, name)
			return ["", ""]
		var of_car := PurrLowerVehicle.read(self, e, o, name, target)
		if not of_car.is_empty():
			return of_car
		var of_shape := PurrLowerShape.read(self, e, o, name)
		if not of_shape.is_empty():
			return of_shape
		var of_ray := PurrLowerRay.read(self, e, o, name)
		if not of_ray.is_empty():
			return of_ray
		var of_ground := PurrLowerObstacle.read(self, e, o, name)
		if not of_ground.is_empty():
			return of_ground
		if name == "process_mode":
			return PurrLowerOff.read(self, e, o, target)
		var hears := PurrLowerMonitoring.read(self, e, o, name, target)
		if not hears.is_empty():
			return hears
		var sent := lower.shared_signal(o[1].substr(7), name) if o[1].begins_with("Entity:") else ""
		if sent != "":
			return [o[0], "Signal:" + sent]
		if lower._signals.get(name, {}).has("world"):
			err(e, "PGD0083", "`%s` is a signal of %s. Emit it with `%s.%s.emit(...)`." % [name, lower._signals[name].world, lower._signals[name].world, name])
			return ["", ""]
		if lower._signals.has(name):
			return [o[0], "Signal:" + name]
		var place := _other_place(e, o[0], name, target, o[1])
		if not place.is_empty():
			return place
		var of_body := _other_body(o[1], name)
		if not of_body.is_empty() and not target:
			needs.world = maxi(needs.world, 1)
			if of_body[2] == "Transform":
				lower.note_place(o[1].substr(7), e, info.get("file", ""), true)
				PurrLowerPlain.note(lower, o[1])
				if not lower.plain.is_empty():
					var grown := "ScaleOf2D" if of_body.size() > 3 else "ScaleOf"
					lower._helpers_used[grown] = true
					return ["Godot.%s(world, %s)" % [grown, o[0]], of_body[1]]
			return ["world.Get<%s>(%s).%s%s" % [of_body[2], o[0], of_body[0], ".xy" if of_body.size() > 3 else ""], of_body[1]]
		var of_layers := _other_layer(o[1], name)
		if of_layers != "" and not target:
			needs.world = maxi(needs.world, 1)
			lower._helpers_used["Layers"] = true
			return ["int(world.Get<Godot.Layers>(%s).%s)" % [o[0], of_layers], "int"]
		# Another node of a simulated class: its field as the match has it (its class's default when it's gone)
		var other: String = o[1].substr(7) if o[1].begins_with("Entity:") and PurrLower.moving_body(o[1].substr(7)) == "" else ""
		var owner := lower.declaring(other, "fields", name)   # its class or the ancestor that declares it
		if owner != "":
			var its := lower.field_ctx_type(lower._classes[owner].fields[name], owner)
			if target and _editing == {"line": e.line, "col": e.col, "name": name}:
				return ["edited." + name, its]
			if not target:
				needs.world = maxi(needs.world, 1)
				return ["world.Get<%s>(%s).%s" % [owner, o[0], name], its]
			# `other.bag.pop_back()` in a line that reads what it gives: taken out, changed and put back
			needs.world = 2
			var of := _once(e.obj, o[0], o[1], "of")
			var taken := _named_once("out__%d_%d_%d" % [e.line, e.col, _ahead.size()])
			var take := {"text": "mut %s %s = world.Get<%s>(%s).%s;" % [lower.purr_of_ctx(its), taken, owner, of, name], "line": e.line}
			_ahead.append(take)
			_put_backs.back().append({"take": take, "back": "world.Edit<%s>(%s, edited) { edited.%s = %s; }" % [owner, of, name, taken]})
			return [taken, its]
		if other == "" and e.has("obj") and PurrLowerAgent.godots(_gd_text(e.obj)) != "":
			err(e, PurrLowerAgent.CODE, PurrLowerAgent.godots(_gd_text(e.obj)))
		elif other == "":
			err(e, "PGD0060", "Can't read `%s` without the node's class. Write `(node as Target).%s` or type the variable (`var t: Target`)." % [name, name], _godots(name))
		elif not _without(e, other + "." + name):
			err(e, "PGD0060", "%s has no simulated field `%s`. Fields starting with `_` are local." % [other, name])
		return ["", ""]
	if o[1] in ["Vector2", "Vector3", "Vector4", "Vector2i", "Vector3i", "Vector4i"] and name.length() > 1 and RegEx.create_from_string("^[xyzw]+$").search(name) != null:
		# A swizzle, which GDScript itself doesn't have (Godot says "Invalid access to property")
		var held := _gd_text(e.obj) if e.has("obj") else "v"
		var parts := []
		for c in name:
			parts.append("%s.%s" % [held, c])
		var kind := "Vector%d" % mini(name.length(), 4)
		err(e, "PGD0019", "GDScript has no `.%s` on a %s. Write `%s(%s)` to read it, or set one axis at a time (`%s.%s = ...`)." % [name, o[1], kind, ", ".join(parts), held, name[0]])
		return ["", ""]
	if lower.outside.has(o[1]):
		err(e, "PGD0123", lower.outside_said(o[1]))
		return ["", ""]
	if _without(e, o[1] + "." + name):
		return ["", ""]
	err(e, "PGD0019", "`%s` of a %s isn't supported." % [name, o[1]])
	return ["", ""]


const MATH := {"abs": "Abs", "absf": "Abs", "absi": "Abs", "sign": "Sign", "signf": "Sign", "signi": "Sign",
	"min": "Min", "minf": "Min", "mini": "Min", "max": "Max", "maxf": "Max", "maxi": "Max", "clamp": "Clamp",
	"clampf": "Clamp", "clampi": "Clamp", "floor": "Floor", "floorf": "Floor", "ceil": "Ceil", "ceilf": "Ceil",
	"sqrt": "Sqrt", "sin": "Sin", "cos": "Cos", "tan": "Tan",
	"atan": "Atan", "atan2": "Atan2", "pow": "Pow", "exp": "Exp", "log": "Log", "lerp": "Lerp",
	"lerpf": "Lerp", "move_toward": "MoveTowards", "deg_to_rad": "Radians", "rad_to_deg": "Degrees", "smoothstep": "SmoothStep"}
const VECTOR_METHODS := {"length": ["Length", "float"], "length_squared": ["LengthSq", "float"],
	"normalized": ["Normalize", ""], "dot": ["Dot", "float"], "cross": ["Cross", ""],
	"distance_to": ["Distance", "float"], "distance_squared_to": ["DistanceSq", "float"], "lerp": ["Lerp", ""],
	"move_toward": ["MoveTowards", ""], "abs": ["Abs", ""], "floor": ["Floor", ""], "ceil": ["Ceil", ""], "bounce": ["Reflect", ""]}


## SceneTree's calls that change the scene: in simulated code the match's
const SCENE_CHANGES := ["change_scene_to_file", "change_scene_to_packed", "reload_current_scene"]


## The name of the SceneTree call `e` is, `get_tree().change_scene_to_file(...)` and its kin (or `self.get_tree()`'s),
## "" for any other expression
static func scene_change_of(e: Dictionary) -> String:
	if e.get("k", "") != "call" or e.callee.k != "attr" or not e.callee.name in SCENE_CHANGES:
		return ""
	var tree: Dictionary = e.callee.obj
	if tree.k != "call" or not tree.args.is_empty():
		return ""
	if (tree.callee.k == "name" and tree.callee.id == "get_tree") or \
			(tree.callee.k == "attr" and tree.callee.name == "get_tree" and tree.callee.obj.k == "name" and tree.callee.obj.id == "self"):
		return e.callee.name
	return ""


# `get_tree().change_scene_to_file(path)`, `change_scene_to_packed(scene)`, `reload_current_scene()`: the match's,
# sent to the world and done at the end of the tick, on every machine (SceneLoads, PurrLower._levels)
func _scene_change(e: Dictionary, change: String) -> Array:
	if change == "reload_current_scene":
		if not e.args.is_empty():
			err(e, "PGD0112", "`reload_current_scene()` takes nothing: `get_tree().reload_current_scene()`.")
			return ["", ""]
		lower.levels_used = true
		return ["SceneLoads.Again()", "void"]
	if e.args.size() != 1:
		err(e, "PGD0112", "`%s` takes one scene: `get_tree().%s(%s)`." % [change, change,
			"\"res://level_2.tscn\"" if change == "change_scene_to_file" else "preload(\"res://level_2.tscn\")"])
		return ["", ""]
	var arg: Dictionary = e.args[0]
	if change == "change_scene_to_file":
		if arg.k == "str":
			var k := lower.level_of(str(arg.text), arg.get("line", e.line), arg.get("col", e.col))
			return ["SceneLoads.To(%d)" % k, "void"] if k >= 0 else ["", ""]
		var path := expr(arg)
		if path[0] == "":
			return ["", ""]
		if path[1] != "String":
			err(arg, "PGD0112", "`change_scene_to_file` takes a scene's path, a String: `get_tree().change_scene_to_file(\"res://level_2.tscn\")`.")
			return ["", ""]
		lower.levels_used = true
		lower.levels_named = true
		return ["Godot.Levels.Named(%s)" % path[0], "void"]
	if arg.k == "call" and arg.callee.k == "name" and arg.callee.id in ["preload", "load"] and arg.args.size() == 1 and arg.args[0].k == "str":
		var k2 := lower.level_of(str(arg.args[0].text), arg.args[0].get("line", e.line), arg.args[0].get("col", e.col))
		return ["SceneLoads.To(%d)" % k2, "void"] if k2 >= 0 else ["", ""]
	if arg.k == "call" and arg.callee.k == "name" and arg.callee.id == "load":   # (a scene code makes is what `load` finds, and no level)
		err(arg, "PGD0112", "For a path worked out as the game runs, change to the scene by its path: `get_tree().change_scene_to_file(path)`.")
		return ["", ""]
	var packed := expr(arg)
	if packed[0] == "":
		return ["", ""]
	if packed[1] != "PackedScene":
		err(arg, "PGD0112", "`change_scene_to_packed` takes a PackedScene: a `@export var` set in the Inspector, or `preload(\"res://level_2.tscn\")`.")
		return ["", ""]
	lower.levels_used = true
	lower.levels_packed = true
	return ["Godot.Levels.Packed(%s)" % packed[0], "void"]


func _call(e: Dictionary) -> Array:
	var unread := _unread
	_unread = false
	_put_backs.append([])
	var around := effects.wrote
	var from := _ahead.size()
	effects.wrote = 0
	var r := _called(e)
	if effects.on:
		r = effects.marked(self, e, r, _ahead.size() - from > effects.wrote)
	effects.wrote = around + maxi(_ahead.size() - from, 0)
	var backs: Array = _put_backs.pop_back()
	if backs.is_empty():
		return r
	# What it was handed was taken out to be changed: it runs ahead of the line, and then it's put back. It's taken out once
	# the arguments are worked out, as they may change it too: `slot.add(slot.add(1))`
	for taken in backs:
		for i in _ahead.size():
			if is_same(_ahead[i], taken.take):
				_ahead.append(_ahead.pop_at(i))
				break
	if r[1] == "void" or unread:
		if r[0] != "":
			_ahead.append({"text": (_at_call if r[0] == "(%s)" % _at_call else r[0]) + ("" if r[0].ends_with("}") else ";"), "line": e.line})
		r = ["", "void"]
	elif r[0] != "":
		r = [_kept_ahead(e, r[0], r[1], "gave"), r[1]]
	backs.reverse()
	for taken in backs:
		if taken.back != "":
			_ahead.append({"text": taken.back, "line": e.line})
	_put += 1
	return r


func _called(e: Dictionary) -> Array:
	var callee: Dictionary = e.callee
	if callee.k != "name" and callee.k != "attr":
		err(e, "PGD0013", "The match calls a function by its name. This calls what an expression gives.")
		return ["", ""]
	if callee.k == "attr" and callee.obj.k == "attr" and callee.obj.name == "current_scene" and is_get_tree(callee.obj.obj):
		return _scene_read(e, callee.name + "()", false)
	# Input's arguments are a key's constant or an action's name, read as written; print's text is kept as text
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Input" and not locals.has("Input"):
		return _input(e, callee.name)
	if callee.k == "name" and PRINTS.has(callee.id):
		return _print(e, PRINTS[callee.id][0], PRINTS[callee.id][1])
	if callee.k == "name" and callee.id == "assert":
		return _assert(e)
	if callee.k == "attr" and PurrLowerLists.TAKES_FUNCTION.has(callee.name) and not e.args.is_empty() and e.args[0].k in ["lambda", "name", "attr"]:
		var began := _ahead.size()
		var said := lower.errors.size()
		var list := _receiver(callee.obj, callee.name)
		if list[1].begins_with("Array["):
			if callee.name in PurrLower.MUTATING_METHODS and PurrLowerAliases.changes_given(self, e, callee.obj, callee.name):
				return ["", ""]
			return PurrLowerLists.with_function(self, e, list[0], list[1], callee.name)
		_ahead.resize(began)   # some other `map` or `filter`: asked again below
		lower.errors.resize(said)
	if callee.k == "attr" and callee.name in ["size", "keys", "values", "find_key"]:
		var of := _enum_of(callee.obj)
		if of != "":
			return _enum_call(e, of, callee.name)
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Purr" and callee.name == "set_input" and not locals.has("Purr"):
		err(e, "PGD0117", "`Purr.set_input` is this machine's: simulated code runs on every machine, and only reads the input. Call it in a plain script's `_process`.")
		return ["", ""]
	if callee.k == "attr" and callee.obj.k == "name" and (str(locals.get(callee.obj.id, "")).begins_with("Input:") or (callee.obj.id == "self" and input_self != "")):
		var held := _name(callee.obj, false)
		return _input_call(e, held[1].trim_prefix("Input:"), held[0], callee.name) if held[0] != "" else held
	if callee.k == "name" and input_self != "" and not lower._find_func_any(fclass, callee.id).is_empty():
		return _input_call(e, fclass, input_self, callee.id)
	var change := scene_change_of(e)
	if change != "":
		return _scene_change(e, change)
	if (callee.k == "name" and callee.id == "super") or (callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "super"):
		return _super_call(e, fname if callee.k == "name" else callee.name)
	if callee.k == "attr" and callee.obj.k == "name" and locals.get(callee.obj.id, "") == "Ray" and callee.name == "is_empty":
		return ["!%s_found" % callee.obj.id, "bool"]
	if callee.k == "attr":
		var collision := _collision_of(callee.obj)
		if collision != "":
			return _collision_call(e, collision, callee.name)
	if callee.k == "attr" and callee.name in ["get_rotation_quaternion", "get_euler"] and e.args.is_empty():
		var turn := _basis(callee.obj, "")
		if not turn.is_empty():
			if callee.name == "get_euler" and turn[0] != "":
				return ["Godot.Euler(%s)" % [turn[0]], "Vector3"]
			return turn
	var getter: String = callee.id if callee.k == "name" else (callee.name if callee.obj.k == "name" and callee.obj.id == "self" else "")
	if getter == "" and callee.k == "attr" and callee.name in ["get_collision_layer_value", "get_collision_mask_value"]:
		var held := expr({"k": "attr", "obj": callee.obj, "name": callee.name.trim_prefix("get_").trim_suffix("_value"), "line": e.line, "col": e.col})
		var bit := _const_int(e.args[0]) if e.args.size() == 1 else -1
		if held[0] != "" and (bit < 1 or bit > 32):
			err(e, "PGD0090", "`%s` needs a constant layer number from 1 to 32, e.g. `%s(3)`." % [callee.name, callee.name])
			return ["", ""]
		return ["((%s & 0x%x) != 0)" % [held[0], 1 << (bit - 1)], "bool"] if held[0] != "" else held
	if body_class and getter in ["get_collision_layer_value", "get_collision_mask_value"]:
		var n := _const_int(e.args[0]) if e.args.size() == 1 else -1
		if n < 1 or n > 32:
			err(e, "PGD0090", "`%s` needs a constant layer number from 1 to 32, e.g. `%s(3)`." % [getter, getter])
			return ["", ""]
		_layers_read(false)
		return ["((layers.%s & 0x%x) != 0)" % ["layer" if getter.contains("layer") else "mask", 1 << (n - 1)], "bool"]
	if callee.k == "attr" and callee.obj.k == "name" and locals.get(callee.obj.id, "") == "ShapeHits":
		if callee.name == "is_empty":
			return ["(%s.count == 0)" % callee.obj.id, "bool"]
		if callee.name == "size":
			return ["%s.count" % callee.obj.id, "int"]
		err(e, "PGD0089", "Shape query results support `size()`, `is_empty()` and `for r in %s:`." % callee.obj.id)
		return ["", ""]
	if callee.k == "attr" and PurrLowerAgent.tells(self, callee.obj):
		return PurrLowerAgent.detail(self, e)
	if callee.k == "attr" and callee.obj.k == "name" and callee.name == "new" and PurrLowerObstacle.MAKES.has(callee.obj.id):
		err(e, PurrLowerAgent.CODE, "`%s.new()` makes a node that the match hasn't got. %s" % [callee.obj.id, PurrLowerObstacle.MAKES[callee.obj.id]])
		return ["", ""]
	if callee.k == "attr" and callee.obj.k == "name" and PurrLowerAgent.godots(callee.obj.id) != "":
		err(e, PurrLowerAgent.CODE, PurrLowerAgent.godots(callee.obj.id))
		return ["", ""]
	if callee.k == "attr" and callee.obj.k == "name" and sys_params.has(callee.obj.id):
		if sys_params[callee.obj.id].kind == "animator":
			return _animator_method(e, callee.obj.id, callee.name, callee.obj.id)
		if sys_params[callee.obj.id].kind == "agent":
			return PurrLowerAgent.call_on(self, e, callee.obj.id, callee.name)
		var spc := _sys_param_call(e, callee.obj.id, callee.name)
		if not spc.is_empty():
			return spc
	var shown := _view_call_target(e)
	if not shown.is_empty():
		return _view_call_send(e, shown[0], shown[1])
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Match" and not locals.has("Match"):
		if callee.name != "finish":
			err(e, "PGD0100", "`Match` has no function `%s`. Simulated code can call `Match.finish()`, and read `Match.time`, `delta_time` and `tick`." % callee.name)
			return ["", ""]
		if not e.args.is_empty():
			err(e, "PGD0100", "`Match.finish()` takes no arguments. Keep what the match came to in static variables, with `#@match_result` above each.")
			return ["", ""]
		return ["Scene.Finish()", "void"]
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Simulated":
		if callee.name == "view" or callee.name == "view_verified":
			return _view_call(e, callee.name == "view_verified")
		if callee.name == lower.PRECISION:
			err(e, "PGD0117", lower._goes_on_input(callee.name))
			return ["", ""]
		if lower.GUESS_MARKS.has(callee.name):
			err(e, "PGD0117", lower._goes_on_input(callee.name))
			return ["", ""]
		if callee.name == "snap":
			if e.args.size() != 1:
				err(e, "PGD0100", "`Simulated.snap` needs one target: `self`, another simulated node or a field.")
				return ["", ""]
			var targ: Dictionary = e.args[0]
			if targ.k == "name" and targ.id == "self":
				return ["%s.Snap()" % me(), "void"]
			var field_id := ""
			if targ.k == "name" and not locals.has(targ.id):
				field_id = targ.id
			elif targ.k == "attr" and targ.obj.k == "name" and targ.obj.id == "self":
				field_id = targ.name
			if field_id != "":
				if not info.is_empty() and info.fields.has(field_id):
					var ftype: String = info.fields[field_id].type
					if ftype == "Entity" or lower._classes.has(ftype):
						needs.comp = maxi(needs.comp, 1)
						return ["%s.%s.Snap()" % [comp, field_id], "void"]
					needs.comp = 2
					return ["%s.%s.Snap()" % [comp, field_id], "void"]
				var owner_cls := lower.declaring(info.get("name", ""), "fields", field_id)
				if owner_cls != "":
					var ftype2: String = lower._classes[owner_cls].fields[field_id].type
					if ftype2 == "Entity" or lower._classes.has(ftype2):
						needs.parents[owner_cls] = maxi(needs.parents.get(owner_cls, 0), 1)
						return ["%s.%s.Snap()" % [PurrLower._comp_name(owner_cls), field_id], "void"]
					needs.parents[owner_cls] = 2
					return ["%s.%s.Snap()" % [PurrLower._comp_name(owner_cls), field_id], "void"]
				var st_owner := lower.declaring(info.get("name", ""), "statics", field_id)
				if st_owner != "":
					needs.statics[st_owner] = 2
					return ["%sStatics.%s.Snap()" % [PurrLower._comp_name(st_owner), field_id], "void"]
			var v := expr(targ)
			if v[0] == "":
				return ["", ""]
			if v[1] == "Entity" or v[1].begins_with("Entity:") or lower._classes.has(v[1]):
				return ["%s.Snap()" % v[0], "void"]
			err(e, "PGD0100", "`Simulated.snap` can't snap `%s`. Use `self`, another simulated node or a simulated field." % v[1])
			return ["", ""]
		if callee.name in PurrGDParser.REG_KINDS:
			err(e, "PGD0097", lower._misplaced_says({"kind": callee.name}))
			return ["", ""]
		if callee.name == "send_command":
			err(e, "PGD0097", "Call `Simulated.send_command` from local code. Send a signal inside the match.")
			return ["", ""]
		if callee.name in WORKER_CALLS:
			return _worker_start(e)
		if callee.name == "find_all":
			if e.args.size() != 1 or e.args[0].k != "name" or not lower._classes.has(e.args[0].id):
				err(e, "PGD0068", "`Simulated.find_all` needs a simulated class: `Simulated.find_all(Enemy)`.")
				return ["", ""]
			var cls: String = e.args[0].id
			needs.queries[cls] = needs.queries.get(cls, false)
			return [PurrLower._every(cls), "Query:" + cls]
		if callee.name == "scenes":
			if e.args.size() != 1 or e.args[0].k != "name" or not lower._classes.has(e.args[0].id):
				err(e, "PGD0068", "`Simulated.scenes` needs a simulated class: `Simulated.scenes(Enemy)`.")
				return ["", ""]
			return [lower.scenes_of(e.args[0].id, _whose()), "Array[PackedScene]"]
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Session" and not locals.has("Session"):
		err(e, "PGD0100", "Call `Session.%s` in a view or `_process`. Connections are local." % callee.name, "Session." + callee.name)
		return ["", ""]
	if callee.k == "attr" and _without(callee, _dotted(callee.obj if callee.name == "new" else callee)):
		return ["", ""]
	if callee.k == "attr" and not lower.shared_helpers.is_empty():
		var key := _dotted(callee)
		if lower.shared_helpers.has(key):
			var helper: Dictionary = lower.shared_helpers[key]
			if not _takes(e, {"name": key, "params": helper.params}):
				return ["", ""]
			var values := PackedStringArray()
			for i in e.args.size():
				var value := expr(e.args[i])
				if value[0] == "":
					return ["", ""]
				var takes: String = helper.params[i].as
				if lower.shared_components.has(takes):   # a node, whose component the function is given
					if not value[1].begins_with("Entity"):
						err(e.args[i], "PGD0022", "`%s` takes a node with a `%s` as `%s`. This is a %s." % [key, takes, helper.params[i].name, value[1]])
						return ["", ""]
					needs.world = maxi(needs.world, 2 if helper.params[i].has("mut") else 1)
					if not helper.params[i].has("mut"):
						value = ["world.Get<%s>(%s)" % [takes, value[0]], takes]
				values.append(_as_player_id(value) if takes == "PlayerID" else value[0])
			if helper.params.any(func(p: Dictionary) -> bool: return p.has("mut")):
				return ["Godot.%s(world, %s)" % [_changing(helper), ", ".join(values)], helper.result]
			return ["%s(%s)" % [helper.name, ", ".join(values)], helper.result]
	if callee.k == "attr" and callee.name == "new" and callee.obj.k == "attr" and not lower.shared_types.is_empty():
		var shared_type := _dotted(callee.obj)
		if lower.shared_types.has(shared_type) and lower.shared_types[shared_type].members.is_empty():
			if not e.args.is_empty():
				return _bad_arity(e, shared_type + ".new", 0)
			return [shared_type + " { }", shared_type]
	# Geometry.MeshData.new() / Geometry.Mesh.new() / Geometry.Bounds.new()
	if callee.k == "attr" and callee.name == "new" and callee.obj.k == "attr" \
			and callee.obj.obj.k == "name" and callee.obj.obj.id == "Geometry":
		if callee.obj.name == "Mesh" or callee.obj.name == "MeshData":
			return ["Geometry.Mesh { }", "Geometry.Mesh"]
		if callee.obj.name == "Bounds":
			return ["Geometry.Bounds { }", "Geometry.Bounds"]
	# Navigation.NavMesh.new() / Navigation.NavMesh.from_mesh(mesh)
	if callee.k == "attr" and callee.obj.k == "attr" \
			and callee.obj.obj.k == "name" and callee.obj.obj.id == "Navigation" and callee.obj.name == "NavMesh":
		if callee.name == "new":
			return ["Navigation.NavMesh { }", "Navigation.NavMesh"]
		if callee.name == "from_mesh":
			if e.args.size() != 1:
				return _bad_arity(e, "Navigation.NavMesh.from_mesh", 1)
			var m := expr(e.args[0])
			if m[0] == "":
				return ["", ""]
			return ["Navigation.FromMesh(%s)" % m[0], "Navigation.NavMesh"]
	if callee.k == "attr" and callee.name == "new" and callee.obj.k == "attr" and PurrLowerObstacle.VALUES.has(_dotted(callee.obj)):
		var value := _dotted(callee.obj)
		return [PurrLowerObstacle.made(lower, value), value] if e.args.is_empty() else _bad_arity(e, value + ".new", 0)
	# Navigation.find_path / raycast / nearest, over the NavigationRegion3Ds of the match's scenes
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Navigation" and not locals.has("Navigation"):
		return _navigation_call(e, callee.name)
	# PurrAnimator.string_to_hash("...")
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "PurrAnimator" and not locals.has("PurrAnimator"):
		if callee.name == "string_to_hash":
			if e.args.size() != 1 or e.args[0].k != "str":
				err(e, "PGD0022", "`PurrAnimator.string_to_hash` needs a string literal: `PurrAnimator.string_to_hash(\"Punch\")`.")
				return ["", ""]
			lower.uses_animator = true
			return [_anim_hash_text(PurrLower.animator_hash(e.args[0].text)), "int"]
		err(e, "PGD0022", "`PurrAnimator.%s` isn't a static method. Use `PurrAnimator.string_to_hash(\"...\")`." % callee.name)
		return ["", ""]
	# PurrMeshCollider.set_mesh / set_triangles / clear
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "PurrMeshCollider" and not locals.has("PurrMeshCollider"):
		return _mesh_collider_call(e, callee.name)
	# Chunks.chunk_at / set_viewer / remove_viewer / attach
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Chunks" and not locals.has("Chunks"):
		return _chunks_call(e, callee.name)
	if callee.k == "attr" and callee.name == "new" and callee.obj.k == "name" and callee.obj.id == "TrackedTransform" and not locals.has("TrackedTransform"):
		return _tracked_new(e)
	# PlayerCamera.of(player): the player's camera, as their input says
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "PlayerCamera" and not locals.has("PlayerCamera"):
		return _player_camera_call(e, callee.name)
	# Audience.only / from
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Audience" and not locals.has("Audience"):
		return _audience_static_call(e, callee.name)
	# Visibility.create_group / update_group / destroy_group / set_group / set_component / reset_component
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Visibility" and not locals.has("Visibility"):
		return _visibility_call(e, callee.name)
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Vector2" and callee.name == "from_angle" and e.args.size() == 1:
		var turned := expr(e.args[0])
		return ["Godot.FromAngle(%s)" % turned[0], "Vector2"] if turned[0] != "" else ["", ""]
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Basis" and callee.name == "looking_at":
		if e.args.is_empty():
			return ["", ""]
		var given := _in_turn(e.args)
		if given.size() > 2:   # `use_model_front`
			return ["Godot.LookingAt(%s, %s, %s)" % [given[0][0], given[1][0], given[2][0]], "Basis"]
		return ["quaternion.LookRotation(-(%s), %s)" % [given[0][0], given[1][0] if given.size() > 1 else "float3(0, 1, 0)"], "Basis"]
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "Quaternion" and not locals.has("Quaternion"):
		if callee.name == "from_euler":
			if e.args.size() != 1:
				return _bad_arity(e, "Quaternion.from_euler", 1)
			var ev := expr(e.args[0])
			if ev[0] == "":
				return ["", ""]
			return ["quaternion.Euler(%s)" % ev[0], "Quaternion"]
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "multiplayer" and callee.name == "get_remote_sender_id":
		err(e, "PGD0069", "Write `#@command @sender` above the command, whose first parameter is then who sent it: `func rename(sender: int, ...)`.")
		return ["", ""]
	if callee.k == "name" and callee.id == "str":
		return _str_call(e)
	if callee.k == "attr" and callee.obj.k == "name" and callee.obj.id == "RandomNumberGenerator" and not locals.has("RandomNumberGenerator"):
		err(e, "PGD0020", "Use `randf()`, `randi()`, `randf_range()` or `randi_range()` instead of `RandomNumberGenerator`. They give every machine the same values.")
		return ["", ""]
	if callee.k == "name" and callee.id in ["preload", "load"]:
		var its := lower.resources.load_of(self, e)
		if not its.is_empty():
			return its
		if callee.id == "load" and e.args.size() == 1 and e.args[0].k != "str":
			var worked_out := expr(e.args[0])
			if worked_out[1] == "String":
				return [lower.scene_by_path(worked_out[0], _whose()), "PackedScene"]
			if worked_out[0] == "":
				return ["", ""]
		if e.args.size() != 1 or e.args[0].k != "str" or not str(e.args[0].text).ends_with(".tscn") and not str(e.args[0].text).ends_with(".scn"):
			err(e, "PGD0070", "`%s` needs a scene path in simulated code: `preload(\"res://bullet.tscn\")`." % callee.id)
			return ["", ""]
		return [str(lower.scene_in_code(e.args[0].text, _whose())), "PackedScene"]
	var of_resource := lower.resources.call_of(self, e)
	if not of_resource.is_empty():
		return of_resource
	e = lower.resources.taken(self, e)
	# Calls on a node: this one (a bare name or self.) or another
	var on_self: bool = callee.k == "name" or (callee.obj.k == "name" and callee.obj.id == "self")
	var name: String = callee.id if callee.k == "name" else callee.name
	if on_self and not info.is_empty():
		var own := _own_call(e, name)
		if not own.is_empty():
			return own
	# `Ship.twice(3)`: a static function by its class's name
	if (not info.is_empty() or "__" in name) and callee.k == "attr" and callee.obj.k == "name" and not locals.has(callee.obj.id) and lower._classes.has(callee.obj.id):
		var of := lower._find_func_any(callee.obj.id, name)
		if not of.is_empty() and of.get("static", false) and PurrLower._is_plain_helper(lower._classes[of.cls], of):
			called[name] = true
			return _helper_call(e, of, of.cls)
	if info.is_empty() and lower._systems.has(fclass) and (callee.k == "name" or (callee.obj.k == "name" and callee.obj.id == fclass)):
		var sys_info: Dictionary = lower._systems[fclass]
		var sf := lower._find_func_any(fclass, name)
		if not sf.is_empty() and sf.read and sf.get("static", false) and not sf.get("rpc", false) and not sys_info.bound_sim.has(name):
			if _worker_called(e, sf, fclass):
				return ["", ""]
			sys_info.called_helpers[name] = true
			_site(e, "%s.%s" % [fclass, name])
			if not _takes(e, sf):
				return ["", ""]
			var sargs := _given(e, sf, fclass)
			var sret := lower.ret_ctx_type(fclass, name, sf.ret)
			var text := "%s_%s(%s)" % [fclass, name, ", ".join(sargs)]
			if is_global_sys and _shows(sf.body, {name: true}):   # what it shows is of no node, as what's shown here is
				lower._extra_helpers["Nobody"] = "    Entity Nobody() { return default; }"
				_at_call = text + " at Godot.Nobody()"
				return ["(%s)" % _at_call, sret]
			return [text, sret]
	var lacks := PurrLowerObstacle.lacks(self, e)
	if not lacks.is_empty():
		return lacks
	var from := _ahead.size()
	if PurrLowerTiles.by_rid(self, e):
		return ["", ""]
	var args := _path_given(e) if callee.k == "attr" and callee.name == "find_path" and e.args.size() > 2 and _quietly(callee.obj)[1] == "Navigation.NavMesh" else _in_turn(e.args)
	# (a method that changes a field's array, `cards.append(cards.pop_back())`, finds it once those are worked out)
	if callee.k == "attr" and (not name in PurrLower.MUTATING_METHODS or _runs_code(e.args) or PurrLowerOrder.own_name(callee.obj) == ""):
		args = _before_on(callee.obj, e.args, args)
	if args.any(func(a: Array) -> bool: return a[0] == "" and a[1] == ""):
		return ["", ""]
	var asked := e   # what asks for the arguments again gets what they gave, where that took lines of its own
	if _ahead.size() > from:
		asked = e.merged({"args": range(args.size()).map(func(i: int) -> Dictionary:
			return e.args[i] if not _calls(e.args[i]) and _quietly(e.args[i])[0] == args[i][0] else _raw(e.args[i], args[i][0], args[i][1]))}, true)
	if callee.k == "name" and name != "hash" and (MATH.has(name) or not PurrLowerMath.of(name).is_empty() or name in ["float", "floori", "ceili", "Vector2", "Vector3", "Vector2i", "Vector3i"]):
		args = args.map(func(a: Array) -> Array: return _count(a, "int"))
	var texts := PackedStringArray()
	for a in args:
		texts.append(a[0])
	var joined := ", ".join(texts)
	if callee.k == "name":
		if args.is_empty() and _EMPTY.has(name):
			return [_EMPTY[name], name]
		match name:
			"PackedInt32Array", "PackedFloat32Array", "PackedVector2Array", "PackedVector3Array", "PackedColorArray" when args.size() < 2:
				return [joined if not args.is_empty() else "[]", PurrLower.PACKED_ARRAYS[name][1]]
			"Vector3": return ["float3(%s)" % joined, "Vector3"]
			"Vector4": return ["float4(%s)" % joined, "Vector4"]
			"Vector2": return ["float2(%s)" % joined, "Vector2"]
			"Vector3i": return ["int3(%s)" % joined, "Vector3i"]
			"Vector2i": return ["int2(%s)" % joined, "Vector2i"]
			"Color": return _color_made(e, args, joined)
			"Rect2", "Rect2i", "AABB": return PurrLowerRects.made(self, e, name, args)
			"Quaternion":
				if args.size() == 1 and args[0][1] == "Basis":
					return [args[0][0], "Quaternion"]
				if args.size() == 2:   # an axis and an angle, or the turn that takes one direction to another
					return ["%s(%s)" % ["Godot.Arc" if args[1][1] == "Vector3" else "quaternion.AxisAngle", joined], "Quaternion"]
				return ["quaternion(%s)" % joined, "Quaternion"]
			"int":
				if args.any(func(a): return a[1] == "PlayerID"):
					_player_arith_err(e, "int")
					return ["", ""]
				if args.size() == 1 and args[0][1] == "bool":
					return ["(%s ? 1 : 0)" % joined, "int"]
				if args.size() != 1:
					return _bad_arity(e, "int", 1)
				if args[0][1] == "String":
					return [_int_of(joined), "int"]
				if not args[0][1] in ["int", "float", "?"] and not args[0][1].begins_with("Enum:"):
					err(e, "PGD0014", "`int` takes a number, a bool or a String. This is a %s." % _type_said(args[0][1]))
					return ["", ""]
				return ["int(%s)" % joined, "int"]
			"bool":
				if args.size() != 1:
					return _bad_arity(e, "bool", 1)
				return _truth(args[0], true)
			"float":
				if args.any(func(a): return a[1] == "PlayerID"):
					_player_arith_err(e, "float")
					return ["", ""]
				if args.size() == 1 and args[0][1] == "bool":
					return ["(%s ? 1.0 : 0.0)" % joined, "float"]
				if args.size() != 1:
					return _bad_arity(e, "float", 1)
				if args[0][1] == "String":
					return [_float_of(joined), "float"]
				if not args[0][1] in ["int", "float", "?"] and not args[0][1].begins_with("Enum:"):
					err(e, "PGD0014", "`float` takes a number, a bool or a String. This is a %s." % _type_said(args[0][1]))
					return ["", ""]
				return ["float(%s)" % joined, "float"]
			"is_instance_valid":
				if args.size() != 1:
					return _bad_arity(e, "is_instance_valid", 1)
				if lower.resources.is_one(args[0][1]):
					return _truth(args[0], true)
				if not args[0][1].begins_with("Entity"):
					err(e, "PGD0021", "`is_instance_valid` asks about a node of the match. This is a %s." % args[0][1])
					return ["", ""]
				return [_exists(args[0][0], args[0][1]), "bool"]
		var cast_ek := lower.resolve_enum(name, _ctx_cls())
		if cast_ek != "" and args.size() == 1:
			return ["%s(%s)" % [lower._enums[cast_ek].purr, joined], "Enum:" + cast_ek]
		if name in ["floori", "ceili"]:
			if args.any(func(a): return a[1] == "PlayerID"):
				_player_arith_err(e, name)
				return ["", ""]
			return ["int(Math.%s(%s))" % ["Floor" if name == "floori" else "Ceil", joined], "int"]
		var sum := PurrLowerMath.of(name)
		if not sum.is_empty():
			if args.any(func(a): return a[1] == "PlayerID"):
				_player_arith_err(e, name)
				return ["", ""]
			if name == "hash" and args.size() == 1 and args[0][0] != "" and not args[0][1] in PurrLowerMath.HASHED:
				err(e, "PGD0022", "`hash` can't take this in simulated code. Hash a number, a bool, a vector, a `Quaternion` or a `Color`: `hash(cell)`.")
				return ["", ""]
			return _sum(e, name, sum, "", "", args)
		if MATH.has(name):
			if args.any(func(a): return a[1] == "PlayerID"):
				_player_arith_err(e, name)
				return ["", ""]
			var type: String = args[0][1] if not args.is_empty() else "float"
			for i in args.size():
				var of: String = args[i][1]
				if _sort_of(of) in ["String", "Array[", "Dictionary[", "Entity:"]:
					err(e.args[i], "PGD0022", "`%s` takes numbers and vectors, not %s. Convert it first." % [name, _type_said(of)])
					return ["", ""]
				if _sort_of(type) == "number" and _sort_of(of).begins_with("Vector"):
					err(e.args[i], "PGD0022", "`%s` takes values of one type, not %s and %s. Convert one of them." % [name, _type_said(of), _type_said(type)])
					return ["", ""]
			# Math functions such as sqrt always return a float, even for an integer argument.
			if type == "int" and (name.ends_with("f") or MATH[name] not in ["Abs", "Sign", "Min", "Max", "Clamp"]):
				type = "float"
			if type == "int" and MATH[name] in ["Min", "Max", "Clamp"]:
				for arg in args:
					if arg[1] == "float":
						type = "float"
						break
			if name in ["min", "max"] and args.size() != 2:
				if args.is_empty():
					err(e, "PGD0021", "`%s` needs at least one value, for example `%s(a, b)`." % [name, name])
					return ["", ""]
				var result: String = texts[0]
				for i in range(1, args.size()):
					result = "Math.%s(%s, %s)" % [MATH[name], result, texts[i]]
				return [result, type]
			return ["Math.%s(%s)" % [MATH[name], joined], type]
		if name in ["randf", "randi", "randf_range", "randi_range"]:
			if kind == "const":
				err(e, "PGD0017", "`%s()` can't be used in a field's initial value. Use a literal such as `2.0` or `Vector3(0, 1, 0)`." % name)
				return ["", ""]
			needs.random = true
			match name:
				"randf":
					if args.size() != 0:
						err(e, "PGD0020", "`randf()` takes no arguments. For a range, use `randf_range(from, to)`.")
						return ["", ""]
					return ["Random.NextFloat()", "float"]
				"randi":
					if args.size() != 0:
						err(e, "PGD0020", "`randi()` takes no arguments. For a range, use `randi_range(from, to)`.")
						return ["", ""]
					return ["Random.NextInt()", "int"]
				"randf_range":
					if args.size() != 2:
						err(e, "PGD0020", "`randf_range` takes two arguments, e.g. `randf_range(0.0, 1.0)`.")
						return ["", ""]
					if args[0][0] == "" or args[1][0] == "":
						return ["", ""]
					return ["Random.NextFloat(%s, %s)" % [args[0][0], args[1][0]], "float"]
				"randi_range":
					if args.size() != 2:
						err(e, "PGD0020", "`randi_range` takes two arguments, e.g. `randi_range(1, 6)`.")
						return ["", ""]
					if args[0][0] == "" or args[1][0] == "":
						return ["", ""]
					# Godot's randi_range(from, to) includes both ends, either way round; Purr's Random.NextInt(min, max)
					# leaves out max. Two numbers known here, below int's top, are one NextInt (put in order); anything
					# else is Godot.RandRangeInt, which orders them at run time and reaches 2147483647 and -2147483648
					var a: String = args[0][0]
					var b: String = args[1][0]
					if a.is_valid_int() and b.is_valid_int() and maxi(int(a), int(b)) < 2147483647:
						var low: String = a if int(a) <= int(b) else b
						var high: String = b if int(a) <= int(b) else a
						return ["Random.NextInt(%s, %s + 1)" % [low, high], "int"]
					return ["Godot.RandRangeInt(%s, %s)" % [a, b], "int"]
		if name in ["randomize", "seed", "randfn", "rand_from_seed"]:
			err(e, "PGD0020", "`%s` isn't supported in simulated code. Use `randf()`, `randi()`, `randf_range()` or `randi_range()`." % name)
			return ["", ""]
		var extra_hint := ""
		if PurrLower.INSTEAD.has(name):
			err(e, "PGD0021", lower.instead("This", name), name)
			return ["", ""]
		if NOT_THERE.has(name):
			err(e, "PGD0020", "`%s` isn't in the match. %s" % [name, NOT_THERE[name]])
			return ["", ""]
		var heard := _handled_by(name)
		if not heard.is_empty() and heard[0] == "`%s.%s`" % [PurrLowerAgent.TYPE, PurrLowerAgent.SAFE]:
			err(e, "PGD0021", "`%s` handles %s, so the match calls it, not code. Set the agent's `velocity` whether it avoids others or not: `%s` runs either way, and with that one as it is where it doesn't." % [name, heard[0], name])
			return ["", ""]
		if not heard.is_empty():
			var helper_name := name.trim_prefix("_")
			err(e, "PGD0021", "`%s` handles %s, so the match calls it, not code. %sove what it does into a helper function both call (`func %s() -> void:`)." % [
				name, heard[0], "Emit the signal (`%s.emit(...)`), or m" % heard[1] if heard[1] != "" else "M", helper_name if helper_name != name else "do_" + name])
			return ["", ""]
		if name in ["get_node", "get_node_or_null"]:
			extra_hint = " To reach other nodes in simulated code, use an `@export` field or `Simulated.find_all(Class)`."
		elif name.begins_with("_") and not name in ["_ready", "_process", "_physics_process", "_input", "_unhandled_input", "_enter_tree", "_exit_tree"]:
			var local := lower._find_func_any(fclass, name)
			if not local.is_empty():
				lower._called_local[local.get("cls", fclass) + "." + name] = true
			if not local.is_empty():
				err(e, "PGD0021", "`%s` starts with `_`, so it is this machine's, and simulated code can't call it. If it only shows things, write `Simulated.view(func(): %s(%s))`. If the match needs it, remove the leading `_` from its name and its calls." % [
					name, name, "" if e.args.is_empty() else "..."], name)
				return ["", ""]
			extra_hint = " A function under `#@simulate` or `#@on(...)` can start with `_`. Remove the leading `_` from an ordinary simulated helper's name and its calls."
		if PurrLowerMade.other(self, e, name):
			return ["", ""]
		if _without(e, name):
			return ["", ""]
		err(e, "PGD0021", PurrLowerObstacle.no_node(self, e) + "Cannot call `%s` in simulation. Move local work to a view or `_process`.%s" % [name, extra_hint], name)
		return ["", ""]
	var mutating_recv: bool = name in PurrLower.MUTATING_METHODS
	if mutating_recv and _runs_code(callee.obj):   # (`Insert` and its like name their place twice)
		callee = callee.merged({"obj": _settled_place(callee.obj)}, true)
	var o := _receiver(callee.obj, name)
	if o[1] == "":
		return ["", ""]
	if mutating_recv and PurrLower.by_reference(o[1]) and PurrLowerAliases.changes_given(self, e, callee.obj, name):
		return ["", ""]
	if o[1] == "String":
		return _string_method(e, o[0], name, args, texts)
	if o[1] == "Geometry.Mesh":
		return _geometry_mesh_method(e, o[0], name, args, texts)
	if o[1] == "Geometry.Bounds":
		return _geometry_bounds_method(e, o[0], name, args)
	if o[1] == "Navigation.NavMesh":
		return _nav_mesh_method(e, o[0], name, args)
	if o[1] == "Audience":
		return _audience_method(e, o[0], name, args)
	if o[1] == "PurrAnimator":
		return _animator_method(asked, o[0], name, "")
	if o[1] == PurrLowerAgent.TYPE:
		return PurrLowerAgent.call_on(self, asked, o[0], name)
	var of_tiles := PurrLowerTiles.call_on(self, e, o, name, args)
	if not of_tiles.is_empty():
		return of_tiles
	if o[1] == "PurrAnimatorStateInfo":
		return _animator_state_method(e, o[0], name)
	if o[1] == "PurrAnimatorTransitionInfo":
		return _animator_transition_method(e, o[0], name)
	if o[1].begins_with("BehaviorTree:"):
		return _behavior_tree_call(e, o[1].substr(13), name)
	if lower.resources.is_one(o[1]):
		return lower.resources.no_call(self, e, o[1], name)
	if o[1].begins_with("Array["):
		return _array_method(e, o[0], o[1], name, args, texts, callee.obj)
	if o[1].begins_with("Dictionary["):
		return _dict_method(e, o[0], o[1], name, args, texts, callee.obj)
	if o[1].begins_with("Signal:") and name == "emit":
		return _emit_signal(e, o[0], o[1].substr(7), args)
	if o[1].begins_with("WorldSignal:") and name == "emit":
		return _emit_signal(e, "", o[1].substr(12), args)
	if o[1] == "PackedScene" and name == "instantiate":
		if not is_same(e, _kept_in_var):
			err(e, "PGD0064", "Keep the node that `instantiate()` makes in a `var` of its own: `var made := scene.instantiate() as Enemy`, then `add_child(made)`. From there on it is a node as any other (`target = made`).")
			return ["", ""]
		return [o[0], "Instance"]
	if o[1].begins_with("Row:"):
		var row := _other_call(e, o[0] + ".entity", o[1].substr(4), name, texts, args)
		if not row.is_empty():
			return row
	if o[1].begins_with("Entity"):
		var of_wheel := PurrLowerVehicle.call_on(self, e, o, name)
		if not of_wheel.is_empty():
			return of_wheel
		var of_shape := PurrLowerShape.call_on(self, e, o, name)
		if not of_shape.is_empty():
			return of_shape
		var of_ray := PurrLowerRay.call_on(self, e, o, name)
		if not of_ray.is_empty():
			return of_ray
		var of_ground := PurrLowerObstacle.call_on(self, e, o, name, args)
		if not of_ground.is_empty():
			return of_ground
		var turned := PurrLowerOff.call_on(self, e, o, name)
		if not turned.is_empty():
			return turned
		if name in ["to_global", "to_local"]:   # (asks the node for its place, then for its turn)
			var of := _once(callee.obj, o[0], o[1], "node")
			return _frame_call(asked, name, callee.obj if of == o[0] else _raw(callee.obj, of, o[1]), of, PurrLowerTiles.is_one(o[1]))
		if (MOVES_2D if lower.flat else MOVES_3D).has(name) and not lower._classes.get(o[1].substr(7), {}).get("chain", []).any(func(c): return lower._classes[c].funcs.any(func(f): return f.name == name)):
			return _move_other(asked, o[0], o[1], name)
		match name:
			"queue_free":
				_note_type(o[0], o[1])
				return _freed(o[0], o[1])
			"reparent":
				return _reparent_call(e, o[0], o[1], false, callee.obj, args)
			"get_parent":
				return _hierarchy_call(e, o[0], o[1], "get_parent", args)
			"get_child_count":
				return _hierarchy_call(e, o[0], o[1], "get_child_count", args)
			"get_child":
				return _hierarchy_call(e, o[0], o[1], "get_child", args)
			"apply_central_impulse":
				needs.world = 2
				needs.time = true
				lower._helpers_used["Impulse"] = true
				return ["Godot.Impulse(world, %s, %s, time.dt)" % [o[0], joined], "void"]
			"apply_central_force", "apply_torque", "apply_torque_impulse", "apply_impulse", "apply_force":
				needs.world = 2
				return _force_2d(asked, name, "edited.", o[0]) if lower.flat else _force_3d(asked, name, "edited.", o[0])
			"give_ownership":
				if args.size() != 1:
					err(e, "PGD0100", "`give_ownership` takes one player: `give_ownership(player)`.")
					return ["", ""]
				return ["%s.Add(Owner { player = %s })" % [o[0], _as_player_id(args[0])], "void"]
			"remove_ownership":
				if not args.is_empty():
					err(e, "PGD0100", "`remove_ownership()` takes no arguments.")
					return ["", ""]
				return ["%s.Remove(Owner)" % o[0], "void"]
			"set_multiplayer_authority":
				err(e, "PGD0100", "Use `give_ownership(player)` or `remove_ownership()` instead of `set_multiplayer_authority` on a simulated node.")
				return ["", ""]
			"get_multiplayer_authority":
				err(e, "PGD0100", "Read `owner_id` instead of `get_multiplayer_authority()` on a simulated node.")
				return ["", ""]
		if o[1].begins_with("Entity:") and PurrLower.moving_body(o[1].substr(7)) == "":
			var target: String = o[1].substr(7)
			var call := _other_call(e, o[0], target, name, texts, args)
			if not call.is_empty():
				return call
			if lower._classes.get(target, {}).get("sent", {}).has(name):
				err(e, "PGD0071", "`%s` is a command, which a player's machine sends the match: `Simulated.send_command(target.%s, [...])` in a script that isn't simulated. Here, change %s's fields, or call a function of the .purr file that both use." % [name, name, target])
				return ["", ""]
			if _without(e, target + "." + name):
				return ["", ""]
			var has := func(c: String) -> bool: return lower._classes.has(c) and lower._classes[c].funcs.any(func(f): return f.name == name)
			if name.begins_with("_") and lower._classes.get(target, {}).get("chain", [target]).any(has):
				err(e, "PGD0071", "`%s()` starts with `_`, so it is `%s`'s own, not called from another node. Remove the leading `_` to call it: `%s()`." % [name, target, name.substr(1)])
				return ["", ""]
			if PurrLowerMade.other(self, e, name):
				return ["", ""]
			err(e, "PGD0071", "`%s` has no function `%s()` simulated code can call on another node. Write the function in `%s`'s script, or change the node's fields." % [target, name, target])
			return ["", ""]
		elif lower._classes.values().any(func(c): return c.funcs.any(func(f): return f.name == name)):
			err(e, "PGD0071", "Can't call `%s()` without the node's class. Write `(node as Target).%s()` or type the variable (`var t: Target`)." % [name, name])
			return ["", ""]
		err(e, "PGD0071", "`%s()` can't be called on another node in simulated code. Type the node with its simulated class and call a function its script has, or change its fields." % name, _godots(name))
		return ["", ""]
	if PurrLowerRects.TYPES.has(o[1]):
		return PurrLowerRects.called(self, e, o, name, args)
	var sum := PurrLowerMath.of(name, o[1])
	if not sum.is_empty():
		return _sum(e, "%s.%s" % [o[1], name], sum, o[0], o[1], args)
	if o[1].begins_with("Vector") and VECTOR_METHODS.has(name):
		var m: Array = VECTOR_METHODS[name]
		var rest := [o[0]]
		rest.append_array(texts)
		return ["Math.%s(%s)" % [m[0], ", ".join(rest)], m[1] if m[1] != "" else o[1]]
	if o[1] == "Color" and name == "lerp":
		return ["Math.Lerp(%s, %s)" % [o[0], ", ".join(texts)], "Color"] if args.size() == 2 else _bad_arity(e, "Color.lerp", 2)
	if o[1] == "Quaternion":
		match name:
			"normalized":
				if not args.is_empty(): return _bad_arity(e, "Quaternion.normalized", 0)
				return ["Math.Normalize(%s)" % o[0], "Quaternion"]
			"inverse":
				if not args.is_empty(): return _bad_arity(e, "Quaternion.inverse", 0)
				return ["Math.Inverse(%s)" % o[0], "Quaternion"]
			"slerp":
				if args.size() != 2: return _bad_arity(e, "Quaternion.slerp", 2)
				return ["Math.Slerp(%s, %s, %s)" % [o[0], texts[0], texts[1]], "Quaternion"]
			"dot":
				if args.size() != 1: return _bad_arity(e, "Quaternion.dot", 1)
				return ["Math.Dot(%s, %s)" % [o[0], texts[0]], "float"]
			"get_euler":
				if args.size() > 1:
					err(e, "PGD0022", "`Quaternion.get_euler()` takes no arguments in simulated code. Its order is YXZ.")
					return ["", ""]
				return ["Godot.Euler(%s)" % [o[0]], "Vector3"]
	if o[1].begins_with("Query:") and name in ["size", "is_empty"]:
		# How many nodes of the class the match has, as Array.size() of what find_all gives. Counted through its rows; is_empty
		# stops at the first
		if not args.is_empty():
			return _bad_arity(e, "Simulated.find_all(...).%s" % name, 0)
		var q_cls: String = o[1].substr(6)
		if name == "size":
			var counted := "Count_" + PurrLower._in_name(q_cls)
			lower._class_helpers[counted] = "int %s(query (with %s) rows)\n{\n    mut int n = 0;\n    foreach (var row in rows) n += 1;\n    return n;\n}" % [counted, q_cls]
			return ["%s(%s)" % [counted, o[0]], "int"]
		var none := "None_" + PurrLower._in_name(q_cls)
		lower._class_helpers[none] = "bool %s(query (with %s) rows)\n{\n    foreach (var row in rows) return false;\n    return true;\n}" % [none, q_cls]
		return ["%s(%s)" % [none, o[0]], "bool"]
	if o[1].begins_with("Query:"):
		err(e, "PGD0022", "`Simulated.find_all(%s)` has `size()` and `is_empty()` in simulated code, and is read in a loop: `for %s: %s in Simulated.find_all(%s):`." % [o[1].substr(6), o[1].substr(6).to_snake_case(), o[1].substr(6), o[1].substr(6)])
		return ["", ""]
	if _without(e, o[1] + "." + name):
		return ["", ""]
	err(e, "PGD0022", "Cannot call `%s.%s` in simulation. Move local work to a view or `_process`." % [o[1], name])
	return ["", ""]


# What Node3D's and Node2D's methods that move and turn a node take
const MOVES_3D := {"translate": ["offset"], "translate_object_local": ["offset"], "global_translate": ["offset"], "rotate_x": ["angle"],
	"rotate_y": ["angle"], "rotate_z": ["angle"], "rotate": ["axis", "angle"], "rotate_object_local": ["axis", "angle"], "look_at": ["target", "up"]}
const MOVES_2D := {"translate": ["offset"], "global_translate": ["offset"], "rotate": ["angle"], "look_at": ["point"]}


# Where this node's parents have it, which its turn in the world is told by (a flipped one's, too)
func _parents() -> String:
	needs.world = maxi(needs.world, 1)
	return "world.ParentToWorld(%s)" % me()


# Whether what a method is given may move a node, or change which one `of` is
func _moves_it(of: Dictionary, given: Array) -> bool:
	var changes := _changes_by(given)
	return ["position", "rotation", "scale"].any(func(n: String) -> bool: return changes.has(n)) or _changed_by(of, given)


# What a moving method is given, each in brackets where it needs them, or null where an error was said
func _move_values(e: Dictionary, name: String, flat: bool):
	var wants: Array = (MOVES_2D if flat else MOVES_3D)[name]
	var n: int = e.args.size()
	if n != wants.size() and not (name == "look_at" and not flat and n == 1):
		err(e, "PGD0021", "`%s` takes %s here: `%s(%s)`." % [name, "1 value" if wants.size() == 1 else "%d values" % wants.size(), name, ", ".join(wants)])
		return null
	var given := _in_turn(e.args)
	if _runs_code(e.args) and _moves_it(e.callee, e.args):   # (before the place it moves is read)
		given = _args_ahead(e.args, given)
	var a := []
	for i in n:
		var v: Array = given[i]
		if v[0] == "":
			return null
		var number: bool = wants[i] == "angle"
		if not (v[1] in ["int", "float"] if number else v[1] == ("Vector2" if flat else "Vector3")):
			err(e.args[i], "PGD0021", "`%s`'s %s must be a %s. This is a %s." % [name, wants[i], "float" if number else ("Vector2" if flat else "Vector3"), v[1]])
			return null
		var made: bool = v[0].begins_with("float") and v[0].ends_with(")") and v[0].count("(") == 1   # float3(0, 1, 0)
		a.append("(%s)" % v[0] if " " in v[0] and not made else v[0])
	return a


# Node3D's and Node2D's methods that move and turn this node, as changes of its place; [] for another's name
func _move_call(e: Dictionary, name: String) -> Array:
	var base: String = info.get("base", "")
	var flat: bool = base in PurrLower.FLAT_BASES or base == "SimulatedIdentity2D"
	if not (MOVES_2D if flat else MOVES_3D).has(name) or base in ["", "SimulatedComponent"]:
		return []
	var a = _move_values(e, name, flat)
	if a == null:
		return ["", ""]
	var world := name in ["global_translate", "look_at"]
	if flat and name == "look_at":
		a[0] = _once(e.args[0], a[0], "Vector2", "given")
	var held := _kept_turned(e) if flat and name in ["rotate", "look_at"] else ""
	if not flat:
		_lets_go(e)
	if name in ["translate", "translate_object_local", "global_translate"]:
		var at := _transform("global_position" if world else "position", e, true)
		if world and base == "SimulatedIdentity2D":   # (Transform.position is set whole)
			var by := _under(_once(e.args[0], a[0], "Vector2", "given"), _ALONE)
			return ["transform.position += float3(%s.x, %s.y, 0.0)" % [by, by], "void"]
		var now: String = "" if at[0] == "" else PurrLowerPlain.read(self, at[0], info.name)   # (on the plain node it's under)
		if at[0] == "" or flat or world:
			if now != at[0]:
				return [PurrLowerPlain.put(self, at[0], "%s + %s" % [now, a[0]], info.name), "void"]
			return ["%s += %s" % [at[0], a[0]], "void"] if at[0] != "" else ["", ""]
		var turn := _transform("quaternion", e, false)
		if now != at[0]:
			return [PurrLowerPlain.put(self, at[0], "%s + %s * (%s * %s)" % [now, turn[0], a[0], PurrLowerPlain.read(self, "transform.localScale", info.name)], info.name), "void"]
		return ["%s += %s * %s" % [at[0], turn[0], a[0] if body_class else "(%s * transform.localScale)" % a[0]], "void"]
	if flat and base != "SimulatedIdentity2D":
		var angle := _transform("rotation", e, true)
		var to := "Math.Atan2((%s - body.position).y, (%s - body.position).x)" % [a[0], a[0]]
		if held != "":
			return ["%s = Godot.Faced(%s, %s)" % [angle[0], held, _turned_on(name, "Godot.Angle(%s, %s)" % [held, angle[0]], a[0], to)], "void"]
		if name == "rotate":
			return ["%s += %s" % [angle[0], a[0]], "void"]
		return ["%s = %s" % [angle[0], to], "void"]
	if flat:
		needs.xf = 2
		if held != "":
			var to := ""
			if name == "look_at":
				to = "Godot.Angle(%s)" % PurrLowerPlain.turn_on(self, "Godot.TurnUnder(%s, Math.Atan2((%s - transform.position.xy).y, (%s - transform.position.xy).x))" % [_parents(), a[0], a[0]], info.name)
			var faces := PurrLowerPlain.read(self, "transform.localRotation", info.name)
			return [PurrLowerPlain.put(self, "transform.localRotation", "Godot.Turned(%s, %s)" % [held, _turned_on(name, "Godot.Angle(%s, Godot.Angle(%s))" % [held, faces], a[0], to)], info.name), "void"]
		if name == "rotate":
			return [PurrLowerPlain.put(self, "transform.localRotation", "Math.Normalize(quaternion.AxisAngle(float3(0.0, 0.0, 1.0), %s) * %s)" % [a[0], PurrLowerPlain.read(self, "transform.localRotation", info.name)], info.name), "void"]
		return ["transform.localRotation = Godot.TurnUnder(%s, Math.Atan2((%s - transform.position.xy).y, (%s - transform.position.xy).x))" % [_parents(), a[0], a[0]], "void"]
	var q := _transform("quaternion", e, true)
	if q[0] == "":
		return ["", ""]
	if name == "look_at":
		# Its -z towards the target, as Godot's
		var at := _transform("global_position", e, false)
		var facing := "quaternion.LookRotation(%s - %s, %s)" % [at[0], a[0], a[1] if a.size() == 2 else "float3(0.0, 1.0, 0.0)"]
		return ["%s = %s" % [q[0], facing if body_class else "Godot.TurnUnder(%s, %s)" % [_parents(), facing]], "void"]
	var by := _turn_by(name, a)
	var faced := PurrLowerPlain.read(self, q[0], info.name)
	return [PurrLowerPlain.put(self, q[0], "Math.Normalize(%s)" % ("%s * %s" % ([faced, by] if name == "rotate_object_local" else [by, faced])), info.name), "void"]


# A 2D node's angle `now` turned `by` more, or to face `to`, as Godot's `rotate` and `look_at` add to the number it has
func _turned_on(name: String, now: String, by: String, to: String) -> String:
	return "%s + %s" % [now, by] if name == "rotate" else "Godot.TurnedTo(%s, %s)" % [now, to]


# The angle kept of a 2D node that a call turns
func _kept_turned(e: Dictionary, of := "", type := "") -> String:
	lower.angles.set_by({"angle": {"sets": {"a": false}, "asks": false, "after": false}}, _angle_keys(e, of, type), of == "")
	return _kept_of(e, of, type, true)


# ...of another node, through the World
func _move_other(e: Dictionary, entity: String, type: String, name: String) -> Array:
	var a = _move_values(e, name, lower.flat_places)
	if a == null:
		return ["", ""]
	if _reparented_keep.has(entity) and name not in ["global_translate", "look_at"]:
		err(e, "PGD0105", "Reparenting overwrites what `%s` changes. Use `reparent(parent, false)` to keep local coordinates." % name)
		return ["", ""]
	entity = _once(e.callee.obj, entity, "Entity", "node")
	_note_type(entity, type)
	needs.world = 2
	if not name in ["global_translate", "look_at"]:
		PurrLowerPlain.note(lower, type)
	var read := func(helper: String, more := "") -> String:
		lower._helpers_used[helper] = true
		return "Godot.%s(world, %s%s)" % [helper, entity, more]
	if not lower.flat_places:
		_lets_go(e, entity, type)
	if lower.flat_places:
		match name:
			"translate", "global_translate":
				var at: String = "PositionOf2D" if name == "global_translate" else "LocalPositionOf2D"
				return [read.call("Set" + at, ", %s + %s" % [read.call(at), a[0]]), "void"]
		var held := _kept_turned(e, entity, type)
		if held != "":
			var now := "Godot.Angle(%s, %s)" % [held, read.call("AngleOf2D")]
			var angle := "%s + %s" % [now, a[0]] if name == "rotate" else "Godot.TurnedTo(%s, %s, Godot.Angle(%s - %s))" % [held, now, a[0], read.call("PositionOf2D")]
			return [read.call("SetAngleOf2D", ", Godot.Faced(%s, %s)" % [held, angle]), "void"]
		match name:
			"rotate":
				return [read.call("SetAngleOf2D", ", %s + %s" % [read.call("AngleOf2D"), a[0]]), "void"]
		return [read.call("SetGlobalAngleOf2D", ", Godot.Angle(%s - %s)" % [a[0], read.call("PositionOf2D")]), "void"]
	match name:
		"translate", "translate_object_local":
			return [read.call("SetLocalPositionOf", ", %s + %s" % [read.call("LocalPositionOf"), read.call("BasisOf", ", " + a[0])]), "void"]
		"global_translate":
			return [read.call("SetPositionOf", ", %s + %s" % [read.call("PositionOf"), a[0]]), "void"]
		"look_at":
			return [read.call("SetGlobalRotationOf", ", quaternion.LookRotation(%s - %s, %s)" % [read.call("PositionOf"), a[0], a[1] if a.size() == 2 else "float3(0.0, 1.0, 0.0)"]), "void"]
	var by := _turn_by(name, a)
	var now: String = read.call("RotationOf")
	return [read.call("SetRotationOf", ", Math.Normalize(%s)" % ("%s * %s" % ([now, by] if name == "rotate_object_local" else [by, now]))), "void"]


func _turn_by(name: String, a: Array) -> String:
	return "quaternion.AxisAngle(%s)" % ("%s, %s" % [a[0], a[1]] if a.size() == 2 else "%s, %s" % [
		{"rotate_x": "float3(1.0, 0.0, 0.0)", "rotate_y": "float3(0.0, 1.0, 0.0)", "rotate_z": "float3(0.0, 0.0, 1.0)"}[name], a[0]])


# `to_global(v)` and `to_local(v)`: a place from a node's own axes to the world's and back. `of` is the node, `self` or
# what holds another; `entity` that one's, "" for this node, and `layer` whether it's a TileMapLayer, whose scale counts
func _frame_call(e: Dictionary, name: String, of: Dictionary, entity: String, layer := false) -> Array:
	var base: String = info.get("base", "")
	if entity == "" and base in ["", "SimulatedComponent", "SimulatedIdentity2D"]:
		return []
	if e.args.size() != 1:
		return _bad_arity(e, name, 1)
	var from := _ahead.size()
	var v := expr(e.args[0])
	if v[0] == "":
		return ["", ""]
	if _runs_code(e.args[0]) and _moves_it(of, e.args):   # (before the node's place is read)
		v = _args_ahead(e.args, [v])[0]
	var given: Dictionary = e.args[0] if _ahead.size() == from else _raw(e.args[0], v[0], v[1])   # (as `asked` in _called)
	var flat := lower.flat or layer   # (a layer is in a game with no body of its own too)
	if v[1] != ("Vector2" if flat else "Vector3"):
		err(e.args[0], "PGD0021", "`%s` takes a %s. This is a %s." % [name, "Vector2" if flat else "Vector3", v[1]])
		return ["", ""]
	var at := {"line": e.line, "col": e.col}
	var read := func(what: String) -> Dictionary: return at.merged({"k": "attr", "obj": of, "name": what})
	if flat:
		var place := expr(read.call("global_position"))
		var angle := expr(read.call("global_rotation" if entity != "" else "rotation").merged({"angle": PurrLowerAngles.TURNS_BY}))
		if place[0] == "" or angle[0] == "":
			return ["", ""]
		if layer:
			return PurrLowerTiles.framed(self, name, entity, v[0], place[0], angle[0])
		return ["(%s + Godot.Rotated(%s, %s))" % [place[0], v[0], angle[0]] if name == "to_global" else "Godot.Rotated(%s - %s, -%s)" % [v[0], place[0], angle[0]], "Vector2"]
	if name == "to_global":
		return _placed(at.merged({"k": "binary", "op": "*", "l": read.call("global_transform"), "r": given}))
	if entity == "" and body_class:
		return ["(Math.Inverse(%s) * (%s - %s))" % [_transform("quaternion", e, false)[0], v[0], _transform("global_position", e, false)[0]], "Vector3"]
	needs.world = maxi(needs.world, 1)
	lower._helpers_used["Within"] = true
	if entity == "":
		needs.xf = maxi(needs.xf, 1)
		return ["Godot.Within(world, %s, transform, %s)" % [me(), v[0]], "Vector3"]
	lower._helpers_used["WithinOf"] = true
	return ["Godot.WithinOf(world, %s, %s)" % [entity, v[0]], "Vector3"]


# What a character's moves met, and how far they went: how many values each takes
const COLLIDES := {"move_and_collide": 1, "get_slide_collision_count": 0, "get_slide_collision": 1, "get_last_slide_collision": 0,
	"get_real_velocity": 0, "get_last_motion": 0}
# KinematicCollision2D's and 3D's methods, as Godot.Collision2D and 3D have them ("": a vector of the game's)
const COLLISION_METHODS := {"get_normal": ["normal", ""], "get_position": ["point", ""], "get_travel": ["travel", ""],
	"get_remainder": ["remainder", ""], "get_collider": ["entity", "Entity"]}


func _collides_call(e: Dictionary, name: String, two: bool) -> Array:
	var wants: int = COLLIDES[name]
	var tests := false
	var most := ""   # How many contacts move_and_collide keeps, its last argument in 3D
	if name == "move_and_collide":
		var how := _collides_how(e, two)
		if how.is_empty():
			return ["", ""]
		tests = how[0]
		most = how[1]
	elif e.args.size() != wants:
		err(e, "PGD0093", "`%s` takes %s in simulated code." % [name, "no arguments" if wants == 0 else "the collision's index alone"])
		return ["", ""]
	var moves := name == "move_and_collide" and not tests
	if two:
		needs.character = maxi(needs.character, 2 if moves else 1)
	else:
		needs.character3d = maxi(needs.character3d, 2 if moves else 1)
	var a := ["", ""]
	if wants >= 1:
		a = expr(e.args[0])
		if a[0] == "":
			return ["", ""]
		var type := "int" if name != "move_and_collide" else ("Vector2" if two else "Vector3")
		if a[1] != type:
			err(e.args[0], "PGD0093", "`%s` needs %s. This is a %s." % [name, "an int" if type == "int" else "a " + type, a[1]])
			return ["", ""]
	match name:
		"move_and_collide":
			needs.xf = maxi(needs.xf, 1 if tests else 2)
			needs.time = true
			needs.physics = true
			lower.physics = true
			if not tests:
				_lets_go(e)
			return ["Godot.%s(physics, body, character, %s, time.dt%s)" % ["TestAndCollide" if tests else "MoveAndCollide", a[0], most], "Collision"]
		"get_slide_collision_count":
			return ["character.slid.count", "int"]
		"get_slide_collision":
			return ["character.slid[%s]" % a[0], "Collision"]
		"get_last_slide_collision":
			return ["Godot.LastSlid(character.slid)", "Collision"]
	return ["character.%s" % ("realVelocity" if name == "get_real_velocity" else "lastMotion"), "Vector2" if two else "Vector3"]


# move_and_collide's arguments after its motion: [whether it only tests, how many contacts it keeps as `, 4`], [] where
# one isn't carried, which is said
func _collides_how(e: Dictionary, two: bool) -> Array:
	var args: Array = e.args
	var most := ""
	var ok: bool = args.size() >= 1 and args.size() <= (4 if two else 5)
	if ok and args.size() > 1:
		ok = args[1].k == "bool"
	if ok and args.size() > 2:
		ok = args[2].k == "num" and str(args[2].text).to_float() == (0.08 if two else 0.001)
	if ok and args.size() > 3:
		ok = args[3].k == "bool" and not args[3].value
	if not ok:
		err(e if args.size() < 2 else args[1], "PGD0093", "`move_and_collide` takes the motion, and `true` to only test it, in simulated code. Its margin is the body's Safe Margin%s." % \
			("" if two else ": write Godot's defaults before how many contacts to keep, `move_and_collide(motion, false, 0.001, false, 4)`"))
		return []
	if args.size() == 5:
		var m := expr(args[4])
		if m[1] != "int":
			if m[1] != "":
				err(args[4], "PGD0093", "`move_and_collide` needs an int for how many contacts to keep. This is a %s." % m[1])
			return []
		most = ", " + m[0]
	return [args.size() > 1 and args[1].value, most]


# A move that isn't made (packages/godot): test_move of any body but an Area, and a move_and_collide that only tests of
# one that is no character
#
#     test_move(global_transform, motion)    Godot.TestMove(physics, body, character, body.position, body.rotation, motion)
#                                            Godot.TestMove(physics, world, this, body, ...) of a RigidBody3D
#     move_and_collide(motion, true)         Godot.TestAndCollide(physics, world, this, body, motion)
func _test_call(e: Dictionary, name: String) -> Array:
	var two: bool = info.base in PurrLower.FLAT_BASES
	var character: bool = info.base in ["SimulatedCharacterBody2D", "SimulatedCharacterBody3D"]
	var how := [true, ""]
	var from := ["", ""]
	if name == "test_move":
		if e.args.size() != 2:
			err(e, "PGD0093", "`test_move` takes where the body starts and the motion in simulated code: `test_move(global_transform, motion)`. For what it would meet, use `move_and_collide(motion, true)`.")
			return ["", ""]
		from = _transform_parts(e.args[0], "Write where `test_move` starts as")
		if from[0] == "" or from[1] == "":
			return ["", ""]
	else:
		how = _collides_how(e, two)
		if how.is_empty():
			return ["", ""]
		if not how[0]:
			err(e, "PGD0093", "`move_and_collide` moves a CharacterBody%s only. On %s, use it as a test: `move_and_collide(motion, true)`." % ["2D" if two else "3D", info.name])
			return ["", ""]
	var motion := expr(e.args[-1 if name == "test_move" else 0])
	if motion[0] == "":
		return ["", ""]
	if motion[1] != ("Vector2" if two else "Vector3"):
		err(e.args[-1 if name == "test_move" else 0], "PGD0093", "`%s` needs a %s. This is a %s." % [name, "Vector2" if two else "Vector3", motion[1]])
		return ["", ""]
	needs.xf = maxi(needs.xf, 1)
	needs.physics = true
	lower.physics = true
	var of := "body, character"
	if not character:
		needs.world = maxi(needs.world, 1)
		of = "world, %s, body" % me()
	elif two:
		needs.character = maxi(needs.character, 1)
	else:
		needs.character3d = maxi(needs.character3d, 1)
	if name == "test_move":
		return ["Godot.TestMove(physics, %s, %s, %s, %s)" % [of, from[0], from[1], motion[0]], "bool"]
	return ["Godot.TestAndCollide(physics, %s, %s%s)" % [of, motion[0], how[1]], "Collision"]


# The place and the turn of a transform written out: `global_transform`, `Transform3D(Basis(), at)`, `Transform2D(angle,
# at)`, and any of them `.translated(by)`. ["", ""] for any other, which is said after `says`
func _transform_parts(v: Dictionary, says: String) -> Array:
	if v.k == "paren":
		return _transform_parts(v.e, says)
	if v.k == "name" and v.id == "global_transform":
		return [expr({"k": "name", "id": "global_position", "line": v.line, "col": v.col})[0],
			expr({"k": "name", "id": "rotation" if lower.flat else "quaternion", "line": v.line, "col": v.col, "angle": PurrLowerAngles.TURNS_BY})[0]]
	if v.k == "call" and v.callee.k == "attr" and v.callee.name == "translated" and v.args.size() == 1:
		var of := _transform_parts(v.callee.obj, says)
		var by := expr(v.args[0])
		if of[0] == "" or by[0] == "":
			return ["", ""]
		if by[1] != _vec():
			err(v.args[0], "PGD0089", "`translated` needs a %s. This is a %s." % [_vec(), by[1]])
			return ["", ""]
		return ["(%s + %s)" % [of[0], by[0]], of[1]]
	var made: bool = v.k == "call" and v.callee.k == "name" and v.args.size() == 2
	if lower.flat:
		if not made or v.callee.id != "Transform2D":
			err(v, "PGD0089", "%s `global_transform` or `Transform2D(angle, position)`." % says)
			return ["", ""]
		var angle := expr(v.args[0])
		var place := expr(v.args[1])
		if angle[1] != "float" or place[1] != "Vector2":
			err(v, "PGD0089", "%s `Transform2D(angle, position)`, using a float and a Vector2." % says)
			return ["", ""]
		return [place[0], angle[0]]
	if not made or v.callee.id != "Transform3D":
		err(v, "PGD0089", "%s `global_transform` or `Transform3D(Basis(), position)`." % says)
		return ["", ""]
	var basis: Dictionary = v.args[0]
	var turn := ""
	var whole: bool = basis.k == "call" and basis.callee.k == "name" and basis.callee.id == "Basis"
	if (whole and basis.args.is_empty()) or (basis.k == "attr" and basis.obj.k == "name" and basis.obj.id == "Basis" and basis.name == "IDENTITY"):
		turn = "quaternion.identity"
	elif whole and basis.args.size() == 1:
		var q := expr(basis.args[0])
		turn = q[0] if q[1] == "Quaternion" else ""
	if turn == "":
		err(basis, "PGD0089", "Rotate the body with `Basis()` or `Basis(quaternion)`." if says.begins_with("Write") else "Rotate the shape query with `Basis()` or `Basis(quaternion)`.")
		return ["", ""]
	var at := expr(v.args[1])
	if at[1] != "Vector3":
		err(v.args[1], "PGD0089", "The position in a shape query's transform must be a Vector3." if says.begins_with("Place") else "The position in a Transform3D must be a Vector3.")
		return ["", ""]
	return [at[0], turn]


# A KinematicCollision2D or 3D an expression is, "" for any other: a local that holds one, or a call that gives one
func _collision_of(e: Dictionary) -> String:
	if e.k == "paren":
		return _collision_of(e.e)
	if e.k == "name" and locals.get(e.id, "") == "Collision":
		return renamed.get(e.id, e.id)
	if e.k == "call" and (e.callee.k == "name" or (e.callee.k == "attr" and e.callee.obj.k == "name" and e.callee.obj.id == "self")):
		if (e.callee.id if e.callee.k == "name" else e.callee.name) in ["move_and_collide", "get_slide_collision", "get_last_slide_collision"]:
			var r := expr(e)
			return r[0] if r[1] == "Collision" else ""
	return ""


func _collision_call(e: Dictionary, of: String, name: String) -> Array:
	# A 3D one's methods take which of its contacts first: the collision's own is index 0
	var args: Array = e.args
	var one := of
	if not lower.flat and not args.is_empty() and name in ["get_normal", "get_position", "get_collider", "get_angle"]:
		if _const_int(args[0]) != 0:
			var at := expr(args[0])
			if at[1] != "int":
				if at[1] != "":
					err(args[0], "PGD0093", "`%s` needs an int for which contact it asks. This is a %s." % [name, at[1]])
				return ["", ""]
			one = "%s.contacts[%s]" % [of, at[0]]
		args = args.slice(1)
	if name == "get_collision_count" and not lower.flat and args.is_empty():
		return ["%s.contacts.count" % of, "int"]
	if name == "get_angle" and args.size() <= 1:
		var up := ["float2(0.0, -1.0)" if lower.flat else "float3(0.0, 1.0, 0.0)", _vec()]
		if args.size() == 1:
			up = expr(args[0])
		if up[0] == "":
			return ["", ""]
		return ["Math.Acos(Math.Clamp(Math.Dot(%s.normal, %s), -1.0, 1.0))" % [one, up[0]], "float"]
	if not COLLISION_METHODS.has(name) or not args.is_empty():
		err(e, "PGD0093", "A simulated collision has `get_normal()`, `get_position()`, `get_collider()`, `get_travel()`, `get_remainder()`%s and `get_angle()`." % ("" if lower.flat else ", `get_collision_count()`"))
		return ["", ""]
	var m: Array = COLLISION_METHODS[name]
	return ["%s.%s" % [one, m[0]], m[1] if m[1] != "" else _vec()]


# What a condition makes of a value: a collision is whether there was one, as Godot's is null for none
static func _there(r: Array) -> Array:
	return [r[0] + ".there", "bool"] if r[1] == "Collision" else r


# Whether a node is still in the match. A freed one is null in Godot (`target == null`, `if target:`,
# `is_instance_valid(target)`), so the World is asked and not whether the reference was ever set. A SimulatedComponent
# (`type`) may be freed while the node it was on stays.
func _exists(entity: String, type := "") -> String:
	needs.world = maxi(needs.world, 1)
	var cls := _component_class(type)
	return "world.Exists(%s)" % entity if cls == "" else "world.Has<%s>(%s)" % [cls, entity]


# The class of the SimulatedComponent a value of `type` is, "" for any other. In Godot it's a node of its own under the
# one it adds to, and in the match a part of that one's entity: what asks for its parent has that entity, and what frees
# it takes that part off
func _component_class(type: String) -> String:
	var cls := type.substr(7) if type.begins_with("Entity:") else ""
	return cls if lower._classes.has(cls) and lower._classes[cls].base == "SimulatedComponent" else ""


# `queue_free()` of the node `entity` is: with a SimulatedComponent go the parts of the classes it extends, and of those
# that extend it, as it may be one of them
func _freed(entity: String, type: String) -> Array:
	var cls := _component_class(type)
	if cls == "":
		return ["%s.Destroy()" % entity, "void"]
	var parts: Array = lower._classes[cls].chain.duplicate()
	parts.reverse()
	for other: String in lower._classes:
		if other != cls and cls in lower._classes[other].chain:
			parts.append(other)
	return ["%s.Remove(%s)" % [entity, ", ".join(parts)], "void"]


# What GDScript takes as a condition: a number or a vector is true where it isn't zero, a node where it's there, a
# String where it has text. `inside`: as a part of a longer one
func _truth(r: Array, inside := false) -> Array:
	r = _number(r)
	if r[0] != "" and r[1].begins_with("Entity"):
		return [_exists(r[0], r[1]), "bool"]
	if r[0] != "" and r[1] == "PackedScene":
		var text := "%s >= 0" % _under(r[0], _HOLDS[">="])
		return ["(%s)" % text if inside else text, "bool"]
	if r[0] != "" and (r[1] in ["int", "float", "String"] or r[1].begins_with("Vector")):
		var text := "%s != %s" % [_under(r[0], _HOLDS["=="]), {"int": "0", "float": "0.0", "String": "\"\""}.get(r[1], "default")]
		return ["(%s)" % text if inside else text, "bool"]
	if r[0] != "" and (r[1].begins_with("Array[") or r[1].begins_with("Dictionary[")):   # `if tags:`, true where it holds anything
		var text := "%s.count > 0" % _under(r[0], _ALONE)
		return ["(%s)" % text if inside else text, "bool"]
	if r[0] != "" and (r[1] == PurrLowerTiles.DATA or lower.resources.is_one(r[1])):
		var text := "%s != default" % _under(r[0], _HOLDS["=="])
		return ["(%s)" % text if inside else text, "bool"]
	return _there(r)


# An expression as a condition. null is false in one, so there `x if c else null` is `c and x`
func _yes(e: Dictionary, inside := false) -> Array:
	var i := PurrLowerLists.written(e)
	if i.k != "ternary" or i.has("data") or not _gives_null(i):
		return _truth(expr(e), inside)
	var at := {"line": i.line, "col": i.col}
	if not "null" in [PurrLowerLists.written(i.a).k, PurrLowerLists.written(i.b).k]:   # `(x if c else null) if d else y`
		return expr(i.merged({"a": at.merged({"k": "yes", "e": i.a}), "b": at.merged({"k": "yes", "e": i.b})}, true))
	var within := func(of: Dictionary) -> Dictionary: return at.merged({"k": "paren", "e": of}) if of.k in ["binary", "ternary"] else of
	var c: Dictionary = within.call(i.cond)
	var x: Dictionary = i.a
	if PurrLowerLists.written(i.a).k == "null":
		c = at.merged({"k": "unary", "op": "not", "e": c})
		x = i.b
	var r := expr(at.merged({"k": "binary", "op": "and", "l": c, "r": within.call(x)}))
	return ["(%s)" % r[0] if inside and r[0] != "" else r[0], r[1]]


# Whether an expression may give null by a ternary's side
static func _gives_null(e: Dictionary) -> bool:
	e = PurrLowerLists.written(e)
	return e.k == "null" or e.k == "ternary" and (_gives_null(e.a) or _gives_null(e.b))


# What Godot makes of a text as a whole number: its digits up to a dot, and a `-` before them
func _int_of(text: String) -> String:
	lower._extra_helpers["ToInt"] = "    int ToInt(string s)\n    {\n        mut int whole = 0;\n        mut int sign = 1;\n        for (mut int i = 0; i < s.length; i++)\n        {\n            string one = s.Substring(i, 1);\n            int digit = \"0123456789\".IndexOf(one);\n            if (one == \".\") break;\n            if (digit >= 0) whole = whole * 10 + digit;\n            else if (whole == 0 && one == \"-\") sign = -sign;\n        }\n        return whole * sign;\n    }"
	return "Godot.ToInt(%s)" % text


# ...and as a float: the number it begins with
func _float_of(text: String) -> String:
	lower._extra_helpers["ToFloat"] = "    float ToFloat(string s)\n    {\n        string text = s.Trim();\n        for (mut int n = text.length; n > 0; n--) if (float.TryParse(text.Substring(0, n), out var f)) return f;\n        return 0.0;\n    }"
	return "Godot.ToFloat(%s)" % text


# A call on this node: Godot's own methods it has in the match, and the class's helpers; [] for none of those
func _own_call(e: Dictionary, name: String) -> Array:
	if name in ["to_global", "to_local"]:
		return _frame_call(e, name, {"k": "name", "id": "self", "line": e.line, "col": e.col}, "")
	var moved := _move_call(e, name)
	if not moved.is_empty():
		return moved
	var turned := PurrLowerOff.call_on(self, e, [me(), "Entity:" + info.get("name", "")], name) if name == "can_process" and not info.is_empty() else []
	if not turned.is_empty():
		return turned
	if name == "test_move" and PurrLower.BASES.get(info.get("base", ""), "") in ["Dynamic", "Kinematic", "Character"] \
			or name == "move_and_collide" and PurrLower.BASES.get(info.get("base", ""), "") in ["Dynamic", "Kinematic"]:
		return _test_call(e, name)
	if COLLIDES.has(name) and info.get("base", "") in ["SimulatedCharacterBody2D", "SimulatedCharacterBody3D"]:
		return _collides_call(e, name, info.base == "SimulatedCharacterBody2D")
	if name == "get_gravity" and info.get("base", "") in ["SimulatedCharacterBody2D", "SimulatedCharacterBody3D"]:
		if not e.args.is_empty():
			err(e, "PGD0093", "`get_gravity` takes no arguments. It is the project's gravity.")
			return ["", ""]
		needs.physics = true
		lower.physics = true
		return ["physics.gravity", "Vector2" if info.base == "SimulatedCharacterBody2D" else "Vector3"]
	if info.get("base", "") in PurrLower.FLAT_BASES:
		var flat := _own_call_2d(e, name)
		if not flat.is_empty():
			return flat
	if info.get("base", "") == "SimulatedCharacterBody3D":
		var states3d := {
			"is_on_floor": ["character.onFloor", "bool"], "is_on_wall": ["character.onWall", "bool"],
			"is_on_ceiling": ["character.onCeiling", "bool"],
			"is_on_floor_only": ["(character.onFloor && !character.onWall && !character.onCeiling)", "bool"],
			"is_on_wall_only": ["(character.onWall && !character.onFloor && !character.onCeiling)", "bool"],
			"is_on_ceiling_only": ["(character.onCeiling && !character.onFloor && !character.onWall)", "bool"],
			"get_floor_normal": ["character.floorNormal", "Vector3"], "get_wall_normal": ["character.wallNormal", "Vector3"],
			"get_platform_velocity": ["character.floorVelocity", "Vector3"],
		}
		if states3d.has(name):
			if not e.args.is_empty():
				err(e, "PGD0093", "`%s` takes no arguments. Set `velocity` to move the character." % name)
				return ["", ""]
			needs.character3d = maxi(needs.character3d, 1)
			return states3d[name]
		if name == "move_and_slide":
			if not e.args.is_empty():
				err(e, "PGD0093", "`move_and_slide` takes no arguments. Set `velocity` to move the character.")
				return ["", ""]
			needs.xf = 2
			needs.character3d = 2
			needs.time = true
			needs.physics = true
			_lets_go(e)
			return ["Godot.MoveAndSlide(physics, body, character, time.dt)", "bool"]
	match name:
		"queue_free":
			return _freed(me(), "Entity:" + info.get("name", ""))
		"reparent":
			return _reparent_call(e, me(), "Entity:" + info.get("name", ""), true)
		"get_parent", "get_child_count", "get_child":
			return _hierarchy_call(e, me(), "Entity:" + info.get("name", ""), name)
		"apply_central_impulse", "apply_impulse", "apply_central_force", "apply_force", "apply_torque_impulse", "apply_torque":
			if not body_class:
				return []
			if info.base not in PurrLower.RIGID_3D:
				err(e, "PGD0094", "`%s` is only for a RigidBody3D. %s extends %s." % [name, info.name, info.base])
				return ["", ""]
			needs.xf = 2
			return _force_3d(e, name, "body.")
		"give_ownership":
			if e.args.size() != 1:
				err(e, "PGD0100", "`give_ownership` takes one player: `give_ownership(player)`.")
				return ["", ""]
			return ["%s.Add(Owner { player = %s })" % [me(), _as_player_id(expr(e.args[0]))], "void"]
		"remove_ownership":
			if not e.args.is_empty():
				err(e, "PGD0100", "`remove_ownership()` takes no arguments.")
				return ["", ""]
			return ["%s.Remove(Owner)" % me(), "void"]
		"set_multiplayer_authority":
			err(e, "PGD0100", "Use `give_ownership(player)` or `remove_ownership()` instead of `set_multiplayer_authority` on a simulated node.")
			return ["", ""]
		"get_multiplayer_authority":
			err(e, "PGD0100", "Read `owner_id` instead of `get_multiplayer_authority()` on a simulated node.")
			return ["", ""]
	# Its own functions, then those it inherits, nearest first; an ancestor's copied as a class's is that class's
	var chain: Array = info.get("chain", [info.get("name", "")])
	for i in range(chain.size() - 1, -1, -1):
		var cls: String = chain[i]
		if not lower._classes.has(cls):
			continue
		var ci: Dictionary = lower._classes[cls]
		var copy: Dictionary = ci.copies.get(name, {})
		if lower.hears_velocity(cls, name):
			var its: Dictionary = copy if not copy.is_empty() else lower._nearest([cls], name)
			if its.is_empty():
				continue
			called[name] = true
			if not planning:
				lower._want_super(cls, its)
			return _helper_call(e, its, cls, "%s_%s_Super" % [cls, name])
		if not copy.is_empty() and not ci.cmd_names.has(name) and not name.begins_with("_") and not ci.bound_sim.has(name):
			called[name] = true
			return _helper_call(e, copy, cls)
		for f in ci.funcs:
			if f.name == name and (ci.cmd_names.has(name) or f.get("rpc", false)):
				err(e, "PGD0072", "Simulated code can't call command `%s`. Call a helper, or send it from local code with `Simulated.send_command(node.%s, [...])`." % [name, name])
				return ["", ""]
			if f.name == name and f.read and not name.begins_with("_") and not ci.bound_sim.has(name) and not ci.bound_local.has(name):
				called[name] = true
				return _helper_call(e, f, cls)
	return []


const PHYSICS_BODY_TYPES := [
	"SimulatedVehicleBody3D", "VehicleBody3D", "VehicleWheel3D",
	"SimulatedRigidBody3D", "SimulatedAnimatableBody3D", "SimulatedCharacterBody3D", "SimulatedArea3D",
	"RigidBody3D", "AnimatableBody3D", "CharacterBody3D", "StaticBody3D", "Area3D", "PhysicsBody3D", "CollisionObject3D",
	"SimulatedRigidBody2D", "SimulatedAnimatableBody2D", "SimulatedCharacterBody2D", "SimulatedArea2D",
	"RigidBody2D", "AnimatableBody2D", "CharacterBody2D", "StaticBody2D", "Area2D", "PhysicsBody2D", "CollisionObject2D",
]


func _physics_body_of(node_expr: Dictionary, ctx_type: String, is_self: bool) -> String:
	if is_self:
		if not node_expr.is_empty() and node_expr.k == "name" and sys_params.has(node_expr.id):
			var sp_base: String = sys_params[node_expr.id].base
			if PurrLower.BASES.get(sp_base, "") != "":
				return sp_base
		elif body_class:
			return "%s (%s)" % [info.name, info.base]
		return ""
	if ctx_type.begins_with("Entity:"):
		var cls := ctx_type.substr(7)
		if lower._classes.has(cls) and PurrLower.BASES.get(lower._classes[cls].base, "") != "":
			return "%s (%s)" % [cls, lower._classes[cls].base]
	if node_expr.is_empty():
		return ""
	if node_expr.k == "name":
		var id: String = node_expr.id
		if id == "self" and body_class:
			return "%s (%s)" % [info.name, info.base]
		if sys_params.has(id) and PurrLower.BASES.get(sys_params[id].base, "") != "":
			return sys_params[id].base
		if local_raw_types.has(id) and str(local_raw_types[id]) in PHYSICS_BODY_TYPES:
			return str(local_raw_types[id])
		if not info.is_empty():
			var owner_cls := lower.declaring(info.name, "fields", id)
			if owner_cls != "":
				var ft: String = lower._classes[owner_cls].fields[id].type
				if ft in PHYSICS_BODY_TYPES:
					return ft
	elif node_expr.k == "attr" and node_expr.obj.k == "name" and node_expr.obj.id == "self" and not info.is_empty():
		var owner_cls := lower.declaring(info.name, "fields", node_expr.name)
		if owner_cls != "":
			var ft: String = lower._classes[owner_cls].fields[node_expr.name].type
			if ft in PHYSICS_BODY_TYPES:
				return ft
	elif node_expr.k == "binary" and node_expr.op == "as" and node_expr.r.k == "name" and str(node_expr.r.id) in PHYSICS_BODY_TYPES:
		return str(node_expr.r.id)
	return ""


func _reparent_call(e: Dictionary, target_expr: String, target_type: String, is_self: bool, target_node: Dictionary = {}, pre_args = null) -> Array:
	if not e.args.is_empty() and is_tree_root(e.args[0]):
		return _keep_call(e, target_expr, target_type, is_self)
	if e.args.size() < 1 or e.args.size() > 2:
		err(e, "PGD0104", "`reparent` takes a parent and an optional bool: `reparent(parent)`, `reparent(parent, false)`, or `reparent(null)` to detach.")
		return ["", ""]
	var part := _component_class(target_type)
	if part != "":
		err(e, "PGD0104", "%s is a SimulatedComponent, which stays on its node in the match. To move that node, write `%s.reparent(...)`." % [part, _its_node(e)])
		return ["", ""]
	var self_body := _physics_body_of(target_node, target_type, is_self)
	if self_body != "":
		err(e, "PGD0104", "Cannot reparent physics body %s. Reparent a visual child in a view." % self_body)
		return ["", ""]
	var p: Array = pre_args[0] if pre_args != null else expr(e.args[0])
	if p[0] == "":
		return ["", ""]
	if p[1] != "Null" and not p[1].begins_with("Entity"):
		err(e.args[0], "PGD0104", "`reparent` needs a simulated node or `null`. This is a %s." % p[1])
		return ["", ""]
	if p[1] != "Null":
		var parent_body := _physics_body_of(e.args[0], p[1], false)
		if parent_body != "":
			err(e.args[0], "PGD0104", "A physics body (%s) cannot be a simulated parent. Use a SimulatedIdentity." % parent_body)
			return ["", ""]
	var keep_arg := ""
	var keep_is_true := true
	if e.args.size() == 2:
		var k: Array = pre_args[1] if pre_args != null else expr(e.args[1])
		if k[0] == "":
			return ["", ""]
		if k[1] != "bool":
			err(e.args[1], "PGD0104", "`keep_global_transform`, the second argument of `reparent`, must be a bool. This is a %s." % k[1])
			return ["", ""]
		if e.args[1].k == "bool":
			if e.args[1].value:
				keep_is_true = true
			else:
				keep_is_true = false
				keep_arg = ", false"
		else:
			keep_is_true = false
			keep_arg = ", " + k[0]
	if keep_is_true and not is_self and _has_call(target_node) and lower.angles.keeps(_angle_keys(e, target_expr, target_type)):
		target_expr = _once(target_node, target_expr, target_type, "node")   # named again by _lets_go
	if keep_is_true:
		_reparented_keep[target_expr] = true
	else:
		_reparented_keep.erase(target_expr)
		PurrLowerPlain.note(lower, target_type)
	if keep_is_true:
		_lets_go(e, "" if is_self and not info.is_empty() else target_expr, target_type)
	_note_type(target_expr, target_type)
	if not lower.plain.is_empty():   # It may stand on a plain node, which it's off then
		needs.world = 2
		var to := _once(e.args[0], p[0], "Entity", "to")
		if keep_arg.length() > 2 and e.args[1].k != "bool":
			keep_arg = ", " + _once(e.args[1], keep_arg.trim_prefix(", "), "bool", "keep")
		target_expr = _once(target_node, target_expr, "Entity", "on")   # (last, as Godot has what a call is given first)
		return ["%s.SetParent(%s%s); PlainParents.GodotLeaves(world, %s, %s, %s)" % [target_expr, to, keep_arg, target_expr, "default" if p[1] == "Null" else to,
			"true" if keep_is_true else keep_arg.trim_prefix(", ")], "void"]
	return ["%s.SetParent(%s%s)" % [target_expr, p[0], keep_arg], "void"]


# `get_tree().current_scene.scene_file_path` and `.name`: the scene the match last changed to (SceneLoads.Scenes,
# handed down as a class's statics are, and the code's callers with it), the same on every machine and rolled back with
# the match. The rest of the node reaches this machine's tree, and is refused with what to write
func _scene_read(e: Dictionary, name: String, target: bool) -> Array:
	if target:
		err(e, "PGD0112", "`get_tree().current_scene.%s` is read in simulated code, not set. Change the scene with `get_tree().change_scene_to_file(\"res://level_2.tscn\")`." % name)
		return ["", ""]
	if name == "scene_file_path" or name == "name":
		lower.levels_used = true
		needs.statics[PurrLower.SCENES] = maxi(needs.statics.get(PurrLower.SCENES, 0), 1)
		return ["Godot.Levels.%s(sceneLoads)" % ("ScenePath" if name == "scene_file_path" else "SceneName"), "String"]
	err(e, "PGD0112", "`get_tree().current_scene.%s` reaches the scene's nodes as this machine holds them, which the match doesn't. Read which scene the match has with `scene_file_path` or `name`, and find its nodes with `Simulated.find_all(Type)`." % name)
	return ["", ""]


## `get_tree()` (or `self.get_tree()`)
static func is_get_tree(e: Dictionary) -> bool:
	return PurrLowerMade.is_get_tree(e)


## `get_tree().root`, the tree's root window, which a scene change doesn't free
static func is_tree_root(e: Dictionary) -> bool:
	return PurrLowerMade.tree_of(e) == "root"


# `reparent(get_tree().root)`: Godot's way to keep a node when the scene changes, which in simulated code is the match's:
# the node's entity, with what is under it, leaves its scene, as Unity's DontDestroyOnLoad.
# Where the scene file shows the node isn't at its scene's top the build says so (PurrLower._keeps_nested); where only
# the running match knows (made under another node), the match says these words once, and the node stays in its scene
func _keep_call(e: Dictionary, target_expr: String, target_type: String, is_self: bool) -> Array:
	if e.args.size() > 2:
		err(e, "PGD0114", "`reparent(get_tree().root)` keeps the node when the scene changes, and takes nothing more than `keep_global_transform`: `reparent(get_tree().root)`.")
		return ["", ""]
	if e.args.size() == 2:
		var k := expr(e.args[1])
		if k[0] == "":
			return ["", ""]
		if k[1] != "bool":
			err(e.args[1], "PGD0104", "`keep_global_transform`, the second argument of `reparent`, must be a bool. This is a %s." % k[1])
			return ["", ""]
	var cls := target_type.substr(7) if target_type.begins_with("Entity:") and PurrLower.moving_body(target_type.substr(7)) == "" else ""
	if _component_class(target_type) != "":
		err(e, "PGD0114", "A SimulatedComponent can't be kept when the scene changes: it is part of its node. Keep the node, `get_parent().reparent(get_tree().root)` in its script.")
		return ["", ""]
	if cls != "" and _emitting() and not lower.keeps.has(cls):
		lower.keeps[cls] = {"file": lower._file, "line": e.get("line", 0)}
	var named := cls if cls != "" else "A node"
	var who := ("%s (%s:%d) keeps itself" if is_self else "%s kept at %s:%d is kept") % [named, lower._file, e.get("line", 0)]
	var words := "%s with `reparent(get_tree().root)`, but it isn't at the top of its scene: it is under another node. Only a node at the top of its scene is kept when the scene changes, so this one stays in its scene. Keep the node at the top that it's under instead, or make this one a child of the scene's root." % who
	var keep := "Scene.Keep(%s, \"%s\")" % [target_expr, PurrLower._escape_str(words)]
	if not lower.levels_change:
		return [keep, "void"]
	_ahead.append({"text": keep + ";", "line": e.line})   # ...and then what goes with it and is under nothing
	return ["Godot.KeepParts(%s)" % target_expr, "void"]


# How a call on a SimulatedComponent says the node it's on
func _its_node(e: Dictionary) -> String:
	var on: Dictionary = e.callee.get("obj", {})
	return ("%s." % on.id if on.get("k", "") == "name" else "") + "get_parent()"


func _hierarchy_call(e: Dictionary, target_expr: String, type: String, name: String, pre_args = null) -> Array:
	var part := _component_class(type)
	if part != "" and name != "get_parent":
		err(e, "PGD0104", "`%s` asks for what is under %s, a SimulatedComponent, and the match has no nodes there. For what is under the node it's on, write `%s.%s`." % [name, part,
			_its_node(e), "get_child_count()" if name == "get_child_count" else "get_child(0)"])
		return ["", ""]
	match name:
		"get_parent":
			if not e.args.is_empty():
				err(e, "PGD0104", "`get_parent()` takes no arguments.")
				return ["", ""]
			if part != "":
				return [target_expr, "Entity"]   # The node it's on
			needs.world = maxi(needs.world, 1)
			return ["world.Parent(%s)" % target_expr, "Entity"]
		"get_child_count":
			if not e.args.is_empty():
				err(e, "PGD0104", "`get_child_count()` takes no arguments.")
				return ["", ""]
			needs.world = maxi(needs.world, 1)
			return ["world.ChildCount(%s)" % target_expr, "int"]
		"get_child":
			if e.args.size() != 1:
				err(e, "PGD0104", "`get_child(idx)` takes one integer index.")
				return ["", ""]
			var idx: Array = pre_args[0] if pre_args != null else expr(e.args[0])
			if idx[0] == "":
				return ["", ""]
			if idx[1] != "int":
				err(e.args[0], "PGD0104", "`get_child(idx)` needs an int index. This is a %s." % idx[1])
				return ["", ""]
			needs.world = maxi(needs.world, 1)
			return ["world.Child(%s, %s)" % [target_expr, idx[0]], "Entity"]
	return ["", ""]


# Godot's forces on a 3D rigid body, whose Body's fields are behind `of` ("body.", or "edited." of another node's). A
# force is the step's: its impulse over the tick, as Godot's lasts one physics frame. The step's damping leaves it whole and
# takes its share of an impulse (Godot.Kept). `at` is from where the body is, in the world's axes, and there where it isn't
# given. The push turns the body about its center of mass (packages/godot).
#
#     apply_central_impulse(j)          body.impulse += (j) * Godot.Kept(body.linearDamping, time.dt)
#     apply_central_force(f)            body.impulse += (f) * time.dt
#     apply_impulse(j, at)              Godot.ImpulseAt(physics, body, j, at, time.dt)
#     apply_force(f, at)                Godot.PushAt(physics, body, (f) * time.dt, at)
#     apply_torque_impulse(t)           body.angularImpulse += (t) * Godot.Kept(body.angularDamping, time.dt)
const FORCES := {"apply_central_impulse": [1, 1, false], "apply_impulse": [1, 2, false], "apply_central_force": [1, 1, true],
	"apply_force": [1, 2, true], "apply_torque_impulse": [1, 1, false], "apply_torque": [1, 1, true]}

func _force_3d(e: Dictionary, name: String, of: String, other := "") -> Array:
	var f: Array = FORCES[name]
	var n: int = e.args.size()
	if n < f[0] or n > f[1]:
		err(e, "PGD0094", "`%s` needs %s." % [name, "a Vector3 and an offset from the body's origin (`%s(Vector3(0, 10, 0), Vector3(1, 0, 0))`)" % name if f[1] == 2 else "a Vector3"])
		return ["", ""]
	var given := []
	for v: Array in _pushed(e):
		if v[0] == "":
			return ["", ""]
		if v[1] != "Vector3":
			err(e.args[given.size()], "PGD0094", "`%s` needs a Vector3. This is a %s." % [name, v[1]])
			return ["", ""]
		given.append(v[0])
	needs.time = true
	var change := "%s%s += (%%s) * %s" % [of, "angularImpulse" if "torque" in name else "impulse", _share(f[2], "torque" in name, of)]
	var values := [given[0]]
	if f[1] == 2:
		needs.physics = true
		lower.physics = true
		change = ("Godot.PushAt(physics, %s, (%%s) * time.dt, %%s)" if f[2] else "Godot.ImpulseAt(physics, %s, %%s, %%s, time.dt)") % of.trim_suffix(".")
		values.append(given[1] if n == 2 else "float3(0, 0, 0)")
	if other != "":
		return [_edited("Box3D.Body", other, change + ";", values), "void"]
	return [change % values, "void"]


# What a push is times: a force lasts the tick, and an impulse is damped with the body
func _share(force: bool, torque: bool, of: String) -> String:
	return "time.dt" if force else "Godot.Kept(%s%s, time.dt)" % [of, "angularDamping" if torque else "linearDamping"]


# The same of a 2D rigid body, whose turns are amounts
#
#     apply_central_impulse(j)          body.impulse += (j) * Godot.Kept(body.linearDamping, time.dt)
#     apply_impulse(j, at)              Godot.ImpulseAt(physics, body, j, at, time.dt)
#     apply_force(f, at)                Godot.PushAt(physics, body, (f) * time.dt, at)
#     apply_torque_impulse(t)           body.turn += (t) * Godot.Kept(body.angularDamping, time.dt)
func _force_2d(e: Dictionary, name: String, of: String, other := "") -> Array:
	var f: Array = FORCES[name]
	var n: int = e.args.size()
	var torque := "torque" in name
	if n < f[0] or n > f[1]:
		err(e, "PGD0094", "`%s` needs %s." % [name, "a Vector2 and an offset from the body's origin (`%s(Vector2(0, -100), Vector2(8, 0))`)" % name if f[1] == 2 else ("an amount (float)" if torque else "a Vector2")])
		return ["", ""]
	var given := _pushed(e)
	if given.any(func(v: Array) -> bool: return v[0] == ""):
		return ["", ""]
	var a: Array = given[0]
	if a[1] != ("float" if torque else "Vector2") and not (torque and a[1] == "int"):
		err(e.args[0], "PGD0094", "`%s` needs %s. This is a %s." % [name, "a float" if torque else "a Vector2", a[1]])
		return ["", ""]
	if n == 2 and given[1][1] != "Vector2":
		err(e.args[1], "PGD0094", "The position in `%s` must be a Vector2 offset from the body's origin. This is a %s." % [name, given[1][1]])
		return ["", ""]
	needs.time = true
	var change := "%s%s += (%%s) * %s" % [of, "turn" if torque else "impulse", _share(f[2], torque, of)]
	var values := [a[0]]
	if f[1] == 2:
		needs.physics = true
		lower.physics = true
		change = ("Godot.PushAt(physics, %s, (%%s) * time.dt, %%s)" if f[2] else "Godot.ImpulseAt(physics, %s, %%s, %%s, time.dt)") % of.trim_suffix(".")
		values.append(given[1][0] if n == 2 else "float2(0, 0)")
	return [change % values if other == "" else _edited("Box2D.Body", other, change + ";", values), "void"]


# What a push is given: itself, and where it pushes if that's said. What either calls is called once and before the push
# is made, the push's first
func _pushed(e: Dictionary) -> Array:
	var given := _in_turn(e.args, func(i: int) -> Array:
		var v := expr(e.args[i])
		return [_once(e.args[i], v[0], v[1], "at"), v[1]] if i == 1 and v[0] != "" else v)
	if given.size() == 2 and given[0][0] != "":
		given[0] = [_once(e.args[0], given[0][0], given[0][1], "push"), given[0][1]]
	return given


# Godot's own methods of a 2D body this node is: a RigidBody2D's forces and impulses (a force is the step's: its
# impulse over the tick, as Godot's apply_force lasts one physics frame), a CharacterBody2D's move_and_slide and what
# its last move met. [] for none of these
#
#     apply_impulse(j, at)              _force_2d
#     move_and_slide()                  Godot.MoveAndSlide(physics, body, character, time.dt)
#     is_on_floor()                     character.onFloor
func _own_call_2d(e: Dictionary, name: String) -> Array:
	var rigid: bool = info.base == "SimulatedRigidBody2D"
	var character: bool = info.base == "SimulatedCharacterBody2D"
	var n: int = e.args.size()
	if FORCES.has(name):
		if not rigid:
			err(e, "PGD0094", "`%s` is only for a RigidBody2D. %s extends %s%s." % [name, info.name, info.base, ", which moves with `velocity` and `move_and_slide()`" if character else ""])
			return ["", ""]
		needs.xf = 2
		return _force_2d(e, name, "body.")
	var states := {"is_on_floor": ["character.onFloor", "bool"], "is_on_wall": ["character.onWall", "bool"],
		"is_on_ceiling": ["character.onCeiling", "bool"], "is_on_floor_only": ["(character.onFloor && !character.onWall && !character.onCeiling)", "bool"],
		"is_on_wall_only": ["(character.onWall && !character.onFloor && !character.onCeiling)", "bool"],
		"is_on_ceiling_only": ["(character.onCeiling && !character.onFloor && !character.onWall)", "bool"],
		"get_floor_normal": ["character.floorNormal", "Vector2"], "get_wall_normal": ["character.wallNormal", "Vector2"],
			"get_platform_velocity": ["character.floorVelocity", "Vector2"]}
	if name == "move_and_slide" or states.has(name):
		if not character:
			err(e, "PGD0093", "`%s` is only for a CharacterBody2D. %s extends %s." % [name, info.name, info.base])
			return ["", ""]
		if n != 0:
			err(e, "PGD0093", "`%s` takes no arguments. Set `velocity` to move the character." % name)
			return ["", ""]
		if states.has(name):
			needs.character = maxi(needs.character, 1)
			return states[name]
		needs.xf = 2
		needs.character = 2
		needs.time = true
		needs.physics = true
		lower.physics = true
		_lets_go(e)
		return ["Godot.MoveAndSlide(physics, body, character, time.dt)", "bool"]
	return []


# `enemy.is_alive()`, `target.score_for(player)`, `target.hit(2)`: a helper of another node's class (or one it inherits),
# run for that node: `Enemy_hit(2) at self.target`. purrc hands it that node's components, in an Edit of those it changes,
# and what it has of the match from this code. Where classes under `other` write it
# again, the call is of the function that picks one by the node's class. [] for none.
func _other_call(e: Dictionary, o: String, other: String, name: String, texts: PackedStringArray, call_args := []) -> Array:
	var variants := _variants(other, name)
	if variants.is_empty():
		return []
	var cls: String = variants[0][0]
	var found: Dictionary = variants[0][1]
	if lower._classes[cls].cmd_names.has(found.name) or found.get("rpc", false):
		err(e, "PGD0072", "Simulated code can't call command `%s`. Call a helper, or send it from local code with `Simulated.send_command(node.%s, [...])`." % [name, name])
		return ["", ""]
	if _worker_called(e, found, cls) or not _takes(e, found):
		return ["", ""]
	for v in variants:
		_site(e, "%s.%s" % [v[0], v[1].name])
	PurrLowerAliases.handed(self, e, found.name)
	var adj_texts := texts.duplicate()
	for ai in call_args.size():
		if ai < found.params.size():
			var p_ctx := lower.param_ctx_type(cls, found.name, ai, found.params[ai].type)
			if PurrLower.has_player_type(p_ctx) and ai < e.args.size():
				note_nobody("param:%s.%s.%d" % [cls, found.name, ai], found.params[ai].name, e.args[ai])
			if PurrLower.has_player_type(call_args[ai][1]) and PurrLower.merge_player_type(p_ctx, call_args[ai][1]) != p_ctx:
				if not planning:
					for v in variants:
						var vp: Array = v[1].params
						if ai < vp.size():
							var vc_t := lower.param_ctx_type(v[0], v[1].name, ai, vp[ai].type)
							lower.note_player("param:%s.%s.%d" % [v[0], v[1].name, ai], vc_t, call_args[ai][1])
			elif p_ctx == "PlayerID" and call_args[ai][1] == "int":
				adj_texts[ai] = _as_player_id(call_args[ai])
			else:
				adj_texts[ai] = _kept_as([adj_texts[ai], call_args[ai][1]], p_ctx)
	var written: Dictionary = lower.written_params(cls, found.name)
	var parts := _parts(e, written)
	for ai in written:
		if ai < e.args.size() and not parts.has(ai):
			adj_texts[ai] = _handed_over(e, ai, found, cls, parts, call_args[ai])[0]
	for ai in parts:
		adj_texts[ai] = _part(e, parts[ai], [adj_texts[parts[ai].object], call_args[parts[ai].object][1]])[0]
	adj_texts.append_array(PackedStringArray(_defaults(e, found, cls)))
	return _for_node(o, other, name, variants, adj_texts)


# The helper `name` a node of `other` runs: its class's or the nearest ancestor's first, then that of each class under
# `other` that writes it again, whose nodes run theirs, as Godot's do: [[class, function], ...], [] for none
func _variants(other: String, name: String) -> Array:
	if not lower._classes.has(other) or name.begins_with("_"):
		return []
	var found: Array = lower.nearest_run(other, name)
	if found.is_empty():
		return []
	var variants := [found]
	for c in lower._classes:
		var below: Array = lower._classes[c].get("chain", [])
		if c == other or not below.has(other):
			continue
		var own: Array = lower.nearest_run(c, name)
		if below.find(own[0]) > below.find(other) and not variants.any(func(v: Array) -> bool: return v[0] == own[0]):
			variants.append(own)
	return variants


# A call of `name` for the node `o`, whose class is `other` or one under it
func _for_node(o: String, other: String, name: String, variants: Array, texts: Array) -> Array:
	var cls: String = variants[0][0]
	var fn: String = "%s_%s" % [cls, name] if variants.size() == 1 else lower.by_class(other, name, variants)
	_at_call = "%s(%s) at %s" % [fn, ", ".join(texts), o]
	return ["(%s)" % _at_call, lower.ret_ctx_type(cls, name, variants[0][1].ret)]


# `super(...)` in a handler or helper (or `super.name(...)`): the nearest ancestor's `name`; a plain helper is called
# directly (`<Class>_<name>`), while a bound handler is also written as `<Class>_<name>_Super` (PurrLower._super_targets)
func _super_call(e: Dictionary, name: String) -> Array:
	if info.has("resource"):
		return lower.resources.super_of(self, e, name)
	var chain: Array = info.get("chain", [])
	# Above the class that writes this function: a copy of Enemy's `_tick` as a Minion's calls Enemy's ancestor's
	var from: int = chain.find(fclass) - 1 if chain.has(fclass) else chain.size() - 2
	for i in range(from, -1, -1):
		var cls: String = chain[i]
		if not lower._classes.has(cls):
			continue
		var anc: Dictionary = lower._classes[cls]
		for f in anc.funcs:
			if f.name == name and f.read:
				if PurrLower._is_plain_helper(anc, f):
					return _helper_call(e, f, cls)
				if not planning:
					lower._want_super(cls, f)
				return _helper_call(e, f, cls, "%s_%s_Super" % [cls, f.name])
	err(e, "PGD0081", "No ancestor defines `%s` for %s. Remove `super` or call a helper directly." % [name, info.get("name", "this script")])
	return ["", ""]


# Whether a call of `f` has the number of arguments it takes, those with a default left out or not: said where not
func _takes(e: Dictionary, f: Dictionary) -> bool:
	var least: int = f.params.filter(func(p): return not p.has("default")).size()
	if e.args.size() >= least and e.args.size() <= f.params.size():
		return true
	if least == f.params.size():
		_bad_arity(e, f.name, least)
	else:
		err(e, "PGD0022", "`%s` takes %d to %d arguments." % [f.name, least, f.params.size()])
	return false


# Whether a local is a parameter, whose array the caller has too
func is_given(name: String) -> bool:
	return str(local_keys.get(name, "")).begins_with("param:")


# Whether code of a system's has a view in it, or calls a function of the system's that has. `seen`: those looked at
func _shows(code: Variant, seen: Dictionary) -> bool:
	if code is Array:
		return code.any(_shows.bind(seen))
	if not code is Dictionary:
		return false
	if code.get("k", "") == "call":
		if code.callee.k == "attr" and code.callee.name in ["view", "view_verified"] and code.callee.obj.get("id", "") == "Simulated":
			return true
		var name: String = code.callee.get("id", code.callee.get("name", ""))
		if not seen.has(name):
			seen[name] = true
			if _shows(lower._find_func_any(fclass, name).get("body", []), seen):
				return true
	return code.values().any(_shows.bind(seen))


# What an expression is, asked for its type alone: nothing it needs is written, and no problem of it said
func _quietly(e: Dictionary) -> Array:
	var ahead := _ahead
	var after := _after.duplicate()
	var said := lower.errors.size()
	var backs := _backs_so_far()
	var valueless := _valueless
	var account := [effects.on, effects.wrote, _put, _reason]
	effects.on = false
	_ahead = []
	var r := expr(e)
	effects.on = account[0]
	effects.wrote = account[1]
	_put = account[2]
	_reason = account[3]
	_ahead = ahead
	_after = after
	_put_backs = backs
	_valueless = valueless
	lower.errors.resize(said)
	return r


# What is to be put back so far, to go back to: each is still the one its line ahead is told by
func _backs_so_far() -> Array:
	return _put_backs.map(func(those: Array) -> Array: return those.duplicate())


# What a call hands `f` of `cls`: its arguments, then the defaults of the parameters it leaves out
func _given(e: Dictionary, f: Dictionary, cls: String) -> Array:
	var texts := []
	PurrLowerAliases.handed(self, e, f.name)
	var written: Dictionary = {} if lower.is_worker(f, cls) else lower.written_params(cls, f.name)
	var parts := _parts(e, written)
	PurrLowerAliases.seen_twice(self, e, f, cls, parts)
	var one := func(ai: int) -> Array:
		if parts.has(ai):
			return ["", ""]
		return _handed_over(e, ai, f, cls, parts) if written.has(ai) else expr(lower.resources.wanted(e.args[ai], lower.param_ctx_type(cls, f.name, ai, f.params[ai].type)))
	var given: Array
	if e.has("on") and e.args.size() > 1 and (_runs_code(e.args[0]) or _changed_by(e.args[0], e.args.slice(1))):   # what a data class's function is called on: last in Godot
		var rest: Array = e.args.slice(1)
		var places := {}
		for ai: int in written:
			places[ai - 1] = true
		rest = _before_on(e.args[0], rest, _in_turn(rest, func(i: int) -> Array: return one.call(i + 1), places), places)
		given = [one.call(0)] + rest
	else:
		given = _in_turn(e.args, one, written)
	for ai in parts:
		given[ai] = _part(e, parts[ai], given[parts[ai].object])
	if not _put_backs.back().is_empty():   # (what calls the game's functions may change what is taken out: it runs before that, after what's read before it)
		for ai in e.args.size():
			if written.has(ai) or given[ai][0] == "" or given[ai][0].is_valid_identifier():
				continue
			var a: Dictionary = e.args[ai]
			var changes := lower.order.changed_by(e.args.slice(ai + 1), fname)
			if _may_change(a) or _late(a) == "" and not _of_its_class(a) and not PurrLower.by_reference(given[ai][1]) and lower.order.read_in(a).keys().any(func(n: String) -> bool: return changes.has(n)):
				given[ai] = [_kept_ahead(a, given[ai][0], given[ai][1], "given"), given[ai][1]]
	for ai in e.args.size():
		var p_ctx := lower.param_ctx_type(cls, f.name, ai, f.params[ai].type)
		var ar: Array = given[ai]
		var code: String = ar[0]
		if PurrLower.has_player_type(p_ctx):
			note_nobody("param:%s.%s.%d" % [cls, f.name, ai], f.params[ai].name, e.args[ai])
		if PurrLower.has_player_type(ar[1]) and PurrLower.merge_player_type(p_ctx, ar[1]) != p_ctx:
			if not planning:
				lower.note_player("param:%s.%s.%d" % [cls, f.name, ai], p_ctx, ar[1])
		elif p_ctx == "PlayerID" and ar[1] == "int":
			code = _as_player_id(ar)
		else:
			code = _kept_as(ar, p_ctx)
		texts.append(code)
	return texts + _defaults(e, f, cls)


# The defaults of the parameters a call leaves out
func _defaults(e: Dictionary, f: Dictionary, cls: String) -> Array:
	var texts := []
	var written: Dictionary = lower.written_params(cls, f.name)
	for ai in range(e.args.size(), f.params.size()):
		var p: Dictionary = f.params[ai]
		var p_ctx := lower.param_ctx_type(cls, f.name, ai, p.type)
		var text := lower._expr_const(p.default, p.type, f.get("cls", cls))
		if p_ctx == "PlayerID":
			note_nobody("param:%s.%s.%d" % [cls, f.name, ai], p.name, p.default)
			text = _as_player_id([text, "int"])
		if written.has(ai):
			text = _kept_ahead(e, text, p_ctx, "default_%d" % ai)
		texts.append(text)
	return texts


# The arrays a call hands that are one of an object's it hands too, `box.more(box.cards)`, or one it hands before, `two(cards,
# cards)`, where both are handed themselves: {its number: as PurrLowerData._part_of has it}. The two are taken out as one, where
# they're in an array
func _parts(e: Dictionary, written: Dictionary) -> Dictionary:
	var out := {}
	for part: Dictionary in e.get("parts", []):
		if written.has(part.array) and written.has(part.object) and not out.has(part.array):
			out[part.array] = part
	return out


# ...such an array, of what the object or the first one came to
func _part(e: Dictionary, part: Dictionary, whole: Array) -> Array:
	if whole[0] == "":
		return ["", ""]
	var place := _raw(e.args[part.array], whole[0], whole[1])
	for name: String in part.fields:
		place = {"k": "attr", "obj": place, "name": name, "line": place.line, "col": place.col}
	return expr(place, true)


# The argument `ai` handed itself. Where the function changes it only by another name it has for it, what was taken out isn't put
# back, nor what that was taken out of, as the place has the changes then. And what has no place, as a constant, has no other
# name: a copy does
func _handed_over(e: Dictionary, ai: int, f: Dictionary, cls: String, parts: Dictionary, given := []) -> Array:
	var before: int = _put_backs.back().size()
	var only := lower.shares(cls, f.name, ai, true)
	var r := _handed_itself(e.args[ai], lower.param_ctx_type(cls, f.name, ai, f.params[ai].type), f, given, only and not _has_place(e.args[ai], f))
	if only and not parts.values().any(func(part: Dictionary) -> bool: return part.object == ai and not (part.fields.is_empty() and lower.shares(cls, f.name, part.array, true))):
		for taken: Dictionary in _put_backs.back().slice(before):
			taken.back = ""
	return r


# Whether an array is somewhere it can be handed over to `f` from: not a constant, one a property or a function gives, one that a
# loop or a lambda has a copy of, or another node's
func _has_place(a: Dictionary, f: Dictionary) -> bool:
	var on := _named_place(a)
	var name := PurrLowerOrder.own_name(on)
	while on.k in ["attr", "index", "data_some", "data_get"] and not _is_constant(on):
		on = _named_place(on.e if on.k == "data_some" else on.obj)
		name = PurrLowerOrder.own_name(on) if on.k != "name" or on.id != "self" else name
		if on.k == "name" and on.id != "self" and (_quietly(on)[1] + ":").get_slice(":", 0) in ["Entity", "Row"]:
			return false
	if on.k != "name" or _is_constant(on):
		return false
	if on.id != "self" and locals.has(name):
		return not _read_only.get(name, false)
	if not lower.has_property(info.get("name", ""), name):
		return true
	var changes: Dictionary = lower.order.of(f.name)
	var given := lower.order.gives(PurrGDParser.GETTER % name).keys()   # (a field `f` changes: a copy wouldn't have that, so it's refused)
	for of in given:   # (one that a property it gives has, too)
		for deeper in lower.order.gives(PurrGDParser.GETTER % of):
			if not given.has(deeper):
				given.append(deeper)
	return given.any(func(of: Variant) -> bool: return changes.get(of, 0) & PurrLowerOrder.EDITED != 0)


# Whether `on` is a constant, `COSTS` or `Config.COSTS`. A dictionary's and one of texts are among their class's statics
func _is_constant(on: Dictionary) -> bool:
	var others: bool = on.k == "attr" and on.obj.k == "name" and on.obj.id != "self" and not locals.has(on.obj.id)
	var name: String = on.name if others else PurrLowerOrder.own_name(on)
	if name == "" or on.k == "name" and locals.has(name):
		return false
	var cls: String = on.obj.id if others else const_class
	var owner := lower.declaring(cls, "statics", name)
	return not _const(cls, name).is_empty() or owner != "" and lower._classes[owner].statics[name].get("in_match", false)


# An array, a dictionary or a mesh handed to a function that changes it: the place itself, or a local of what was
# written there, which only the function has. `given`: what that came to, where it's worked out already. `copy`: that in any case
func _handed_itself(a: Dictionary, p_ctx: String, f: Dictionary, given := [], copy := false) -> Array:
	a = _named_place(a)
	# An element, or an object that may be null, isn't a place Purr hands over
	if not copy and (a.k in ["data_some", "data_get"] or (a.k in ["attr", "index"] and _in_element(a)) \
			or (a.k in ["name", "attr"] and p_ctx.ends_with("?") and lower.data.types.has(p_ctx.trim_suffix("?")))):
		return _taken_out(a, p_ctx)
	if not copy and a.k in ["name", "attr", "index"]:
		var place := expr(a, true)
		if place[0].contains("world.Get<"):
			err(a, "PGD0022", "`%s` changes the array it is handed, and this one is another node's. Change it in a function of that node's, and call that." % f.name)
			return ["", ""]
		return place
	var r := expr(a) if given.is_empty() else given
	if r[0] == "":
		return r
	if _may_change(a):
		_ran += 1
	return [_kept_ahead(a, r[0], p_ctx, "handed"), r[1]]


# What `e` names, where it is another name for a place
func _named_place(e: Dictionary) -> Dictionary:
	while e.k == "paren" or e.k == "name" and locals.get(e.id, "") == "Alias" and aliases.has(e.id) and not aliases[e.id].get("own", false):
		e = e.e if e.k == "paren" else aliases[e.id]
	return e


# What a method is called on. The array of an array's object is taken out to be given others whose own arrays come along
# (`shelves[i].boxes.append_array(more)`), which Purr does only to one that isn't in another
func _receiver(e: Dictionary, method: String) -> Array:
	var place := _named_place(e)
	if method in ["append_array", "fill", "merge", "get_or_add"] and place.k == "attr" and _in_element(place) and _has_arrays(PurrLower.parse_generic(_quietly(place)[1])[-1]):
		var of: Dictionary = place.obj
		while of.k == "attr":
			of = of.obj
		if of.k == "index" and lower.data.types.has(_quietly(of)[1].trim_suffix("?")):
			return _taken_out(place, _quietly(place)[1])
	var r := expr(e, method in PurrLower.MUTATING_METHODS)
	if not method in PurrLower.MUTATING_METHODS or not _made_here(e, r[1]):
		return r
	_put += 1   # (as in _once)
	return [_kept_ahead(e, r[0], r[1], "list"), r[1]]


# Whether `e` is an array or a dictionary made on the spot, `cards.duplicate()`, which is written as `cards`: what changes
# it changes a local that holds it
func _made_here(e: Dictionary, type: String) -> bool:
	while e.k == "paren" or e.k == "binary" and e.op == "as":
		e = e.e if e.k == "paren" else e.l
	return e.k in ["call", "array", "dictionary", "binary"] and (type.begins_with("Array[") or type.begins_with("Dictionary[")) and lower.purr_of_ctx(type) != ""


# Whether a value of this type has an array or a dictionary in it
func _has_arrays(t: String) -> bool:
	if t.begins_with("Array[") or t.begins_with("Dictionary[") or t.begins_with("Packed"):
		return true
	return lower.data.types.has(t) and lower.data.types[t].fields.values().any(func(f: Dictionary) -> bool: return _has_arrays(f.type))


# Whether a place is an array's or a dictionary's element, or in one or in an object that may be null
static func _in_element(e: Dictionary) -> bool:
	while e.k == "attr":
		e = e.obj
	return e.k in ["index", "data_some", "data_get"]


# Lines written ahead under `head`, then `last`
func _ahead_block(head: String, lines: Array, last: String, line: int) -> void:
	_ahead.append({"text": head, "line": line})
	_ahead.append({"text": "{", "line": line})
	for l in lines:
		_ahead.append({"text": "    " + l.text, "line": l.line})
	_ahead.append({"text": "    " + last, "line": line})
	_ahead.append({"text": "}", "line": line})


# The elements of the array `r` added to the end of `to`, ahead: `r` is kept first, as it may be `to` itself
func _join_ahead(e: Dictionary, to: String, type: String, r: Array) -> void:
	var more := _named_once("more__%d_%d" % [e.line, e.col])
	var part := _named_once("part__%d_%d" % [e.line, e.col])
	_ahead.append({"text": "%s %s = %s;" % [lower.purr_of_ctx(type), more, _kept_as(r, type)], "line": e.line})
	_ahead.append({"text": "foreach (var %s in %s) %s.Add(%s);" % [part, more, to, part], "line": e.line})


# `text` where a line has it more than once: as it is, or in a local ahead where it calls something, as
# `spots.pick_random()` gives another each time, or is a list written there. A vector, `float2(1, 2)`, may be made twice,
# and so may all of a constant or a field's first value, which has no line ahead
func _once(e: Dictionary, text: String, type: String, name: String) -> String:
	var asks := RegEx.create_from_string("[\\w>]\\(|^\\[").search(text.replace("float2(", "(").replace("float3(", "(")) != null
	if not asks or kind == "const":
		return text
	_put += 1   # (what was read before it stays before it)
	return _kept_ahead(e, text, type, name)


# `text` in a local written before the line that asks, and its name
func _kept_ahead(e: Dictionary, text: String, type: String, name: String) -> String:
	var kept := _named_once("%s__%d_%d" % [name, e.line, e.col])
	_ahead.append({"text": "mut %s %s = %s;" % [lower.purr_of_ctx(type), kept, text], "line": e.line})
	_kept[kept] = e.value if e.k == "assign" else e
	return kept


# `{3: 4}` written where a value goes: a local ahead of the line, of the types its entries have
func _dictionary(e: Dictionary) -> Array:
	var types := ["", ""]
	var entries := []
	for entry in _pairs_in_turn(e.pairs):
		for i in 2:
			var t: String = entry[i][1]
			if entry[i][0] == "":
				return ["", ""]
			if types[i] == "" or (types[i] == "int" and t == "float"):
				types[i] = t
			elif types[i] != t and not (types[i] == "float" and t == "int"):
				types[i] = "?"
		entries.append(entry)
	var type := "Dictionary[%s, %s]" % types
	if "?" in types or lower.purr_of_ctx(type) == "":
		err(e, "PGD0029", "Put this Dictionary in a typed local (`var d: Dictionary[int, int] = { ... }`) or assign entries with `d[k] = v`.")
		return ["", ""]
	if kind == "const":   # a constant's, or a field's first value
		return ["[%s]" % ", ".join(entries.map(func(entry): return "%s: %s" % [entry[0][0], entry[1][0]])), type]
	var kept := _kept_ahead(e, "[]", type, "entries")
	for entry in entries:
		_ahead.append({"text": "%s[%s] = %s;" % [kept, entry[0][0], entry[1][0]], "line": e.line})
	return [kept, type]


# A call of a helper of `cls` for this code's own node: its class's, or an ancestor's. What it has of the node and the
# match is purrc's to hand it
func _helper_call(e: Dictionary, f: Dictionary, cls: String, fn_name := "") -> Array:
	if _worker_called(e, f, cls):
		return ["", ""]
	if not _takes(e, f):
		return ["", ""]
	var key: String = "%s.%s" % [cls, f.name]
	if fn_name == "":
		_site(e, key)
	if not calls.has(key):
		calls[key] = {"line": e.line, "col": e.col}
	var callee := fn_name if fn_name != "" else "%s_%s" % [cls, f.name]
	return ["%s(%s)" % [callee, ", ".join(_given(e, f, cls))], lower.ret_ctx_type(cls, f.name, f.ret)]


# node.damaged.emit(1, shooter): the event sent to that node's entity; Events.round_over.emit(3), `target` "": to the
# whole match
func _emit_signal(e: Dictionary, target: String, sig: String, args: Array) -> Array:
	if worker:
		err(e, "PGD0109", "`%s` is a worker, so it can't emit `%s`: a signal is the match's, and a worker has only what it is passed. Return what it made, and emit from the command the code that awaits it sends." % [fname, lower.signal_said(sig)])
		_worker_said = true
		return ["", ""]
	var s: Dictionary = lower._signals[sig]
	if args.size() != s.params.size():
		err(e, "PGD0073", "`%s` has %d parameter%s (%s). Emit it with the same number." % [lower.signal_said(sig), s.params.size(), "" if s.params.size() == 1 else "s", PurrLower._signature(s.params)])
		return ["", ""]
	var fields := PackedStringArray()
	for i in args.size():
		var p_ctx := lower._ctx_type(s.params[i].type)
		var code: String = args[i][0]
		if PurrLower.has_player_type(p_ctx) and e.args.size() == args.size():
			note_nobody("signal:%s.%d" % [sig, i], s.params[i].name, e.args[i])
		if not s.has("called") and PurrLower.has_player_type(args[i][1]) and PurrLower.merge_player_type(p_ctx, args[i][1]) != p_ctx:
			if not planning:
				lower.note_player("signal:%s.%d" % [sig, i], p_ctx, args[i][1])
		elif p_ctx == "PlayerID" and args[i][1] == "int":
			code = _as_player_id(args[i])
		else:
			code = _kept_as(args[i], p_ctx)
		fields.append("%s = %s" % [PurrLower.word(s.params[i].name), code])
	return ["%sSend(%s { %s })" % [target + "." if target != "" else "", lower.signal_event(sig), ", ".join(fields)], "void"]


# The enum `Mode`, or `Ship.Mode`, names: its key, "" for what isn't one
func _enum_of(obj: Dictionary) -> String:
	if obj.k == "name" and not locals.has(obj.id):
		return lower.resolve_enum(obj.id, _ctx_cls())
	return _dotted(obj) if obj.k == "attr" and lower._enums.has(_dotted(obj)) else ""


# `Mode.size()`, `Mode.keys()`, `Mode.values()` and `Mode.find_key(mode)`: its members, in the order they're written
func _enum_call(e: Dictionary, of: String, name: String) -> Array:
	var purr: String = lower._enums[of].purr
	if e.args.size() != (1 if name == "find_key" else 0):
		return _bad_arity(e, "%s.%s" % [of, name], 1 if name == "find_key" else 0)
	match name:
		"size":
			return ["%s.Count()" % purr, "int"]
		"values":
			return ["%s.Values()" % purr, "Array[Enum:%s]" % of]
		"keys":
			var names := PackedStringArray()
			for m in lower._enums[of].members:
				names.append("\"%s\"" % m)
			return [_kept_ahead(e, "[%s]" % ", ".join(names), "Array[String]", "names"), "Array[String]"]
	var v := expr(e.args[0])
	var said := "$\"{%s}\"" % (v[0] if v[1].begins_with("Enum:") else "%s(%s)" % [purr, v[0]])
	return [said + ".ToUpper()" if lower._enums[of].has("own") else said, "String"] if v[0] != "" else v


# GDScript's own functions the match hasn't, and what to write there
const NOT_THERE := {"ord": "Compare the characters themselves: `text[i] == \"a\"`, `text[i] >= \"0\" and text[i] <= \"9\"`.",
	"char": "Write the character in quotes, or pick it from a String: `\"abc\"[i]`.",
	"is_nan": "A simulated float is always a number. Test what you divide by first: `if total != 0.0:`.",
	"is_inf": "Compare it: `far == INF`. To see whether a division has an answer, test what you divide by first: `if total != 0.0:`.",
	"is_finite": "A simulated float is always a number. Test what you divide by first: `if total != 0.0:`.",
	"step_decimals": "Name how many decimals you want in the format: `\"%.2f\" % x`.",
	"typeof": "Every value has one type there. Give the variable its type and leave the test out.",
	"type_string": "Every value has one type there. Give the variable its type and leave the test out.",
	"len": "Use `size()` of an array or a dictionary, and `length()` of a String."}


# What goes to the log: what comes before the values, and what goes between them, as Godot prints them
const PRINTS := {"print": ["", ""], "prints": ["", " "], "printt": ["", "\\t"], "print_debug": ["", ""], "print_rich": ["", ""],
	"printerr": ["Error: ", ""], "push_error": ["Error: ", ""], "push_warning": ["Warning: ", ""]}


# assert(condition, message): Debug.Assert, which says the message, or the condition itself
func _assert(e: Dictionary) -> Array:
	if e.args.is_empty() or e.args.size() > 2:
		return _bad_arity(e, "assert", 2)
	var c := _yes(e.args[0])
	var why := expr(e.args[1]) if e.args.size() > 1 else ["\"%s\"" % PurrLower._escape_str("Assertion failed: " + _gd_text(e.args[0])), "String"]
	if c[0] == "" or why[0] == "":
		return ["", ""]
	return ["Debug.Assert(%s, %s)" % [c[0], why[0]], "void"]


# print(a, b, ...): Debug.Log of the values side by side, as Godot prints them; a literal String stays text
func _print(e: Dictionary, before: String, between: String) -> Array:
	var parts := before
	var given := _in_turn(e.args)
	for i in e.args.size():
		var a: Dictionary = e.args[i]
		if i > 0:
			parts += between
		if a.k == "str":
			parts += PurrLower._escape_str(a.text).replace("{", "{{").replace("}", "}}")
			continue
		var r := _written_out(a, given[i])
		if r[0] == "":
			return ["", ""]
		parts += "{" + r[0] + "}"
	return ["Debug.Log($\"%s\")" % parts, "void"]


# Godot's Input in simulated code, of the tick of the entity's owner (its multiplayer authority), or the server's for one
# nobody owns: the same on every machine. A key or a mouse button is the devices', an action a field of the player's
# input, which their machine asks Godot's own Input for (PurrLower.action_field)
func _input(e: Dictionary, name: String) -> Array:
	if _waits:
		err(e, "PGD0025", "`Input.%s` is a tick's, and `%s` waits (`await`). Read it in the node's tick and keep what you need in a field." % [name, fname])
		return ["", ""]
	if ACTION_READS.has(name):
		return _action_read(e, name)
	needs.devices = true
	match name:
		"is_physical_key_pressed", "is_key_pressed":
			var a: Dictionary = e.args[0] if not e.args.is_empty() else {}
			var pressed := PurrLowerInputs.key_pressed(str(a.id)) if a.get("k", "") == "name" else ""
			if pressed == "":
				err(e, "PGD0024", "`Input.%s` needs a supported key constant, e.g. `Input.%s(KEY_W)`." % [name, name])
				return ["", ""]
			return [pressed, "bool"]
		"is_mouse_button_pressed":
			var b: Dictionary = e.args[0] if not e.args.is_empty() else {}
			var held := PurrLowerInputs.mouse_pressed(str(b.id)) if b.get("k", "") == "name" else ""
			if held == "":
				err(e, "PGD0024", "`Input.is_mouse_button_pressed` needs a button's constant: MOUSE_BUTTON_LEFT, RIGHT, MIDDLE, XBUTTON1 or XBUTTON2.")
				return ["", ""]
			return [held, "bool"]
	err(e, "PGD0025", "Unsupported `Input.%s`. Read an action, axis, vector or physical key instead." % name)
	return ["", ""]


# What the runner asks Godot's Input for each read of an action, its answer's type, and what is asked of the field:
# whether an action went down or up in a tick is the match's to work out, from whether it was held in the last one
const ACTION_READS := {"is_action_pressed": ["held", "bool", ""], "is_action_just_pressed": ["held", "bool", ".down"],
	"is_action_just_released": ["held", "bool", ".up"], "get_action_strength": ["strength", "float", ""],
	"get_action_raw_strength": ["raw", "float", ""], "get_axis": ["axis", "float", ""], "get_vector": ["vector", "Vector2", ""]}


func _action_read(e: Dictionary, name: String) -> Array:
	var how: Array = ACTION_READS[name]
	var read := [how[0]]
	for i: int in {"axis": 2, "vector": 4}.get(how[0], 1):
		read.append(_action_of(e, i))
	if "" in read:
		return ["", ""]
	if e.args.size() >= read.size():
		var last: Dictionary = e.args[read.size() - 1]
		if how[0] == "vector":   # its deadzone; below 0, Godot's own answer for none given, the four actions' average
			var said: Dictionary = last.e if last.k == "unary" and last.op == "-" else last
			if said.k != "num":
				err(last, "PGD0086", "The deadzone of `Input.get_vector` must be a constant, e.g. `Input.get_vector(\"left\", \"right\", \"up\", \"down\", 0.2)`.")
				return ["", ""]
			if last.k == "num":
				read.append(float(last.text))
		elif last.k != "bool":
			err(last, "PGD0025", "`exact_match` of `Input.%s` must be `true` or `false`, written there." % name)
			return ["", ""]
		elif last.value:
			read.append(true)
	needs.actions = true
	var field := "action0"
	if _emitting():
		var written := "Input.is_action_pressed(%s)" % ", ".join(e.args.map(_gd_src)) if how[0] == "held" else _gd_src(e)
		field = lower.action_field(read, how[1], written, lower._file, e.line)
	# (a vector no longer than 1, whatever a cheat sent)
	return [("Godot.Vector(playerInput.%s, 0.0)" if how[0] == "vector" else "playerInput.%s" + how[2]) % field, how[1]]


# The action a call names, "" where the Input Map has none of that name, which is said
func _action_of(e: Dictionary, i: int) -> String:
	var a: Dictionary = e.args[i] if i < e.args.size() else {}
	if a.get("k", "") != "str":
		err(e, "PGD0026", "Name the action with a string literal, e.g. `Input.is_action_pressed(\"jump\")`.")
		return ""
	if not lower.has_action(a.text):
		err(a, "PGD0027", "The Input Map has no action \"%s\". Add it in Project Settings > Input Map." % a.text)
		return ""
	return a.text


# ---------------------------------------------------------------------------
# Simulated.view(func(): ...) and Simulated.view_verified(func(): ...)

const _VIEW_GLOBALS := ["str", "print", "prints", "printt", "printerr", "push_warning", "push_error",
	"abs", "absf", "absi", "sign", "signf", "signi", "min", "minf", "mini", "max", "maxf", "maxi",
	"clamp", "clampf", "clampi", "floor", "floorf", "floori", "ceil", "ceilf", "ceili", "round", "roundf", "roundi", "sqrt",
	"sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "exp", "log", "lerp", "lerpf", "move_toward", "wrapf", "wrapi", "fmod", "fposmod", "posmod",
	"pingpong", "snapped", "snappedf", "snappedi", "inverse_lerp", "remap", "angle_difference", "lerp_angle", "rotate_toward",
	"is_equal_approx", "is_zero_approx", "hash", "ease", "cubic_interpolate", "bezier_interpolate",
	"deg_to_rad", "rad_to_deg", "smoothstep", "is_instance_valid", "typeof", "int", "float", "bool",
	"range", "len", "load", "preload", "randf", "randi", "randf_range", "randi_range", "weakref"]

const _VIEW_ASSIGN_OPS := ["=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="]


# Whether the match has the constant `id` of a class, which is not one of this machine's (`const _SPARKS := preload(...)`)
func _has_const(cls: String, id: String) -> bool:
	var of := lower.declaring(cls, "consts", id)
	return of != "" and not lower.shown_const(lower._classes[of].consts[id], of)


# What a view finds a constant `id` of `cls` by that isn't handed to it, `Chest` for `Chest._SPARKS`: the views are in a
# script of their own, where what's made of it has a type only so. "" where `cls` has no such constant
func _shown_by(id: String, cls: String) -> String:
	var of: Dictionary = lower._classes.get(lower.declaring(cls, "consts", id), lower._systems.get(cls, {}))
	if of.is_empty() or not of.consts.has(id) or not lower.shown_const(of.consts[id], of.name):
		return ""
	return of.name if of.named else "preload(\"%s\")" % of.file


func _is_sim_member(id: String) -> bool:
	if info.is_empty():
		return false
	if info.fields.has(id) or lower.declaring(info.name, "fields", id) != "":
		return true
	if lower.declaring(info.name, "statics", id) != "" or _has_const(info.name, id):
		return true
	if id == "owner_id":
		return true
	if id in ["position", "global_position", "quaternion", "linear_velocity", "angular_velocity", "rewind"]:
		return true
	if info.get("base", "") in PurrLower.FLAT_BASES and id in ["rotation", "global_rotation", "velocity"]:
		return true
	if ANGLES.has(id) and not info.get("base", "") in PurrLower.FLAT_BASES and info.get("base", "") != "SimulatedComponent":
		return true
	if not body_class and id == "scale":
		return true
	return false


# Whether a view leaves the match's nodes as they are: one freed there, or a scene of a simulated script's made there,
# would be this machine's alone, which is said
func _view_keeps(toks: Array, lam_locals: Dictionary, fn_label: String) -> bool:
	var typed := {}
	for name: String in locals:
		var type := str(locals[name])
		typed[name] = type.substr(7) if type.begins_with("Entity:") else ""
	for name: String in sys_params:
		typed[name] = sys_params[name].get("cls", "")
	for name: String in lam_locals:
		typed[name] = ""
	var players := {}
	for name: String in locals:
		if PurrLower.has_player_type(str(locals[name])) and not lam_locals.has(name) and nobody_key({"k": "name", "id": name}) != "":
			players[name] = [nobody_key({"k": "name", "id": name}), locals[name]]
	for i in toks.size() - 1:
		var t: Dictionary = toks[i]
		if t.k == "kw" and t.text in ["var", "for"] and toks[i + 1].k == "ident":
			lower.nobody.names(lower, info.get("name", ""), toks, i + 1, t.text == "for", [typed, {}], players)
		elif t.k == "ident" and (i == 0 or not toks[i - 1].text in ["var", "for"]):
			lower.nobody.compared(lower, info.get("name", ""), toks, i, [typed, {}], players)
		if t.k != "ident" or toks[i + 1].text != "(":
			continue
		if t.text in PurrLower.FREES:
			var whose := lower.freed(info.get("name", ""), toks, i, typed, {}, {})
			if whose != "":
				err(t, "PGD0099", "`%s` in `Simulated.%s` would only free this machine's copy of %s, and the match brings it back. Free it before the view." % [t.text, fn_label, whose])
				return false
		elif t.text == "instantiate" and i + 4 < toks.size() and toks[i + 2].text == ")" and toks[i + 3].text == "as" and lower._classes.has(toks[i + 4].text):
			err(t, "PGD0099", "`Simulated.%s` can't add a `%s` to the match. Add it before the view, or instantiate a scene with no simulated script." % [fn_label, toks[i + 4].text])
			return false
	return true


func _view_call(e: Dictionary, verified: bool) -> Array:
	var fn_label := "view_verified" if verified else "view"
	if worker:
		err(e, "PGD0109", "`%s` is a worker, so it can't show anything with `Simulated.%s`: it runs on a worker thread. Return what it made, and show it in the code that awaits it." % [fname, fn_label])
		_worker_said = true
		return ["", ""]
	if not verified and e.args.size() == 2 and e.args[0].k == "lambda":
		err(e, "PGD0099", "`Simulated.view` takes only a lambda. To wait for the server to confirm it, use `Simulated.view_verified(func(): ...)`.")
		return ["", ""]
	if e.args.size() != 1 or e.args[0].k != "lambda" or not e.args[0].params.is_empty():
		err(e, "PGD0099", "`Simulated.%s` needs a lambda without parameters: `Simulated.%s(func(): ...)`." % [fn_label, fn_label])
		return ["", ""]
	var lam: Dictionary = e.args[0]
	var toks: Array = lam.toks
	var raw: String = lam.raw
	var body_start: int = lam.body_start
	# Collect lambda-local variable names (`var x`, `for x in`)
	var lam_locals := {}
	for k in toks.size():
		if toks[k].k == "kw" and toks[k].text in ["var", "for"] and k + 1 < toks.size() and toks[k + 1].k == "ident":
			lam_locals[toks[k + 1].text] = true
	if not _view_keeps(toks, lam_locals, fn_label):
		return ["", ""]
	var captures := []       # [{key, param, expr_text, purr}]
	var cap_by_key := {}     # key -> param
	var replacements := []   # [{start, end, text}]
	var i := 0
	var n := toks.size()
	while i < n:
		var t: Dictionary = toks[i]
		# A scene change in a view would change the scene on this machine alone
		if t.k == "ident" and t.text in SCENE_CHANGES and i > 0 and toks[i - 1].text == ".":
			err(t, "PGD0112", "`%s` in `Simulated.%s` would change the scene on this machine alone, and the match would go on in the old one. Change it outside the view, where simulated code changes it for the whole match." % [t.text, fn_label])
			return ["", ""]
		# Reject nested Simulated.view / Simulated.view_verified
		if t.k == "ident" and t.text == "Simulated" and i + 2 < n and toks[i + 1].text == "." \
				and toks[i + 2].text in ["view", "view_verified"]:
			err(t, "PGD0099", "Don't nest `Simulated.view` calls. Put the code in the outer lambda.")
			return ["", ""]
		if t.k != "ident" and not (t.k == "kw" and t.text == "self"):
			i += 1
			continue
		# Member after `.` is handled with its receiver
		if i > 0 and toks[i - 1].k == "op" and toks[i - 1].text == ".":
			i += 1
			continue
		var shown := _shown_by(t.text, const_class) if not lam_locals.has(t.text) and not locals.has(t.text) else ""
		# Skip declarations / type annotations, but `_Popup` of `const _Popup := preload("res://popup.gd")`
		if i > 0 and toks[i - 1].text in ["var", "for", "as", "is", "->"] and shown == "":
			i += 1
			continue
		# Case A: `Match.<member>`
		if t.text == "Match" and i + 2 < n and toks[i + 1].text == "." and toks[i + 2].k == "ident":
			if i + 3 < n and toks[i + 3].k == "op" and toks[i + 3].text in _VIEW_ASSIGN_OPS:
				err(t, "PGD0099", "`Simulated.%s` can't change `Match.%s`. Make the change before the view." % [fn_label, toks[i + 2].text])
				return ["", ""]
			if toks[i + 2].text == "finish":
				err(t, "PGD0099", "`Match.finish()` ends the match for everyone, which `Simulated.%s` can't do. Call it before the view." % fn_label)
				return ["", ""]
			var syn := {"k": "attr", "obj": {"k": "name", "id": "Match", "line": t.line, "col": t.col},
				"name": toks[i + 2].text, "line": t.line, "col": t.col}
			var r := expr(syn)
			if r[0] == "":
				return ["", ""]
			var pname := _add_view_capture(captures, cap_by_key, "match:" + toks[i + 2].text, r, t)
			if pname == "":
				return ["", ""]
			replacements.append({"start": t.pos - body_start, "end": toks[i + 2].end - body_start, "text": pname})
			i += 3
			continue
		# Case B: `<Class>.<static_or_const>`
		if t.k == "ident" and lower._classes.has(t.text) and i + 2 < n and toks[i + 1].text == "." and toks[i + 2].k == "ident":
			var mname: String = toks[i + 2].text
			if lower.declaring(t.text, "statics", mname) != "" or _has_const(t.text, mname):
				if i + 3 < n and toks[i + 3].k == "op" and toks[i + 3].text in _VIEW_ASSIGN_OPS:
					err(t, "PGD0099", "`Simulated.%s` can't change `%s.%s`. Make the change before the view." % [fn_label, t.text, mname])
					return ["", ""]
				var syn := {"k": "attr", "obj": {"k": "name", "id": t.text, "line": t.line, "col": t.col},
					"name": mname, "line": t.line, "col": t.col}
				var r := expr(syn)
				if r[0] == "":
					return ["", ""]
				var pname := _add_view_capture(captures, cap_by_key, "cls:%s.%s" % [t.text, mname], r, t)
				if pname == "":
					return ["", ""]
				replacements.append({"start": t.pos - body_start, "end": toks[i + 2].end - body_start, "text": pname})
				i += 3
				continue
		# Case C: `self.<sim_member>` vs `self.<other>`
		if t.text == "self":
			if i + 2 < n and toks[i + 1].text == "." and toks[i + 2].k == "ident" \
					and not (i + 3 < n and toks[i + 3].text == "(") and _is_sim_member(toks[i + 2].text):
				var mname: String = toks[i + 2].text
				if i + 3 < n and toks[i + 3].k == "op" and toks[i + 3].text in _VIEW_ASSIGN_OPS:
					err(t, "PGD0099", "`Simulated.%s` can't change simulated state `%s`. Make the change before the view." % [fn_label, mname])
					return ["", ""]
				var r := expr({"k": "name", "id": mname, "line": t.line, "col": t.col})
				if r[0] == "":
					return ["", ""]
				var pname := _add_view_capture(captures, cap_by_key, "var:" + mname, r, t)
				if pname == "":
					return ["", ""]
				replacements.append({"start": t.pos - body_start, "end": toks[i + 2].end - body_start, "text": pname})
				i += 3
				continue
			shown = _shown_by(toks[i + 2].text, const_class) if i + 2 < n and toks[i + 1].text == "." else ""
			replacements.append({"start": t.pos - body_start, "end": t.end - body_start, "text": shown if shown != "" else "_self"})
			i += 1
			continue
		# Case C2: `<sys_param>.<member>` inside a `SimulatedSystem`
		if t.k == "ident" and sys_params.has(t.text):
			if i + 2 < n and toks[i + 1].text == "." and toks[i + 2].k == "ident" \
					and not (i + 3 < n and toks[i + 3].text == "("):
				var mname: String = toks[i + 2].text
				var sp: Dictionary = sys_params[t.text]
				var is_sim_m: bool = not mname.begins_with("_") and (
					(sp.kind == "comp" and (lower._classes[sp.cls].fields.has(mname) or lower.declaring(sp.cls, "fields", mname) != ""))
					or mname in ["owner_id", "position", "global_position", "quaternion", "linear_velocity", "angular_velocity", "rotation", "global_rotation", "rotation_degrees", "global_rotation_degrees", "velocity", "scale"])
				if is_sim_m:
					if i + 3 < n and toks[i + 3].k == "op" and toks[i + 3].text in _VIEW_ASSIGN_OPS:
						err(t, "PGD0099", "`Simulated.%s` cannot change `%s.%s`. Make the change before the view." % [fn_label, t.text, mname])
						return ["", ""]
					var r := _sys_param_attr({"line": t.line, "col": t.col}, t.text, mname, false)
					if r[0] == "":
						return ["", ""]
					var pname := _add_view_capture(captures, cap_by_key, "sys:%s.%s" % [t.text, mname], r, t)
					if pname == "":
						return ["", ""]
					replacements.append({"start": t.pos - body_start, "end": toks[i + 2].end - body_start, "text": pname})
					i += 3
					continue
			replacements.append({"start": t.pos - body_start, "end": t.end - body_start, "text": "_self"})
			i += 1
			continue
		# Case C3: `<input>.<field>`: the value it has here, sent with the view
		if str(locals.get(t.text, "")).begins_with("Input:") and i + 2 < n and toks[i + 1].text == "." and toks[i + 2].k == "ident":
			var iname: String = toks[i + 2].text
			if i + 3 < n and toks[i + 3].text == "(":
				err(t, "PGD0099", "Call `%s.%s()` before the view and use what it returned in it." % [t.text, iname])
				return ["", ""]
			var assigns: bool = i + 3 < n and toks[i + 3].k == "op" and toks[i + 3].text in _VIEW_ASSIGN_OPS
			var r := _attr({"k": "attr", "obj": {"k": "name", "id": t.text, "line": t.line, "col": t.col}, "name": iname, "line": t.line, "col": t.col}, assigns)
			if r[0] == "":
				return ["", ""]
			var pname := _add_view_capture(captures, cap_by_key, "input:" + iname, r, t)
			if pname == "":
				return ["", ""]
			replacements.append({"start": t.pos - body_start, "end": toks[i + 2].end - body_start, "text": pname})
			i += 3
			continue
		# Case D: bare identifier
		var id: String = t.text
		if lam_locals.has(id):
			i += 1
			continue
		var is_call: bool = i + 1 < n and toks[i + 1].text == "("
		if is_call:
			var upper: bool = id.length() > 0 and id[0] >= "A" and id[0] <= "Z"
			var run := lower.nearest_run(info.get("name", ""), id)
			if not run.is_empty() and not planning:
				side.viewed.append({"key": "%s.%s" % [run[0], id], "line": t.line, "col": t.col})
			if not upper and not id in _VIEW_GLOBALS:
				replacements.append({"start": t.pos - body_start, "end": t.end - body_start, "text": "_self." + id})
			i += 1
			continue
		var held := PurrLower.word(id)   # a local that's one of Purr's words
		if renamed.has(id) or locals.has(id) or locals.has(held) or _is_sim_member(id):
			if i + 1 < n and toks[i + 1].k == "op" and toks[i + 1].text in _VIEW_ASSIGN_OPS:
				err(t, "PGD0099", "`Simulated.%s` can't change simulated state `%s`. Make the change before the view." % [fn_label, id])
				return ["", ""]
			var r := expr({"k": "name", "id": held if locals.has(held) else id, "line": t.line, "col": t.col})
			if r[0] == "":
				return ["", ""]
			var pname := _add_view_capture(captures, cap_by_key, "var:" + id, r, t)
			if pname == "":
				return ["", ""]
			replacements.append({"start": t.pos - body_start, "end": t.end - body_start, "text": pname})
			i += 1
			continue
		var is_upper: bool = id.length() > 0 and id[0] >= "A" and id[0] <= "Z"
		if shown != "" or (not is_upper and not id in ["PI", "TAU", "INF", "NAN"]):
			# Node property, `_` local field or constant (e.g. `is_owner`, `visible`, `_sprite`, `_SPARKS`)
			replacements.append({"start": t.pos - body_start, "end": t.end - body_start, "text": (shown if shown != "" else "_self") + "." + id})
		i += 1
	var self_expr := "default" if is_global_sys else me()
	if not _emitting():
		return ["", "void"]
	# Rewrite source from back to front so offsets stay exact
	replacements.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.start > b.start)
	var rewritten := raw
	for rep in replacements:
		if rep.start >= 0 and rep.end >= rep.start and rep.end <= rewritten.length():
			rewritten = rewritten.substr(0, rep.start) + rep.text + rewritten.substr(rep.end)
	var body := _dedent_view_body(rewritten)
	var idx := lower._view_events.size()
	var ev_name := "V%d" % idx
	var ev_fields := []
	var param_names := []
	var held_data := {}   # of those, the ones with an object of a data class, which the runner makes for the lambda
	var send_parts := PackedStringArray(["self = %s" % self_expr, "line = %d" % e.line])
	for cap in captures:
		ev_fields.append({"name": cap.param, "purr": cap.purr})
		param_names.append(cap.param)
		if lower.data.holds(cap.type):
			held_data[cap.param] = cap.type
		lower.nobody.shown("Godot.Views." + ev_name, cap.param, cap.type, cap.players)
		send_parts.append("%s = %s" % [cap.param, cap.expr_text])
	lower._view_events.append({"name": ev_name, "fields": ev_fields, "file": lower._file, "line": e.line})
	lower.views["Godot.Views." + ev_name] = {"fn": "v%d" % idx, "params": param_names, "body": body, "verified": verified}
	if not held_data.is_empty():
		lower.views["Godot.Views." + ev_name].held = held_data
	return ["Send(Godot.Views.%s { %s })" % [ev_name, ", ".join(send_parts)], "void"]


const VIEW_CALL_PLAIN := ["int", "float", "bool", "String"]


# A call of a view call (`Simulated.view_call(_play_hit)`): [what PurrLower.view_call_of gives, the entity it plays on],
# or [] for any other call. `_play_hit(3)` and `self._play_hit(3)` play on this node, `rival._cheer(1.0)` on another,
# and a static one (`Banner._flash(hp)`, or its own class's `_flash(hp)`) on none.
func _view_call_target(e: Dictionary) -> Array:
	var callee: Dictionary = e.callee
	if callee.k != "name" and callee.k != "attr":
		return []
	var name: String = callee.id if callee.k == "name" else callee.name
	if not name.begins_with("_"):
		return []
	var own: bool = callee.k == "name" or (callee.obj.k == "name" and callee.obj.id == "self")
	if own:
		var mine := lower.view_call_of(info.get("name", fclass), name)
		if mine.is_empty():
			return []
		return [mine, "default" if mine.is_static or info.is_empty() else me()]
	if callee.obj.k == "name" and not locals.has(callee.obj.id) and (lower._classes.has(callee.obj.id) or lower._systems.has(callee.obj.id)):
		var named := lower.view_call_of(callee.obj.id, name)
		if named.is_empty():
			return []
		if not named.is_static:
			err(e, "PGD0108", "`%s` plays on a node. Call it on one (`knight.%s(...)`), or make it a `static func`." % [name, name])
			return [named, ""]
		return [named, "default"]
	if not lower._classes.values().any(func(c): return c.view_calls.has(name)):
		return []
	var o := expr(callee.obj)
	var other: String = "" if PurrLower.moving_body(o[1].trim_prefix("Entity:")) != "" else o[1].substr(7) if o[1].begins_with("Entity:") else o[1].substr(4) if o[1].begins_with("Row:") else ""
	var theirs: Dictionary = lower.view_call_of(other, name) if other != "" else {}
	if theirs.is_empty():
		if other != "":
			return []   # A known class that has no such view call: the call is refused as any other local function's
		if o[1] != "":
			err(e, "PGD0108", "Can't call the view call `%s` without the node's class. Type the variable (`var k: Knight`) or write `(node as Knight).%s(...)`." % [name, name])
		return [{}, ""]
	return [theirs, "default" if theirs.is_static else (o[0] + ".entity" if o[1].begins_with("Row:") else o[0])]


# What a call of a view call becomes: its event, with the entity it plays on, its number and each value it is handed.
# What the call leaves out is sent as the parameter's default.
func _view_call_send(e: Dictionary, shown: Dictionary, on: String) -> Array:
	if shown.is_empty() or on == "":
		return ["", ""]
	if worker:
		err(e, "PGD0109", "`%s` is a worker, so it can't call the view call `%s`: the match sends one, and a worker has only what it is passed. Return what it made, and call `%s` in the code that awaits it." % [fname, shown.fn, shown.fn])
		_worker_said = true
		return ["", ""]
	var params: Array = shown.params
	var least := params.size()
	while least > 0 and params[least - 1].preset != null:
		least -= 1
	if e.args.size() < least or e.args.size() > params.size():
		err(e, "PGD0022", "`%s` takes %s." % [shown.fn, ("%d argument%s" % [least, "" if least == 1 else "s"]) if least == params.size() else "%d to %d arguments" % [least, params.size()]])
		return ["", ""]
	var parts := PackedStringArray(["self = %s" % on, "line = %d" % shown.line])
	for i in params.size():
		var given := expr(e.args[i] if i < e.args.size() else params[i].preset)
		if given[0] == "":
			return ["", ""]
		var want: String = params[i].type
		if want == "int" and given[1] == "PlayerID":
			if not planning:
				lower.note_player("view_call:%s.%s.%d" % [shown.cls, shown.fn, i], "int", "PlayerID")
			parts.append("a%d = 0" % i)
			continue
		if want == "PlayerID":
			note_nobody("view_call:%s.%s.%d" % [shown.cls, shown.fn, i], params[i].name, e.args[i] if i < e.args.size() else params[i].preset)
		if want == "PlayerID" and given[1] == "int":
			parts.append("a%d = %s" % [i, _as_player_id(given)])
			continue
		# A number for a text, a text for a number: said here, where the call is. The rest is the match's to check
		if given[1] != want and want in VIEW_CALL_PLAIN and given[1] in VIEW_CALL_PLAIN and not (want == "float" and given[1] == "int"):
			err(e.args[i] if i < e.args.size() else e, "PGD0108", "`%s` takes `%s: %s`, and this is %s %s." % [shown.fn, params[i].name, want, "an" if given[1] == "int" else "a", given[1]])
			return ["", ""]
		parts.append("a%d = %s" % [i, given[0]])
	return ["Send(Godot.Views.%s { %s })" % [shown.event, ", ".join(parts)], "void"]


func _add_view_capture(captures: Array, cap_by_key: Dictionary, key: String, r: Array, tok: Dictionary) -> String:
	if cap_by_key.has(key):
		return cap_by_key[key]
	var pt := lower.purr_of_ctx(r[1])
	var named := key.get_slice(":", 1)   # `var:seeker`, `cls:Rules.seeker`, `sys:p.seeker`
	if pt == "":
		err(tok, "PGD0099", "`Simulated.view` can't capture `%s` (%s). Capture a value, String, Array, Dictionary or simulated node." % [named, r[1]])
		return ""
	# The lambda would get the number the match has for it, of which none is `null` and none can be instantiated
	if r[1] == "PackedScene":
		err(tok, "PGD0099", "`Simulated.view` can't capture `%s` (PackedScene), which the match has as a number. If only views use it, start its name with `_`. Otherwise capture a value that says which scene to show." % named)
		return ""
	var pname := "a%d" % captures.size()
	cap_by_key[key] = pname
	var place := {"k": "name", "id": named.get_slice(".", 0)}
	if named.contains("."):
		place = {"k": "attr", "obj": place, "name": named.get_slice(".", 1)}
	captures.append({"key": key, "param": pname, "expr_text": r[0], "purr": pt, "type": r[1],
		"players": nobody_key(place) if PurrLower.has_player_type(r[1]) and key.get_slice(":", 0) in ["var", "cls", "sys"] else ""})
	return pname


static func _dedent_view_body(raw: String) -> String:
	var lines := raw.replace("\r", "").split("\n")
	var start := 0
	while start < lines.size() and lines[start].strip_edges() == "":
		start += 1
	var end := lines.size() - 1
	while end >= start and lines[end].strip_edges() == "":
		end -= 1
	if start > end:
		return "pass"
	if start == end:
		return lines[start].strip_edges()
	var kept := lines.slice(start, end + 1)
	var min_indent := 1000000
	for l in kept:
		if l.strip_edges() == "":
			continue
		var w := 0
		while w < l.length() and (l[w] == " " or l[w] == "\t"):
			w += 1
		min_indent = mini(min_indent, w)
	if min_indent == 1000000:
		min_indent = 0
	var out := PackedStringArray()
	for l in kept:
		out.append(l.substr(min_indent) if l.length() >= min_indent else "")
	return "\n".join(out)


# ---------------------------------------------------------------------------
# String, Array[T], and Dictionary[K, V] operations

func _str_call(e: Dictionary) -> Array:
	if e.args.is_empty():
		return ["\"\"", "String"]
	if e.args.size() == 1 and e.args[0].k == "str":
		return ["\"%s\"" % PurrLower._escape_str(e.args[0].text), "String"]
	var parts := ""
	var given := _in_turn(e.args)
	for i in e.args.size():
		var a: Dictionary = e.args[i]
		if a.k == "str":
			parts += PurrLower._escape_str(a.text).replace("{", "{{").replace("}", "}}")
			continue
		var r := _written_out(a, given[i])
		if r[0] == "":
			return ["", ""]
		if e.args.size() == 1 and r[1] == "String":
			return [r[0], "String"]
		parts += "{" + r[0] + "}"
	return ["$\"%s\"" % parts, "String"]


# "%.2f / %d" % [a, b]: GDScript's format, its places read when the game is built, each value written as the match
# writes text: `%.2f` is Purr's `F2`, `%d` a whole number (a float's cut toward zero, as
# Godot's), `%x` hex with a `-` before a negative's (as Godot's), `%v` a vector's parts as `%f`. A width, `0`, `-` and
# `+` are Godot's: the sign counted in the width, zeros after it (Godot.Pad).
func _format(e: Dictionary) -> Array:
	var fmt: String = e.l.text
	var right: Dictionary = e.r
	while right.k == "paren":
		right = right.e
	var given: Array = right.items if right.k == "array" else [right]
	var values := _in_turn(given)
	if right.k != "array" and values[0][1].begins_with("Array["):   # (Godot reads its items as the values, however many there are then)
		err(right, "PGD0107", "Godot takes an array after `%` as the list of values, one for each place, and the match knows its size only as it runs. To write the array itself, put it in brackets: `\"%s\" % [cards]`. To write its items, name them: `% [cards[0], cards[1]]`.")
		return ["", ""]
	var parts := []   # [kind, text]: "text" written as it is, "in" a value inside $"...", "call" an expression joined by +
	var used := 0
	var i := 0
	while i < fmt.length():
		var c := fmt[i]
		if c != "%":
			parts.append(["text", c])
			i += 1
			continue
		i += 1
		if i >= fmt.length():
			err(e, "PGD0107", "The format ends with a lone `%`. Write `%%` for a percent sign: `\"%d%%\" % share`.")
			return ["", ""]
		if fmt[i] == "%":
			parts.append(["text", "%"])
			i += 1
			continue
		var left := false
		var plus := false
		var zeros := false
		while i < fmt.length() and fmt[i] in ["-", "+"]:
			if fmt[i] == "-":
				left = true
			else:
				plus = true
			i += 1
		if i < fmt.length() and fmt[i] == "0":
			zeros = true
			i += 1
		var width_text := ""
		while i < fmt.length() and fmt[i] >= "0" and fmt[i] <= "9":
			width_text += fmt[i]
			i += 1
		var precision := -1
		var star := i < fmt.length() and fmt[i] == "*"
		if i < fmt.length() and fmt[i] == ".":
			i += 1
			var digits := ""
			while i < fmt.length() and fmt[i] >= "0" and fmt[i] <= "9":
				digits += fmt[i]
				i += 1
			precision = digits.to_int() if digits != "" else 0
			star = star or (i < fmt.length() and fmt[i] == "*")
		if star:
			err(e, "PGD0107", "A width or precision given as a value (`*`) isn't supported in simulated code: its text must be known when the game is built. Write the number in the format, like `%5d` or `%.2f`.")
			return ["", ""]
		if i >= fmt.length():
			err(e, "PGD0107", "The format `%s` ends inside a place. End it with its letter, like `%%d`, `%%s` or `%%.2f`, or write `%%%%` for a percent sign." % fmt)
			return ["", ""]
		var kind := fmt[i]
		i += 1
		if not kind in ["s", "d", "f", "x", "X", "v"]:
			if kind == "c":
				err(e, "PGD0107", "`%c` isn't supported in simulated code. Write the character in the format itself, or keep it in a String and use `%s`.")
			elif kind == "o":
				err(e, "PGD0107", "`%o` (octal) isn't supported in simulated code. Use `%d`, or `%x` for hex.")
			else:
				err(e, "PGD0107", "`%%%s` isn't a format GDScript has. Use `%%s`, `%%d`, `%%f`, `%%.2f`, `%%x`, `%%X` or `%%v`, or `%%%%` for a percent sign." % kind)
			return ["", ""]
		if used >= given.size():
			err(e, "PGD0107", "The format has more places than the %d value%s given. Give one value for each place: `\"%%d / %%d\" %% [a, b]`." % [given.size(), "" if given.size() == 1 else "s"])
			return ["", ""]
		var v: Array = values[used]
		used += 1
		if v[0] == "":
			return ["", ""]
		if kind == "s":
			v = _written_out(given[used - 1], v)
			if v[0] == "":
				return ["", ""]
		elif kind == "d":
			v = _player_number(given[used - 1], v)
		var t: String = v[1]
		var number := t in ["int", "float"] or t.begins_with("Enum:")
		var value: String = v[0]
		if t.begins_with("Enum:"):
			value = "int(%s)" % value
			t = "int"
		var text := ""   # the value written, before its width
		var raw := ""    # it inside $"{...}", when it is one
		match kind:
			"s":
				if t == "String":
					text = value
				elif number or t in ["bool", "Vector2", "Vector3", "Vector2i", "Vector3i"]:
					raw = value
				else:
					err(given[used - 1], "PGD0107", "`%%s` of a %s isn't text simulated code writes. Format the parts you want to show, like `\"%%d\" %% node.hp`." % t)
					return ["", ""]
			"d":
				if not number:
					err(given[used - 1], "PGD0107", "`%%d` needs a number, and this is a %s. Use `%%s` for text and other values." % t)
					return ["", ""]
				raw = value if t == "int" else "int(%s)" % value
			"x", "X":
				if not number:
					err(given[used - 1], "PGD0107", "`%%%s` needs a whole number, and this is a %s." % [kind, t])
					return ["", ""]
				var hex := "HexUpper" if kind == "X" else "Hex"
				lower._extra_helpers[hex] = "    string %s(int v)\n    {\n        if (v < 0) return \"-\" + $\"{(-long(v)):%s}\";\n        return $\"{v:%s}\";\n    }" % [hex, kind, kind]
				text = "Godot.%s(%s)" % [hex, value if t == "int" else "int(%s)" % value]
			"f", "v":
				if kind == "f" and not number:
					err(given[used - 1], "PGD0107", "`%%f` needs a number, and this is a %s. Use `%%v` for a vector, `%%s` for other values." % t)
					return ["", ""]
				if kind == "v" and not t in ["Vector2", "Vector3", "Vector2i", "Vector3i"]:
					err(given[used - 1], "PGD0107", "`%%v` needs a vector, and this is a %s. Use `%%f` for a number, `%%s` for other values." % t)
					return ["", ""]
				if kind == "v" and (left or plus or zeros or width_text != ""):
					err(e, "PGD0107", "A width or sign on `%v` isn't supported in simulated code. Format each part: `\"(%6.2f, %6.2f)\" % [v.x, v.y]`.")
					return ["", ""]
				var decimals := 6 if precision < 0 else precision
				if decimals > 9:
					err(e, "PGD0107", "`%%.%d%s` has too many decimals: the match's float has 9 that mean something. Use `%%.9%s` or fewer." % [precision, kind, kind])
					return ["", ""]
				raw = value if t in ["Vector2i", "Vector3i"] else "%s:F%d" % [_interpolated(value), decimals]
		if raw != "" and not raw.contains(":F"):
			raw = _interpolated(raw)
		if width_text == "" and not plus:
			parts.append(["in", raw] if raw != "" else ["call", text])
			continue
		if text == "":
			text = "$\"{%s}\"" % raw
		# Spaces are Purr's own; a sign, or zeros after one, is Godot.Pad's
		if kind == "s" or (left or not zeros) and not plus:
			parts.append(["call", "%s.%s(%d)" % [_interpolated(text) if kind == "s" else text, "PadRight" if left else "PadLeft", width_text.to_int()]])
			continue
		lower._extra_helpers["Pad"] = PAD
		parts.append(["call", "Godot.Pad(%s, %d, %s, %s, %s)" % [text, width_text.to_int(), str(zeros), str(left), str(plus)]])
	if used < given.size():
		err(e, "PGD0107", "%d value%s given for the format's %d place%s. Give one value for each place, or add the place: `%%d`, `%%s`, `%%.2f`." % [given.size(), "" if given.size() == 1 else "s", used, "" if used == 1 else "s"])
		return ["", ""]
	# Text and values side by side make one $"...", each other part is joined by +
	var joined := PackedStringArray()
	var run := ""
	var interpolated := false
	for p in parts:
		if p[0] == "call":
			if run != "":
				joined.append(("$\"%s\"" if interpolated else "\"%s\"") % run)
			run = ""
			interpolated = false
			joined.append(p[1])
		elif p[0] == "in":
			if not interpolated:
				run = run.replace("{", "{{").replace("}", "}}")
			interpolated = true
			run += "{%s}" % p[1]
		else:
			var lit := PurrLower._escape_str(p[1])
			run += lit.replace("{", "{{").replace("}", "}}") if interpolated else lit
	if run != "" or joined.is_empty():
		joined.append(("$\"%s\"" if interpolated else "\"%s\"") % run)
	if joined.size() == 1:
		return [joined[0], "String"]
	return ["(%s)" % " + ".join(joined), "String"]


# A value inside $"{...}": a name or a member as it is, anything else in parentheses, so a `:` in it isn't a format's
static func _interpolated(value: String) -> String:
	var plain := RegEx.create_from_string("^[A-Za-z_][A-Za-z0-9_.]*$")
	if plain.search(value) != null:
		return value
	if value.begins_with("(") and value.ends_with(")"):
		var depth := 0
		for i in value.length():
			depth += 1 if value[i] == "(" else -1 if value[i] == ")" else 0
			if depth == 0 and i < value.length() - 1:
				break
			if depth == 0:
				return value   # one parenthesis around it all already
	return "(%s)" % value


# Godot's width of a format's place, on the text the match wrote: a sign counted in it, zeros after the sign, `-` on
# the right with spaces. A float rounded to zero has no `-` (the match's text), so `%+.2f` of -0.001 is `+0.00`.
const PAD := "    string Pad(string text, int width, bool zeros, bool left, bool plus)\n    {\n        bool minus = text.StartsWith(\"-\");\n        string sign = minus ? \"-\" : plus ? \"+\" : \"\";\n        string body = minus ? text.Substring(1) : text;\n        if (left) return (sign + body).PadRight(width);\n        return zeros ? sign + body.PadLeft(width - sign.length, '0') : (sign + body).PadLeft(width);\n    }"


# What Godot makes of a text that holds nothing, where it's looked for: it's in no text, and splits one into its letters
const OF_NONE := {
	"Contains": "    bool Contains(string text, string what)\n    {\n        return what.length > 0 && text.Contains(what);\n    }",
	"IndexOf": "    int IndexOf(string text, string what)\n    {\n        return what.length > 0 ? text.IndexOf(what) : -1;\n    }",
	"Split": "    List<string> Split(string text, string by)\n    {\n        if (by.length > 0 || text.length == 0) return text.Split(by);\n        mut List<string> letters = [];\n        for (mut int i = 0; i < text.length; i++) letters.Add(text.Substring(i, 1));\n        return letters;\n    }"}


func _looked_for(how: String, text: String, what: String) -> String:
	if RegEx.create_from_string("^\"([^\"\\\\]|\\\\.)+\"$").search(what) != null:   # written there, and it holds something
		return "%s.%s(%s)" % [text, how, what]
	lower._extra_helpers[how] = OF_NONE[how]
	return "Godot.%s(%s, %s)" % [how, text, what]


func _string_method(e: Dictionary, recv: String, name: String, args: Array, texts: PackedStringArray) -> Array:
	match name:
		"length":
			return ["%s.length" % recv, "int"]
		"is_empty":
			return ["(%s.length == 0)" % recv, "bool"]
		"contains":
			return [_looked_for("Contains", recv, texts[0]), "bool"] if args.size() == 1 else _bad_arity(e, "String.contains", 1)
		"begins_with":
			return ["%s.StartsWith(%s)" % [recv, texts[0]], "bool"] if args.size() == 1 else _bad_arity(e, "String.begins_with", 1)
		"ends_with":
			return ["%s.EndsWith(%s)" % [recv, texts[0]], "bool"] if args.size() == 1 else _bad_arity(e, "String.ends_with", 1)
		"find":
			return [_looked_for("IndexOf", recv, texts[0]), "int"] if args.size() == 1 else _bad_arity(e, "String.find", 1)
		"substr":
			if args.size() == 1 and _above_zero(e.args[0]):
				return ["%s.Substring(%s)" % [recv, texts[0]], "String"]
			if args.size() == 2 and _above_zero(e.args[0]) and _above_zero(e.args[1]):
				return ["%s.Substring(%s, %s)" % [recv, texts[0], texts[1]], "String"]
			if args.size() in [1, 2]:   # one that begins before the text is empty in Godot, and -1 long is to its end
				lower._extra_helpers["Part"] = "    string Part(string text, int from, int length)\n    {\n        if (from < 0 || length < -1) return \"\";\n        return length < 0 ? text.Substring(from) : text.Substring(from, length);\n    }"
				return ["Godot.Part(%s, %s, %s)" % [recv, texts[0], texts[1] if args.size() == 2 else "-1"], "String"]
			return _bad_arity(e, "String.substr", 2)
		"to_upper":
			return ["%s.ToUpper()" % recv, "String"]
		"to_lower":
			return ["%s.ToLower()" % recv, "String"]
		"strip_edges":
			if args.size() > 2:
				return _bad_arity(e, "String.strip_edges", 2)
			var sides := [texts[0] if args.size() > 0 else "true", texts[1] if args.size() > 1 else "true"]
			match sides:
				["true", "true"]: return ["%s.Trim()" % recv, "String"]
				["true", "false"]: return ["%s.TrimStart()" % recv, "String"]
				["false", "true"]: return ["%s.TrimEnd()" % recv, "String"]
			lower._extra_helpers["StripEdges"] = "    string StripEdges(string text, bool left, bool right)\n    {\n        string rest = left ? text.TrimStart() : text;\n        return right ? rest.TrimEnd() : rest;\n    }"
			return ["Godot.StripEdges(%s, %s, %s)" % [recv, sides[0], sides[1]], "String"]
		"replace":
			return ["%s.Replace(%s, %s)" % [recv, texts[0], texts[1]], "String"] if args.size() == 2 else _bad_arity(e, "String.replace", 2)
		"split":
			return [_looked_for("Split", recv, texts[0]), "Array[String]"] if args.size() == 1 else _bad_arity(e, "String.split", 1)
		"casecmp_to":
			return ["%s.CompareTo(%s)" % [recv, texts[0]], "int"] if args.size() == 1 else _bad_arity(e, "String.casecmp_to", 1)
		"nocasecmp_to":
			return ["%s.ToLower().CompareTo(%s.ToLower())" % [recv, texts[0]], "int"] if args.size() == 1 else _bad_arity(e, "String.nocasecmp_to", 1)
		"to_int":
			return [_int_of(recv), "int"]
		"to_float":
			return [_float_of(recv), "float"]
	err(e, "PGD0022", "Cannot call `String.%s` in simulation. Move local work to a view or `_process`." % name)
	return ["", ""]


# A list or a dictionary is given `value`, or asked for it: `part` is "[]" for what it holds, "{}" for a dictionary's keys
func _note_nobody_in(list: Dictionary, part: String, value: Dictionary) -> void:
	var of := nobody_key(list) if not list.is_empty() else ""
	if of != "":
		note_nobody(of + part, _place_text(list), value)


func _array_method(e: Dictionary, recv: String, arr_type: String, name: String, args: Array, texts: PackedStringArray, recv_node := {}) -> Array:
	if name in ["has", "find", "rfind", "count"] and args.size() > 0 and not recv_node.is_empty():
		var held := PurrLowerLists.sought(self, recv_node, [recv, arr_type], e.args[0], args[0])
		if held[0] == "":
			return held
		recv = held[0]
		arr_type = held[1]
	var g := PurrLower.parse_generic(arr_type)
	var elem_ctx: String = g[1]
	var elem_purr := lower.purr_of_ctx(elem_ctx)
	if name in ["append_array", "assign"] and args.size() == 1 and PurrLower.has_player_type(elem_ctx) and not recv_node.is_empty():
		note_nobody(nobody_key(recv_node), _place_text(recv_node), e.args[0])
	var elem_arg := func(idx: int) -> String:
		var a: Array = args[idx]
		if PurrLower.has_player_type(elem_ctx) and idx < e.args.size():
			_note_nobody_in(recv_node, "[]", e.args[idx])
		if (elem_ctx == "int" or elem_ctx == "?") and a[1] == "PlayerID":
			if not recv_node.is_empty():
				_record_slot(recv_node, arr_type, "Array[PlayerID]")
		elif elem_ctx == "?" and a[1] != "" and a[1] != "?":
			if not recv_node.is_empty():
				_record_slot(recv_node, arr_type, "Array[%s]" % a[1])
		elif PurrLower.has_player_type(a[1]) and PurrLower.merge_player_type(elem_ctx, a[1]) != elem_ctx:
			if not recv_node.is_empty():
				_record_slot(recv_node, arr_type, "Array[%s]" % a[1])
		elif elem_ctx == "PlayerID" and a[1] == "int":
			return _as_player_id(a)
		return _kept_as([texts[idx], a[1]], elem_ctx)
	if name in ["append_array", "assign"] and args.size() == 1:
		texts = [_kept_as([texts[0], args[0][1]], arr_type)]
	match name:
		"size":
			return ["%s.count" % recv, "int"]
		"is_empty":
			return ["(%s.count == 0)" % recv, "bool"]
		"append", "push_back":
			return ["%s.Add(%s)" % [recv, elem_arg.call(0)], "void"] if args.size() == 1 else _bad_arity(e, "Array." + name, 1)
		"push_front":
			return ["%s.Insert(0, %s)" % [recv, elem_arg.call(0)], "void"] if args.size() == 1 else _bad_arity(e, "Array.push_front", 1)
		"insert":
			if args.size() != 2:
				return _bad_arity(e, "Array.insert", 2)
			if args[0][1] == "PlayerID":
				err(e.args[0], "PGD0014", "A player isn't an array index. Use a `Dictionary[int, ...]` keyed by player instead of indexing an `Array` with one.")
				return ["", ""]
			return ["%s.Insert(%s, %s)" % [recv, _at_index(e.args[0], args[0], recv + ".count", recv_node), elem_arg.call(1)], "void"]
		"remove_at":
			if args.size() != 1:
				return _bad_arity(e, "Array.remove_at", 1)
			if args[0][1] == "PlayerID":
				err(e.args[0], "PGD0014", "A player isn't an array index. Use `erase(player)` to remove a player from an `Array`.")
				return ["", ""]
			return ["%s.RemoveAt(%s)" % [recv, _at_index(e.args[0], args[0], recv + ".count", recv_node)], "void"]
		"erase":
			if (PurrLowerRects.TYPES.has(elem_ctx) or _by_parts(elem_ctx)) and args.size() == 1:
				return ["%s(%s, %s)" % [PurrLowerLists._need(self, "Erase", elem_purr), recv, texts[0]], "void"]
			return ["%s.Remove(%s)" % [recv, elem_arg.call(0)], "bool"] if args.size() == 1 else _bad_arity(e, "Array.erase", 1)
		"clear":
			return ["%s.Clear()" % recv, "void"]
		"has":
			if (PurrLowerRects.TYPES.has(elem_ctx) or _by_parts(elem_ctx)) and args.size() == 1:
				return ["(%s >= 0)" % PurrLowerRects.found(self, recv, elem_ctx, texts[0]), "bool"]
			return ["%s.Contains(%s)" % [recv, elem_arg.call(0)], "bool"] if args.size() == 1 else _bad_arity(e, "Array.has", 1)
		"find" when args.size() == 1:
			if PurrLowerRects.TYPES.has(elem_ctx) or _by_parts(elem_ctx):
				return [PurrLowerRects.found(self, recv, elem_ctx, texts[0]), "int"]
			return ["%s.IndexOf(%s)" % [recv, elem_arg.call(0)], "int"]
		"duplicate":
			return [recv, arr_type]
		"front":
			return ["%s[0]" % recv, elem_ctx]
		"back":
			if _has_call(recv_node):
				recv = _once(e, recv, arr_type, "list")
			return ["%s[%s.count - 1]" % [recv, recv], elem_ctx]
		"resize":
			if args.size() != 1:
				return _bad_arity(e, "Array.resize", 1)
			if args[0][1] == "PlayerID":
				_player_arith_err(e.args[0], "resize")
				return ["", ""]
			if elem_ctx == "PackedScene":
				return ["%s(%s, %s)" % [PurrLowerLists._need(self, "Resize", elem_ctx), recv, texts[0]], "void"]
			return ["%s.Resize(%s)" % [recv, texts[0]], "void"]
		"sort":
			var a := "a" if not locals.has("a") and not locals.has("b") else "a__%d_%d" % [e.line, e.col]
			var b := "b" + a.substr(1)
			if elem_ctx == "String":
				return ["%s.Sort(%s, %s) { return %s.CompareTo(%s) < 0; }" % [recv, a, b, a, b], "void"]
			if elem_ctx in ["int", "float"]:
				return ["%s.Sort(%s, %s) { return %s < %s; }" % [recv, a, b, a, b], "void"]
			if elem_ctx == "PlayerID":
				err(e, "PGD0022", "A player can't be ordered, so `sort()` doesn't apply to a list of players. Keep join order, or sort by a separate score.")
				return ["", ""]
			err(e, "PGD0022", "`sort()` needs an `Array[int]`, `Array[float]` or `Array[String]`. This is `%s`." % arr_type)
			return ["", ""]
		"pop_back":
			if elem_purr == "":
				return ["", elem_ctx]
			return ["%s(%s)" % [PurrLowerLists._need(self, "PopBack", elem_ctx if elem_ctx == "PackedScene" else elem_purr), recv], elem_ctx]
		"reverse":
			if elem_purr == "":
				return ["", "void"]
			var hname := "Reverse_" + _mangle_type(elem_purr)
			lower._extra_helpers[hname] = "    void %s(mut List<%s> list)\n    {\n        mut int lo = 0;\n        mut int hi = list.count - 1;\n        while (lo < hi)\n        {\n            %s tmp = list[lo];\n            list[lo] = list[hi];\n            list[hi] = tmp;\n            lo += 1;\n            hi -= 1;\n        }\n    }" % [hname, elem_purr, elem_purr]
			return ["Godot.%s(%s)" % [hname, recv], "void"]
	var more := PurrLowerLists.method(self, e, recv, arr_type, name, texts, elem_arg)
	if not more.is_empty():
		return more
	err(e, "PGD0022", "Cannot call `%s.%s` in simulation. Move local work to a view or `_process`." % [arr_type, name])
	return ["", ""]


func _dict_method(e: Dictionary, recv: String, dict_type: String, name: String, args: Array, texts: PackedStringArray, recv_node := {}) -> Array:
	var g := PurrLower.parse_generic(dict_type)
	var k_ctx: String = g[1]
	var v_ctx: String = g[2]
	var k_purr := lower.purr_of_ctx(k_ctx)
	var v_purr := lower.purr_of_ctx(v_ctx)
	var key_arg := func(idx: int) -> String:
		var a: Array = args[idx]
		if k_ctx == "PlayerID" and idx < e.args.size():
			_note_nobody_in(recv_node, "{}", e.args[idx])
		if (k_ctx == "int" or k_ctx == "?") and a[1] == "PlayerID":
			if not recv_node.is_empty():
				_record_slot(recv_node, dict_type, "Dictionary[PlayerID, ?]")
		elif k_ctx == "?" and a[1] != "" and a[1] != "?":
			if not recv_node.is_empty():
				_record_slot(recv_node, dict_type, "Dictionary[%s, ?]" % a[1])
		elif k_ctx == "PlayerID" and a[1] == "int":
			return _as_player_id(a)
		return _kept_as([texts[idx], a[1]], k_ctx)
	var val_arg := func(idx: int) -> String:
		var a: Array = args[idx]
		if PurrLower.has_player_type(v_ctx) and idx < e.args.size():
			_note_nobody_in(recv_node, "[]", e.args[idx])
		if (v_ctx == "int" or v_ctx == "?") and a[1] == "PlayerID":
			if not recv_node.is_empty():
				_record_slot(recv_node, dict_type, "Dictionary[?, PlayerID]")
		elif v_ctx == "?" and a[1] != "" and a[1] != "?":
			if not recv_node.is_empty():
				_record_slot(recv_node, dict_type, "Dictionary[?, %s]" % a[1])
		elif PurrLower.has_player_type(a[1]) and PurrLower.merge_player_type(v_ctx, a[1]) != v_ctx:
			if not recv_node.is_empty():
				_record_slot(recv_node, dict_type, "Dictionary[?, %s]" % a[1])
		elif v_ctx == "PlayerID" and a[1] == "int":
			return _as_player_id(a)
		return _kept_as([texts[idx], a[1]], v_ctx)
	match name:
		"size":
			return ["%s.count" % recv, "int"]
		"is_empty":
			return ["(%s.count == 0)" % recv, "bool"]
		"has":
			return ["%s.Has(%s)" % [recv, key_arg.call(0)], "bool"] if args.size() == 1 else _bad_arity(e, "Dictionary.has", 1)
		"get":
			if args.size() == 2:
				var kc: String = key_arg.call(0)
				var vc: String = val_arg.call(1)
				var rt: String = args[1][1] if v_ctx == "?" else v_ctx
				if e.args.size() == 2 and _may_change(e.args[1]) and not _kept.has(vc) and lower.purr_of_ctx(rt) != "":   # (worked out whether it's needed or not, after the key)
					if not _stays(e.args[0]) and _late(e.args[0]) == "" and not _of_its_class(e.args[0]):
						kc = _kept_before([kc, args[0][1] if k_ctx == "?" else k_ctx], e.args[0], _ahead.size(), "key")[0]
					vc = _kept_ahead(e.args[1], vc, rt, "default")
					_put += 1
				return ["(%s.Get(%s) ?? %s)" % [recv, kc, vc], rt]
			if args.size() == 1:
				if e.get("maybe", false):   # (a `T?`: _asks_none)
					return ["%s.Get(%s)" % [recv, key_arg.call(0)], v_ctx]
				return [("(%s.Get(%s) ?? -1)" if v_ctx == "PackedScene" else "(%s.Get(%s)!)") % [recv, key_arg.call(0)], v_ctx]
			return _bad_arity(e, "Dictionary.get", 2)
		"erase":
			return ["%s.Remove(%s)" % [recv, key_arg.call(0)], "bool"] if args.size() == 1 else _bad_arity(e, "Dictionary.erase", 1)
		"clear":
			return ["%s.Clear()" % recv, "void"]
		"duplicate":
			return [recv, dict_type]
		"keys":
			if k_purr == "" or v_purr == "":
				return ["", "Array[%s]" % k_ctx]
			var hname := "MapKeys_%s_%s" % [_mangle_type(k_purr), _mangle_type(v_purr)]
			lower._extra_helpers[hname] = "    List<%s> %s(Map<%s, %s> map)\n    {\n        mut List<%s> out = [];\n        foreach (var entry in map) out.Add(entry.key);\n        return out;\n    }" % [k_purr, hname, k_purr, v_purr, k_purr]
			return ["Godot.%s(%s)" % [hname, recv], "Array[%s]" % k_ctx]
		"values":
			if k_purr == "" or v_purr == "":
				return ["", "Array[%s]" % v_ctx]
			var hname := "MapValues_%s_%s" % [_mangle_type(k_purr), _mangle_type(v_purr)]
			lower._extra_helpers[hname] = "    List<%s> %s(Map<%s, %s> map)\n    {\n        mut List<%s> out = [];\n        foreach (var entry in map) out.Add(entry.value);\n        return out;\n    }" % [v_purr, hname, k_purr, v_purr, v_purr]
			return ["Godot.%s(%s)" % [hname, recv], "Array[%s]" % v_ctx]
	var more := PurrLowerLists.map_method(self, e, recv, dict_type, name, args, texts, key_arg, val_arg)
	if not more.is_empty():
		return more
	err(e, "PGD0022", "Cannot call `%s.%s` in simulation. Move local work to a view or `_process`." % [dict_type, name])
	return ["", ""]


# GDScript's own math (PurrLowerMath), called on a vector or on nothing
func _sum(e: Dictionary, name: String, sum: Array, on: String, type: String, args: Array) -> Array:
	if args.size() > sum[0] or args.size() < sum[0] - (1 if sum.size() > 3 else 0):
		return _bad_arity(e, name, sum[0])
	for a in args:
		if a[0] == "":
			return ["", ""]
	var gives: String = sum[1]
	if gives == "":
		gives = type if on != "" else args[0][1]
		if on == "" and gives == "int":
			if args.all(func(a): return a[1] == "int"):
				return args[0] if args.size() == 1 else ["int(%s)" % PurrLowerMath.written(sum, on, args, lower), "int"]
			gives = "float"
	return [PurrLowerMath.written(sum, on, args, lower), gives]


# What Godot makes of a type's name with nothing in its brackets
const _EMPTY := {"Vector2": "float2(0.0, 0.0)", "Vector3": "float3(0.0, 0.0, 0.0)", "Vector4": "float4(0.0, 0.0, 0.0, 0.0)",
	"Vector2i": "int2(0, 0)", "Vector3i": "int3(0, 0, 0)", "Color": "Color(0.0, 0.0, 0.0, 1.0)", "Quaternion": "quaternion.identity"}


func _bad_arity(e: Dictionary, fn: String, want: int) -> Array:
	err(e, "PGD0022", "`%s` takes %d argument%s." % [fn, want, "" if want == 1 else "s"])
	return ["", ""]


static func _mangle_type(pt: String) -> String:
	return pt.replace("<", "_").replace(">", "").replace(",", "_").replace(" ", "").replace(".", "_")


# ---------------------------------------------------------------------------
# SimulatedSystem parameter member access & calls: direct component / body access on `this` entity

# Whether `name` of a node of `cls` asks who has it: `is_owner`, or `mine`, its name before, where the script has no
# field called that
func _asks_owner(name: String, cls: String) -> bool:
	return name == "is_owner" or name == "mine" and lower.declaring(cls, "fields", name) == ""


func _sys_param_attr(e: Dictionary, pid: String, name: String, target: bool) -> Array:
	var sp: Dictionary = sys_params[pid]
	if sp.kind == "agent":
		return PurrLowerAgent.read(self, e, pid, name, target)
	if name == "process_mode":
		return PurrLowerOff.read(self, e, [me(), "Entity:" + sp.cls if sp.cls != "" else "Entity"], target)
	if name == "owner_id":
		if target:
			err(e, "PGD0100", "`owner_id` is read-only. Call `give_ownership(player)` or `remove_ownership()`.")
			return ["", ""]
		needs.world = maxi(needs.world, 1)
		lower._helpers_used["OwnerOf"] = true
		return ["Godot.OwnerOf(world, %s)" % me(), "PlayerID"]
	if _asks_owner(name, sp.cls):
		err(e, "PGD0100", "Read `%s` in a view. Compare `owner_id` in simulated code." % name, name)
		return ["", ""]
	if sp.kind == "comp":
		var cls: String = sp.cls
		var ci: Dictionary = lower._classes[cls]
		if ci.fields.has(name):
			sp.mode = 2 if target else maxi(sp.mode, 1)
			return ["%s.%s" % [pid, name], lower.field_ctx_type(ci.fields[name], cls)]
		var owner := lower.declaring(cls, "fields", name)
		if owner != "":
			for other_id in sys_params:
				if sys_params[other_id].kind == "comp" and sys_params[other_id].cls == owner:
					sys_params[other_id].mode = 2 if target else maxi(sys_params[other_id].mode, 1)
					return ["%s.%s" % [other_id, name], lower.field_ctx_type(lower._classes[owner].fields[name], owner)]
			needs.parents[owner] = 2 if target else maxi(needs.parents.get(owner, 0), 1)
			return ["%s.%s" % [PurrLower._comp_name(owner), name], lower.field_ctx_type(lower._classes[owner].fields[name], owner)]
		if ci.local_fields.has(name):
			err(e, "PGD0074", "`%s` is local. Use it in a view or remove the leading underscore." % name, name)
			return ["", ""]
		if lower.declaring(cls, "signals", name) != "":
			var shared := lower.shared_signal(cls, name)
			return [me(), "Signal:" + (shared if shared != "" else name)]
		if _without(e, cls + "." + name):
			return ["", ""]
		var xf := _sys_transform(sp.base, name, e, target)
		if not xf.is_empty():
			return xf
		err(e, "PGD0060", "%s has no simulated field `%s`. Fields starting with `_` are local." % [cls, name])
		return ["", ""]
	var xf := _sys_transform(sp.base, name, e, target, pid)
	if not xf.is_empty():
		return xf
	err(e, "PGD0019", "`%s` of a %s isn't supported." % [name, sp.base])
	return ["", ""]


func _mark_sys_body(bvar: String, base: String, target: bool) -> void:
	if sys_params.has(bvar):
		sys_params[bvar].mode = 2 if target else maxi(sys_params[bvar].mode, 1)
	else:
		needs.xf = 2 if target else maxi(needs.xf, 1)
	if sys_body_base == "":
		sys_body_base = base


func _sys_transform(base: String, id: String, e: Dictionary, target: bool, explicit_body := "") -> Array:
	var is_body: bool = PurrLower.BASES.get(base, "") != ""
	var is_flat: bool = base in PurrLower.FLAT_BASES
	var its := "Entity:" + str(sys_params.get(e.obj.id, {}).get("cls", "")) if e.get("k", "") == "attr" and e.obj.k == "name" else "Entity"
	if target and not is_flat and base != "SimulatedIdentity2D" and id in ["global_position", "quaternion"]:
		_lets_go(e, me(), its)
	if is_flat:
		var bvar: String = explicit_body if explicit_body != "" else (sys_body_param if sys_body_param != "" else "body")
		if base == "SimulatedCharacterBody2D":
			if id == "velocity":
				needs.character = 2 if target else maxi(needs.character, 1)
				return ["character.velocity", "Vector2"]
			if id in ["linear_velocity", "angular_velocity"]:
				err(e, "PGD0015", "`%s` is only for a RigidBody2D. Move a CharacterBody2D with `velocity` and `move_and_slide()`." % id)
				return ["", ""]
		var map := {"position": [bvar + ".position", "Vector2"], "global_position": [bvar + ".position", "Vector2"],
			"rotation": [bvar + ".angle", "float"], "global_rotation": [bvar + ".angle", "float"],
			"rewind": [bvar + ".rewind", "bool"]}
		if base != "SimulatedArea2D" and base != "SimulatedCharacterBody2D":
			map["linear_velocity"] = [bvar + ".velocity", "Vector2"]
			map["angular_velocity"] = [bvar + ".spin", "float"]
		if ANGLES.has(id) and not target:
			_mark_sys_body(bvar, base, false)
			return [_angle_2d(id, bvar + ".angle", _kept_read(e, id, me(), its, true)), "float"]
		if map.has(id):
			_mark_sys_body(bvar, base, target)
			return map[id]
		if id in ["rotation_degrees", "global_rotation_degrees", "transform", "global_transform", "scale", "global_scale", "skew"]:
			err(e, "PGD0015", "`%s` isn't supported. Use `rotation` (radians), `position` or `global_position`." % id)
			return ["", ""]
		return []
	if is_body:
		var bvar: String = explicit_body if explicit_body != "" else (sys_body_param if sys_body_param != "" else "body")
		if base == PurrLowerVehicle.BASE and PurrLowerVehicle.SAID.has(id):
			return PurrLowerVehicle.own_value(self, id)
		var map := {"position": [bvar + ".position", "Vector3"], "global_position": [bvar + ".position", "Vector3"],
			"quaternion": [bvar + ".rotation", "Quaternion"], "linear_velocity": [bvar + ".velocity", "Vector3"],
			"angular_velocity": [bvar + ".angularVelocity", "Vector3"], "rewind": [bvar + ".rewind", "bool"]}
		if base in PurrLower.RIGID_3D:
			map["mass"] = [bvar + ".mass", "float"]
		if map.has(id):
			_mark_sys_body(bvar, base, target)
			return map[id]
		if ANGLES.has(id) and not target:
			_mark_sys_body(bvar, base, false)
			return _angles(id, bvar + ".rotation", true, false, _kept_read(e, id, me(), its))
		if id in ["transform", "global_transform", "basis", "scale"]:
			err(e, "PGD0015", "`%s` isn't supported. Use `quaternion`, `position` or `global_position`." % id)
			return ["", ""]
		return []
	if base != "SimulatedComponent":
		var map := {"position": ["transform.localPosition", "Vector3"], "global_position": ["transform.position", "Vector3"],
			"quaternion": ["transform.localRotation", "Quaternion"], "scale": ["transform.localScale", "Vector3"]}
		if map.has(id):
			if target and id in ["position", "quaternion", "rotation", "scale"] and not _reparented_keep.is_empty() and _reparented_keep.has(me()):
				err(e, "PGD0105", "Reparenting overwrites `%s`. Use `reparent(parent, false)` to keep local coordinates." % id)
				return ["", ""]
			needs.xf = 2 if target else maxi(needs.xf, 1)
			_own_place = map[id][0]
			return map[id] if target else [PurrLowerPlain.read(self, map[id][0], _place_class(e)), map[id][1]]
		if ANGLES.has(id) and not target:
			needs.xf = maxi(needs.xf, 1)
			return _angles(id, "transform.localRotation", false, base == "SimulatedIdentity2D", _kept_read(e, id, me(), its), _place_class(e))
		if id in ["transform", "global_transform", "basis"]:
			err(e, "PGD0015", "`%s` isn't supported. Use `quaternion`, `position` or `global_position`." % id)
			return ["", ""]
	return []


func _sys_param_call(e: Dictionary, pid: String, name: String) -> Array:
	var sp: Dictionary = sys_params[pid]
	match name:
		"queue_free":
			return _freed(me(), "Entity:" + sp.cls)
		"reparent":
			return _reparent_call(e, me(), "Entity:" + sp.cls if sp.cls != "" else "Entity", true, {"k": "name", "id": pid})
		"get_parent", "get_child_count", "get_child":
			return _hierarchy_call(e, me(), "Entity:" + sp.cls, name)
		"give_ownership":
			if e.args.size() != 1:
				err(e, "PGD0100", "`give_ownership` takes one player: `give_ownership(player)`.")
				return ["", ""]
			return ["%s.Add(Owner { player = %s })" % [me(), _as_player_id(expr(e.args[0]))], "void"]
		"remove_ownership":
			if not e.args.is_empty():
				err(e, "PGD0100", "`remove_ownership()` takes no arguments.")
				return ["", ""]
			return [me() + ".Remove(Owner)", "void"]
		"set_multiplayer_authority":
			err(e, "PGD0100", "Use `give_ownership(player)` or `remove_ownership()` instead of `set_multiplayer_authority` on a simulated node.")
			return ["", ""]
		"get_multiplayer_authority":
			err(e, "PGD0100", "Read `owner_id` instead of `get_multiplayer_authority()` on a simulated node.")
			return ["", ""]
	var is_body: bool = PurrLower.BASES.get(sp.base, "") != ""
	var is_flat: bool = sp.base in PurrLower.FLAT_BASES
	var bvar: String = pid if sp.kind in ["body", "character"] else (sys_body_param if sys_body_param != "" else "body")
	if is_body and not is_flat:
		if FORCES.has(name):
			if sp.base not in PurrLower.RIGID_3D:
				err(e, "PGD0094", "`%s` is only for a RigidBody3D. `%s` is %s." % [name, pid, sp.base])
				return ["", ""]
			_mark_sys_body(bvar, sp.base, true)
			return _force_3d(e, name, bvar + ".")
	if is_flat:
		var rigid: bool = sp.base == "SimulatedRigidBody2D"
		var character: bool = sp.base == "SimulatedCharacterBody2D"
		if FORCES.has(name):
			if not rigid:
				err(e, "PGD0094", "`%s` is only for a RigidBody2D. `%s` is %s." % [name, pid, sp.base])
				return ["", ""]
			_mark_sys_body(bvar, sp.base, true)
			return _force_2d(e, name, bvar + ".")
		var states := {"is_on_floor": ["character.onFloor", "bool"], "is_on_wall": ["character.onWall", "bool"],
			"is_on_ceiling": ["character.onCeiling", "bool"], "is_on_floor_only": ["(character.onFloor && !character.onWall && !character.onCeiling)", "bool"],
			"is_on_wall_only": ["(character.onWall && !character.onFloor && !character.onCeiling)", "bool"],
			"is_on_ceiling_only": ["(character.onCeiling && !character.onFloor && !character.onWall)", "bool"],
			"get_floor_normal": ["character.floorNormal", "Vector2"], "get_wall_normal": ["character.wallNormal", "Vector2"],
			"get_platform_velocity": ["character.floorVelocity", "Vector2"]}
		if name == "move_and_slide" or states.has(name):
			if not character:
				err(e, "PGD0093", "`%s` is only for a CharacterBody2D. `%s` is %s." % [name, pid, sp.base])
				return ["", ""]
			if states.has(name):
				needs.character = maxi(needs.character, 1)
				return states[name]
			_mark_sys_body(bvar, sp.base, true)
			needs.character = 2
			needs.time = true
			needs.physics = true
			lower.physics = true
			_lets_go(e, me(), "Entity:" + sp.cls if sp.cls != "" else "Entity")
			return ["Godot.MoveAndSlide(physics, %s, character, time.dt)" % bvar, "bool"]
	if sp.kind == "comp" and not name.begins_with("_"):
		var chain: Array = lower._classes[sp.cls].get("chain", [sp.cls])
		for i in range(chain.size() - 1, -1, -1):
			var hcls: String = chain[i]
			if not lower._classes.has(hcls):
				continue
			var hci: Dictionary = lower._classes[hcls]
			var copy: Dictionary = hci.copies.get(name, {})
			if not copy.is_empty() and not hci.cmd_names.has(name) and not copy.get("rpc", false):
				return _sys_helper_call(e, sp, copy, hcls)
			for f in hci.funcs:
				if f.name == name and (hci.cmd_names.has(name) or f.get("rpc", false)):
					err(e, "PGD0072", "Simulated code can't call command `%s`. Call a helper, or send it from local code with `Simulated.send_command(node.%s, [...])`." % [name, name])
					return ["", ""]
				if f.name == name and f.read and not hci.bound_sim.has(name) and not hci.bound_local.has(name):
					return _sys_helper_call(e, sp, f, hcls)
	return []


# `enemy.heal(2)` in a system that takes `enemy: Enemy`: for the system's own node, so purrc hands it what the system has.
# Where a class under Enemy writes `heal` again, the one of the node's class
func _sys_helper_call(e: Dictionary, sp: Dictionary, f: Dictionary, hcls: String) -> Array:
	var called := _helper_call(e, f, hcls)
	var variants := _variants(sp.cls, f.name)
	if called[0] == "" or variants.size() == 1:
		return called
	return _for_node("this", sp.cls, f.name, variants, _given(e, f, hcls))


# ---------------------------------------------------------------------------
# Geometry, PurrMeshCollider, Chunks, BehaviorTree

func _geometry_mesh_method(e: Dictionary, recv: String, name: String, args: Array, texts: PackedStringArray) -> Array:
	match name:
		"clear":
			return ["%s.Clear()" % recv, "void"]
		"add_box":
			return ["%s.AddBox(%s)" % [recv, ", ".join(texts)], "void"] if args.size() == 2 else _bad_arity(e, "Geometry.Mesh.add_box", 2)
		"add_grid":
			if args.size() == 3:
				return ["%s.AddGrid(%s, %s, %s, default)" % [recv, texts[0], texts[1], texts[2]], "void"]
			if args.size() == 4:
				return ["%s.AddGrid(%s)" % [recv, ", ".join(texts)], "void"]
			return _bad_arity(e, "Geometry.Mesh.add_grid", 3)
		"add_sphere":
			return ["%s.AddSphere(%s)" % [recv, ", ".join(texts)], "void"] if args.size() == 4 else _bad_arity(e, "Geometry.Mesh.add_sphere", 4)
		"add_cylinder":
			return ["%s.AddCylinder(%s)" % [recv, ", ".join(texts)], "void"] if args.size() == 4 else _bad_arity(e, "Geometry.Mesh.add_cylinder", 4)
		"append":
			return ["%s.Append(%s)" % [recv, texts[0]], "void"] if args.size() == 1 else _bad_arity(e, "Geometry.MeshData.append", 1)
		"weld":
			var tol := texts[0] if args.size() == 1 else "0.0"
			return ["%s.Weld(%s)" % [recv, tol], "void"] if args.size() <= 1 else _bad_arity(e, "Geometry.MeshData.weld", 1)
		"recalculate_normals":
			return ["%s.RecalculateNormals()" % recv, "void"]
		"recalculate_tangents":
			return ["%s.RecalculateTangents()" % recv, "void"]
		"transform":
			return ["%s.Transform(%s)" % [recv, ", ".join(texts)], "void"] if args.size() == 3 else _bad_arity(e, "Geometry.MeshData.transform", 3)
		"flip_winding":
			return ["%s.FlipWinding()" % recv, "void"]
		"triangle_count":
			return ["%s.TriangleCount()" % recv, "int"]
		"get_bounds":
			return ["%s.GetBounds()" % recv, "Geometry.Bounds"]
		"valid":
			return ["%s.Valid()" % recv, "bool"]
	err(e, "PGD0022", "`Geometry.MeshData` has no method `%s`." % name)
	return ["", ""]


func _geometry_bounds_method(e: Dictionary, recv: String, name: String, args: Array) -> Array:
	if name == "center" and args.is_empty():
		return ["%s.Center()" % recv, "Vector3"]
	if name == "extents" and args.is_empty():
		return ["%s.Extents()" % recv, "Vector3"]
	err(e, "PGD0022", "`Geometry.Bounds` has no method `%s`. Use `center()` or `extents()`." % name)
	return ["", ""]


# What a NavMesh answers in the match: Navigation.Hit and Navigation.NearestPoint
const NAV_HIT := "    struct NavHit { bool hit; float3 point; }"
const NAV_NEAREST := "    struct NavNearest { bool found; int triangle; float3 point; }"


# The NavMeshes baked in the editor, by the calls a NavMesh of code's own has (_nav_mesh_method)
func _navigation_call(e: Dictionary, name: String) -> Array:
	var args := _path_given(e) if name == "find_path" and e.args.size() > 2 else _in_turn(e.args)
	if args.any(func(a: Array) -> bool: return a[0] == ""):
		return ["", ""]
	if name == "set_ground":
		return _set_ground(e, args)
	var gives := PurrLowerObstacle.gives(self, e, name, args)
	if not gives.is_empty():
		return gives
	var takes: Array = {"find_path": [3, "from, to, corners"], "raycast": [2, "from, to"], "nearest": [1, "point"]}.get(name, [])
	if takes.is_empty():
		err(e, "PGD0022", "`Navigation` has no method `%s`. Use `find_path`, `raycast`, `nearest`, `set_ground`, `set_obstacle`, `remove_obstacle` or `set_links`, or make a mesh of code's own with `Navigation.NavMesh.from_mesh`." % name)
		return ["", ""]
	if args.size() < takes[0] or args.size() > takes[0] + 1:
		err(e, "PGD0022", "`Navigation.%s(%s[, mask])` takes %d or %d arguments." % [name, takes[1], takes[0], takes[0] + 1])
		return ["", ""]
	var mask: String = args[takes[0]][0] if args.size() > takes[0] else "-1"
	var ask := {"agent": "", "said": "Navigation." + name, "at": "%s:%d:%d" % [lower._file.trim_prefix("res://"), e.get("line", 0), e.get("col", 1)], "class": _whose()}
	lower.navigation.layers_set = true   # (by any layers)
	if not planning and not lower.navigation_asks.has(ask):   # (an ancestor's function is lowered for each class that has it)
		lower.navigation_asks.append(ask)
	match name:
		"find_path":
			return ["Navigation.BakedPath(\"\", %s, %s, %s, %s)" % [args[0][0], args[1][0], mask, args[2][0]], "Enum:Navigation.PathStatus"]
		"raycast":
			lower._extra_helpers["NavHit_struct"] = NAV_HIT
			lower._extra_helpers["NavBakedRaycast"] = "    NavHit NavBakedRaycast(float3 from, float3 to, int mask)\n    {\n        bool blocked = Navigation.BakedRaycast(\"\", from, to, mask, out var pt);\n        return NavHit { hit = blocked, point = pt };\n    }"
			return ["Godot.NavBakedRaycast(%s, %s, %s)" % [args[0][0], args[1][0], mask], "Navigation.Hit"]
	lower._extra_helpers["NavNearest_struct"] = NAV_NEAREST
	lower._extra_helpers["NavBakedNearest"] = "    NavNearest NavBakedNearest(float3 p, int mask)\n    {\n        bool found = Navigation.BakedNearest(\"\", p, mask, out var pt);\n        return NavNearest { found = found, triangle = -1, point = pt };\n    }"
	return ["Godot.NavBakedNearest(%s, %s)" % [args[0][0], mask], "Navigation.NearestPoint"]


# What `find_path` is given, in Godot's order: where from, where to, the array it fills (where it is: whose it is, found
# once) and the mask, which Purr takes before that
func _path_given(e: Dictionary) -> Array:
	if PurrLowerAliases.changes_given(self, e, e.args[2], "find_path", true):
		return [["", ""]]
	return _in_turn(e.args, func(i: int) -> Array:
		if i != 2:
			return expr(e.args[i])
		return expr(_settled_place(e.args[2]) if _runs_code(e.args[2]) else e.args[2], true), {2: true})


# Whose code a navigation call is: "" for a static function, whose callers may be any
func _whose() -> String:
	return fclass if lower._classes.has(fclass) and not lower._find_func_any(fclass, fname).get("static", false) else ""


# `Navigation.set_ground(self, mesh)`: what the code's agents and `Navigation.find_path` walk is then not only what's baked
func _set_ground(e: Dictionary, args: Array) -> Array:
	if not args.size() in [2, 3] or not (args[0][1] == "Entity" or args[0][1].begins_with("Entity:")) or args[1][1] != "Navigation.NavMesh" \
			or args.size() > 2 and not args[2][1] in ["int", "float"]:
		err(e, "PGD0022", "`Navigation.set_ground(node, mesh[, radius])` takes a simulated node, a `Navigation.NavMesh` and how wide those are who walk it: `Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor), 0.5)`.")
		return ["", ""]
	if _flat_node(args[0][1]):
		err(e, "PGD0022", "`Navigation.set_ground` is for a 3D node, as ground lies across x and z with y up. For a 2D game keep the mesh in a field, and ask that one: `ground.find_path(from, to, corners)`.")
		return ["", ""]
	lower.navigation.grounds[_whose()] = true
	return ["Navigation.SetGround(%s, %s%s)" % [args[0][0], args[1][0], ", radius: " + args[2][0] if args.size() > 2 else ""], "void"]


func _nav_mesh_method(e: Dictionary, recv: String, name: String, args: Array) -> Array:
	match name:
		"triangle_count":
			if args.size() != 0:
				return _bad_arity(e, "Navigation.NavMesh.triangle_count", 0)
			return ["%s.TriangleCount()" % recv, "int"]
		"build":
			if args.size() != 0:
				return _bad_arity(e, "Navigation.NavMesh.build", 0)
			return ["%s.Build()" % recv, "bool"]
		"nearest":
			if args.size() < 1 or args.size() > 2:
				err(e, "PGD0022", "`Navigation.NavMesh.nearest(point[, mask])` takes 1 or 2 arguments.")
				return ["", ""]
			var mask: String = args[1][0] if args.size() == 2 else "-1"
			lower._extra_helpers["NavNearest_struct"] = NAV_NEAREST
			lower._extra_helpers["NavNearest_fn"] = "    NavNearest NavNearestPoint(Navigation.NavMesh nav, float3 p, int mask)\n    {\n        int tri = nav.Nearest(p, mask, out var pt);\n        return NavNearest { found = tri >= 0, triangle = tri, point = pt };\n    }"
			return ["Godot.NavNearestPoint(%s, %s, %s)" % [recv, args[0][0], mask], "Navigation.NearestPoint"]
		"find_path":
			if args.size() < 3 or args.size() > 4:
				err(e, "PGD0022", "`Navigation.NavMesh.find_path(from, to, corners[, mask])` takes 3 or 4 arguments.")
				return ["", ""]
			var mask: String = args[3][0] if args.size() == 4 else "-1"
			return ["%s.FindPath(%s, %s, %s, %s)" % [recv, args[0][0], args[1][0], mask, args[2][0]], "Enum:Navigation.PathStatus"]
		"raycast":
			if args.size() < 2 or args.size() > 3:
				err(e, "PGD0022", "`Navigation.NavMesh.raycast(from, to[, mask])` takes 2 or 3 arguments.")
				return ["", ""]
			var mask: String = args[2][0] if args.size() == 3 else "-1"
			lower._extra_helpers["NavHit_struct"] = NAV_HIT
			lower._extra_helpers["NavHit_fn"] = "    NavHit NavRaycast(Navigation.NavMesh nav, float3 from, float3 to, int mask)\n    {\n        bool blocked = nav.Raycast(from, to, mask, out var pt);\n        return NavHit { hit = blocked, point = pt };\n    }"
			return ["Godot.NavRaycast(%s, %s, %s, %s)" % [recv, args[0][0], args[1][0], mask], "Navigation.Hit"]
	err(e, "PGD0022", "`Navigation.NavMesh` has no method `%s`. Use `triangle_count`, `build`, `nearest`, `find_path` or `raycast`." % name)
	return ["", ""]


func _mesh_collider_call(e: Dictionary, name: String) -> Array:
	lower.physics = true
	var args := []
	for a in e.args:
		args.append(expr(a))
	match name:
		"set_mesh":
			if args.size() != 2:
				return _bad_arity(e, "PurrMeshCollider.set_mesh", 2)
			return ["%s.Add(Box3D.MeshCollider { vertices = %s.vertices, indices = %s.indices })" % [args[0][0], args[1][0], args[1][0]], "void"]
		"set_triangles":
			if args.size() != 3:
				return _bad_arity(e, "PurrMeshCollider.set_triangles", 3)
			return ["%s.Add(Box3D.MeshCollider { vertices = %s, indices = %s })" % [args[0][0], args[1][0], args[2][0]], "void"]
		"clear":
			if args.size() != 1:
				return _bad_arity(e, "PurrMeshCollider.clear", 1)
			return ["%s.Remove(Box3D.MeshCollider)" % args[0][0], "void"]
	err(e, "PGD0022", "`PurrMeshCollider` has no method `%s`. Use `set_mesh`, `set_triangles` or `clear`." % name)
	return ["", ""]


func _chunks_call(e: Dictionary, name: String) -> Array:
	lower.uses_chunks = true
	var args := []
	for a in e.args:
		args.append(expr(a))
	match name:
		"chunk_at":
			if args.size() != 2:
				return _bad_arity(e, "Chunks.chunk_at", 2)
			return ["Chunks.ChunkAt(%s, %s)" % [args[0][0], args[1][0]], "Vector3i"]
		"set_viewer":
			if args.size() < 2 or args.size() > 4:
				err(e, "PGD0022", "`Chunks.set_viewer(target, player[, radius[, dimension]])` takes 2 to 4 arguments.")
				return ["", ""]
			var parts := PackedStringArray(["player = " + _as_player_id(args[1])])
			if args.size() >= 3:
				parts.append("radius = " + args[2][0])
			if args.size() >= 4:
				parts.append("dimension = " + args[3][0])
			return ["%s.Add(Chunks.Viewer { %s })" % [args[0][0], ", ".join(parts)], "void"]
		"remove_viewer":
			if args.size() != 1:
				return _bad_arity(e, "Chunks.remove_viewer", 1)
			return ["%s.Remove(Chunks.Viewer)" % args[0][0], "void"]
		"attach":
			if args.size() != 2:
				return _bad_arity(e, "Chunks.attach", 2)
			return _set_visibility_group(args[0][0], args[1][0] + ".group")
	err(e, "PGD0022", "`Chunks` has no method `%s`. Use `chunk_at`, `set_viewer`, `remove_viewer` or `attach`." % name)
	return ["", ""]


func _audience_static_call(e: Dictionary, name: String) -> Array:
	var args := []
	for a in e.args:
		args.append(expr(a))
	match name:
		"only":
			if args.size() != 1:
				return _bad_arity(e, "Audience.only", 1)
			return ["Audience.Only(%s)" % _as_player_id(args[0]), "Audience"]
		"from":
			if args.size() != 1:
				return _bad_arity(e, "Audience.from", 1)
			if args[0][1] == "Array[int]":
				lower._extra_helpers["AudienceFromInts"] = "    Audience AudienceFromInts(List<int> ids)\n    {\n        mut Audience a = Audience.None;\n        for (var i = 0; i < ids.count; i++)\n            if (ids[i] > 0) a.Add(PlayerID(ids[i] - 1));\n        return a;\n    }"
				return ["Godot.AudienceFromInts(%s)" % args[0][0], "Audience"]
			return ["Audience.From(%s)" % args[0][0], "Audience"]
	err(e, "PGD0022", "`Audience` has no static method `%s`. Use `Audience.only(player)` or `Audience.from(players)`." % name)
	return ["", ""]


func _audience_method(e: Dictionary, recv: String, name: String, args: Array) -> Array:
	match name:
		"add":
			if args.size() != 1:
				return _bad_arity(e, "Audience.add", 1)
			return ["%s.Add(%s)" % [recv, _as_player_id(args[0])], "void"]
		"remove":
			if args.size() != 1:
				return _bad_arity(e, "Audience.remove", 1)
			return ["%s.Remove(%s)" % [recv, _as_player_id(args[0])], "void"]
		"contains":
			if args.size() != 1:
				return _bad_arity(e, "Audience.contains", 1)
			return ["%s.Contains(%s)" % [recv, _as_player_id(args[0])], "bool"]
	err(e, "PGD0022", "`Audience` has no method `%s`. Use `add`, `remove` or `contains`." % name)
	return ["", ""]


func _set_visibility_group(entity: String, group: String) -> Array:
	needs.world = 2
	lower._extra_helpers["VisSetGroup"] = "    void VisSetGroup(mut World world, Entity e, VisibilityGroup g)\n    {\n        Expected(e);\n        if (world.Has<Visibility>(e))\n        {\n            world.Edit<Visibility>(e, v) { v.group = g; }\n        }\n        else\n        {\n            e.PatchVisibility(Visibility { group = g });\n        }\n    }"
	return ["Godot.VisSetGroup(world, %s, %s)" % [entity, group], "void"]


func _component_visibility_target(target: Dictionary, name: String) -> Array:
	if target.k == "name" and _spawns.has(target.id) and not _spawns[target.id].made \
			and locals.get(target.id, "").begins_with("Spawn:"):
		err(target, "PGD0065", "`Visibility.%s` can't use `%s` before `add_child(%s)`. Call it in the new node's `spawned` handler with `self` as the first argument, before the first visibility projection." % [name, target.id, target.id])
		return ["", ""]
	return expr(target)


func _visibility_call(e: Dictionary, name: String) -> Array:
	lower.uses_visibility = true
	match name:
		"create_group":
			if e.args.size() != 1:
				return _bad_arity(e, "Visibility.create_group", 1)
			var a := expr(e.args[0])
			if a[0] == "":
				return ["", ""]
			return ["Visibility.CreateGroup(%s)" % a[0], "VisibilityGroup"]
		"update_group", "set_group_audience":
			if e.args.size() != 2:
				return _bad_arity(e, "Visibility.update_group", 2)
			var g := expr(e.args[0])
			var a := expr(e.args[1])
			if g[0] == "" or a[0] == "":
				return ["", ""]
			return ["Visibility.Set(%s, %s)" % [g[0], a[0]], "void"]
		"destroy_group":
			if e.args.size() != 1:
				return _bad_arity(e, "Visibility.destroy_group", 1)
			var g := expr(e.args[0])
			if g[0] == "":
				return ["", ""]
			return ["Visibility.DestroyGroup(%s)" % g[0], "void"]
		"set_group":
			if e.args.size() != 2:
				return _bad_arity(e, "Visibility.set_group", 2)
			var target_e := expr(e.args[0])
			var g := expr(e.args[1])
			if target_e[0] == "" or g[0] == "":
				return ["", ""]
			return _set_visibility_group(target_e[0], g[0])
		"set_component":
			if e.args.size() != 3:
				return _bad_arity(e, "Visibility.set_component", 3)
			var target_e := _component_visibility_target(e.args[0], name)
			if e.args[1].k != "name" or not lower._classes.has(e.args[1].id):
				err(e.args[1], "PGD0022", "The second argument must be a simulated class, e.g. `Visibility.set_component(self, SecretVault, Audience.only(owner_id))`.")
				return ["", ""]
			var cls: String = e.args[1].id
			var val := expr(e.args[2])
			if target_e[0] == "" or val[0] == "":
				return ["", ""]
			if val[1] != "Audience" and val[1] != "VisibilityGroup":
				err(e.args[2], "PGD0022", "The third argument of `Visibility.set_component` must be an `Audience` or `VisibilityGroup`, not `%s`." % val[1])
				return ["", ""]
			needs.world = 2
			var suffix := "Aud" if val[1] == "Audience" else "Grp"
			var hname := "VisSetComp_%s_%s" % [PurrLower._in_name(cls), suffix]
			lower._class_helpers[hname] = "void %s(mut World world, Entity e, %s val)\n{\n    Expected(e);\n    if (world.Has<Visibility>(e))\n    {\n        world.Edit<Visibility>(e, v) { v.Set<%s>(val); }\n    }\n    else\n    {\n        mut Visibility v = default;\n        v.Set<%s>(val);\n        e.PatchVisibility<%s>(v);\n    }\n}" % [hname, val[1], cls, cls, cls]
			return ["%s(world, %s, %s)" % [hname, target_e[0], val[0]], "void"]
		"reset_component":
			if e.args.size() != 2:
				return _bad_arity(e, "Visibility.reset_component", 2)
			var target_e := _component_visibility_target(e.args[0], name)
			if e.args[1].k != "name" or not lower._classes.has(e.args[1].id):
				err(e.args[1], "PGD0022", "The second argument must be a simulated class, e.g. `Visibility.reset_component(self, SecretVault)`.")
				return ["", ""]
			var cls: String = e.args[1].id
			if target_e[0] == "":
				return ["", ""]
			needs.world = 2
			var hname := "VisResetComp_%s" % PurrLower._in_name(cls)
			lower._class_helpers[hname] = "void %s(mut World world, Entity e)\n{\n    Expected(e);\n    if (world.Has<Visibility>(e))\n    {\n        world.Edit<Visibility>(e, v) { v.Reset<%s>(); }\n    }\n    else\n    {\n        e.PatchVisibility<%s>(Visibility);\n    }\n}" % [hname, cls, cls]
			return ["%s(world, %s)" % [hname, target_e[0]], "void"]
	err(e, "PGD0022", "`Visibility` has no method `%s`. Use `create_group`, `update_group`, `destroy_group`, `set_group`, `set_component` or `reset_component`." % name)
	return ["", ""]


func _behavior_tree_call(e: Dictionary, bt_key: String, name: String) -> Array:
	var bti: Dictionary = lower._behavior_trees[bt_key]
	if bti.bad:   # said where it's declared
		return ["", ""]
	if not name in ["run", "reset"]:
		err(e, "PGD0101", "`BehaviorTree` has no method `%s` here. Use `run(self)` or `reset(self)`." % name)
		return ["", ""]
	var args: Array = e.get("args", [])
	if name == "reset" and args.size() == 1 and not (args[0].k == "name" and args[0].id == "self"):
		return _reset_other(bti, args[0])
	var place := _form_place(e, bti, name, "behavior tree", "A tree runs for the node whose function calls it")
	if place == "":
		return ["", ""]
	if name == "reset":
		return [place + ".Reset()", "void"]
	return [_form_run(bti), "Enum:BehaviorTree.Status"]


# `tree.reset(other)`: that node's place in the tree, through the World
func _reset_other(bti: Dictionary, node: Dictionary) -> Array:
	var o := expr(node)
	if o[0] == "":
		return ["", ""]
	var cls: String = o[1].substr(7) if o[1].begins_with("Entity:") else ""
	if cls != bti.cls and not lower._classes.get(cls, {}).get("chain", []).has(bti.cls):
		err(node, "PGD0101", "`%s.reset` takes a %s: the node to start over from the tree's root." % [bti.field, bti.cls])
		return ["", ""]
	needs.world = 2
	return [_edited(bti.cls, o[0], "edited.%s.Reset();" % bti.place, []), "void"]


# Where this node keeps its place in a tree: a field of the component of the script that declares it, so it
# takes `self`. "" after saying what's wrong with the call.
func _form_place(e: Dictionary, form: Dictionary, name: String, what: String, another: String) -> String:
	# The function's own script, which is an ancestor's for a function copied as a child's (purr_lower.gd, _overrides)
	var writer: String = fclass if fclass != "" else info.get("name", "")
	if info.is_empty() or writer != form.cls:
		err(e, "PGD0101", "`%s` is %s's %s: call `%s.%s(self)` in %s's own functions, which run for the scripts under it too." % [form.field, form.cls, what, form.field, name, form.cls])
		return ""
	var args: Array = e.get("args", [])
	if args.size() != 1 or args[0].k != "name" or args[0].id != "self":
		err(e, "PGD0101", "Pass `self`: `%s.%s(self)`. %s." % [form.field, name, another])
		return ""
	# In a copy for a script under the form's, its place is in the form's script's component, a parent's here
	if info.name == form.cls:
		needs.comp = 2
		return "%s.%s" % [comp, form.place]
	needs.parents[form.cls] = 2
	return "%s.%s" % [PurrLower._comp_name(form.cls), form.place]


# A call of its Run, as it runs for this script. It calls each step, as the code would (_plan_copies)
func _form_run(form: Dictionary) -> String:
	for step: String in form.leaves:
		called[step] = true
	return "" if planning else lower.behavior_tree_run(form, info.name) + "()"


# ---------------------------------------------------------------------------
# PurrAnimator (packages/animator)

static func _anim_hash_text(h: int) -> String:
	return PurrLower._whole(h)


func _mark_animator(sys_pid: String, write: bool) -> void:
	lower.uses_animator = true
	var mode := 2 if write else 1
	if sys_pid != "" and sys_params.has(sys_pid):
		sys_params[sys_pid].mode = maxi(sys_params[sys_pid].mode, mode)
	else:
		needs.animator = maxi(needs.animator, mode)


# The name an argument is of: a literal, or `string_to_hash`'s of one, also kept in a const; "" for one worked out as the
# game runs
func _anim_name(arg: Dictionary) -> String:
	if arg.k == "str":
		return arg.text
	if arg.k == "call" and arg.callee.k == "attr" and arg.callee.name == "string_to_hash" and arg.args.size() == 1:
		return _anim_name(arg.args[0])
	if arg.k == "name" and not locals.has(arg.id):
		var owner_cls := lower.declaring(info.get("name", ""), "consts", arg.id)
		if owner_cls != "":
			return _anim_name(lower._classes[owner_cls].consts[arg.id].value)
	return ""


# Has purr check a name against the controllers of the nodes this class is on. A system's is of any
func _anim_uses(at: Dictionary, sys_pid: String, use_kind: String, arg: Dictionary, type := "", layer := -1) -> void:
	var used := _anim_name(arg)
	if used == "":
		return
	var use := {"class": info.get("name", "") if sys_pid == "" and not lower._systems.has(info.get("name", "")) else "", "kind": use_kind, "name": used,
		"type": type, "layer": layer, "at": "%s:%d:%d" % [lower._file.trim_prefix("res://"), at.get("line", 0), at.get("col", 1)]}
	if not planning and not lower.animator_uses.has(use):
		lower.animator_uses.append(use)


func _anim_param_expr(a: String, arg_node: Dictionary, sys_pid := "", type := "") -> String:
	_anim_uses(arg_node, sys_pid, "parameter", arg_node, type)
	if arg_node.k == "str":
		return "Animator.ParameterOfHash(%s.controller, %s)" % [a, _anim_hash_text(PurrLower.animator_hash(arg_node.text))]
	var v := expr(arg_node)
	if v[0] == "":
		return ""
	if v[1] == "int":
		return "Animator.ParameterOfHash(%s.controller, %s)" % [a, v[0]]
	return "Animator.ParameterIndex(%s.controller, %s)" % [a, v[0]]


func _anim_state_expr(a: String, arg_node: Dictionary, layer_code: String) -> String:
	if arg_node.k == "str":
		return "Animator.StateOfHash(%s.controller, %s, %s)" % [a, _anim_hash_text(PurrLower.animator_hash(arg_node.text)), layer_code]
	var v := expr(arg_node)
	if v[0] == "":
		return ""
	if v[1] == "int":
		return "Animator.StateOfHash(%s.controller, %s, %s)" % [a, v[0], layer_code]
	return "Animator.StateIndex(%s.controller, %s, %s)" % [a, v[0], layer_code]


func _animator_attr(e: Dictionary, a: String, name: String, target: bool) -> Array:
	var sys_pid := a if sys_params.has(a) and sys_params[a].kind == "animator" else ""
	match name:
		"speed":
			_mark_animator(sys_pid, target)
			return ["%s.speed" % a, "float"]
		"apply_root_motion":
			_mark_animator(sys_pid, target)
			return ["%s.applyRootMotion" % a, "bool"]
		"layer_count":
			if target:
				err(e, "PGD0022", "`PurrAnimator.layer_count` is read-only.")
				return ["", ""]
			_mark_animator(sys_pid, false)
			return ["%s.controller.layers.count" % a, "int"]
		"parameter_count":
			if target:
				err(e, "PGD0022", "`PurrAnimator.parameter_count` is read-only.")
				return ["", ""]
			_mark_animator(sys_pid, false)
			return ["%s.controller.parameters.count" % a, "int"]
		"is_initialized":
			if target:
				err(e, "PGD0022", "`PurrAnimator.is_initialized` is read-only.")
				return ["", ""]
			_mark_animator(sys_pid, false)
			return ["true", "bool"]
	err(e, "PGD0022", "`PurrAnimator` has no simulated property `%s`." % name)
	return ["", ""]


func _animator_state_attr(e: Dictionary, s: String, name: String, target: bool) -> Array:
	if target:
		err(e, "PGD0022", "`PurrAnimatorStateInfo.%s` is read-only." % name)
		return ["", ""]
	lower.uses_animator = true
	var fmap := {
		"full_path_hash": ["fullPathHash", "int"],
		"short_name_hash": ["shortNameHash", "int"],
		"normalized_time": ["normalizedTime", "float"],
		"length": ["length", "float"],
		"speed": ["speed", "float"],
		"speed_multiplier": ["speedMultiplier", "float"],
		"tag_hash": ["tagHash", "int"],
		"loop": ["loop", "bool"],
	}
	if fmap.has(name):
		return ["%s.%s" % [s, fmap[name][0]], fmap[name][1]]
	err(e, "PGD0022", "`PurrAnimatorStateInfo` has no property `%s`." % name)
	return ["", ""]


func _animator_transition_attr(e: Dictionary, tr: String, name: String, target: bool) -> Array:
	if target:
		err(e, "PGD0022", "`PurrAnimatorTransitionInfo.%s` is read-only." % name)
		return ["", ""]
	lower.uses_animator = true
	match name:
		"user_name_hash": return ["%s.nameHash" % tr, "int"]
		"normalized_time": return ["%s.normalizedTime" % tr, "float"]
		"duration": return ["%s.duration" % tr, "float"]
		"any_state": return ["%s.anyState" % tr, "bool"]
	err(e, "PGD0022", "`PurrAnimatorTransitionInfo` has no property `%s`." % name)
	return ["", ""]


func _animator_state_method(e: Dictionary, s: String, name: String) -> Array:
	lower.uses_animator = true
	if name in ["is_name", "is_tag"]:
		if e.args.size() != 1 or e.args[0].k != "str":
			err(e, "PGD0022", "`%s` needs a string literal: `state.%s(\"Jab\")`." % [name, name])
			return ["", ""]
		var h := _anim_hash_text(PurrLower.animator_hash(e.args[0].text))
		if name == "is_name":
			_anim_uses(e.args[0], "" if not info.get("animators", {}).is_empty() else s, "state", e.args[0])
			return ["(%s.shortNameHash == %s || %s.fullPathHash == %s)" % [s, h, s, h], "bool"]
		return ["(%s.tagHash == %s)" % [s, h], "bool"]
	err(e, "PGD0022", "`PurrAnimatorStateInfo` has no method `%s`. Use `is_name` or `is_tag`." % name)
	return ["", ""]


func _animator_transition_method(e: Dictionary, tr: String, name: String) -> Array:
	lower.uses_animator = true
	if name == "is_user_name":
		if e.args.size() != 1 or e.args[0].k != "str":
			err(e, "PGD0022", "`is_user_name` needs a string literal: `tr.is_user_name(\"Dodge\")`.")
			return ["", ""]
		return ["(%s.nameHash == %s)" % [tr, _anim_hash_text(PurrLower.animator_hash(e.args[0].text))], "bool"]
	err(e, "PGD0022", "`PurrAnimatorTransitionInfo` has no method `%s`. Use `is_user_name`." % name)
	return ["", ""]


# The match's IK goals, by their name: [the package's setter, what the second argument is ("place" and "turn" in the
# world, "weight")]. The first is the bone at the end of the limb, by its name
const IK_GOALS := {"set_ik_position": ["SetIKPosition", "place"], "set_ik_position_weight": ["SetIKPositionWeight", "weight"],
	"set_ik_rotation": ["SetIKRotation", "turn"], "set_ik_rotation_weight": ["SetIKRotationWeight", "weight"],
	"set_ik_hint_position": ["SetIKHintPosition", "place"], "set_ik_hint_position_weight": ["SetIKHintPositionWeight", "weight"]}
const LOOKS := ["set_look_at_position", "set_look_at_weight", "set_look_at_head"]


func _animator_ik(e: Dictionary, a: String, name: String, sys_pid: String) -> Array:
	var n: int = e.args.size()
	if lower.flat or str(info.get("base", "")).ends_with("2D"):
		err(e, "PGD0022", "`PurrAnimator.%s` is for 3D. In 2D, turn the bone's own node in simulated code." % name)
		return ["", ""]
	if sys_pid != "" and name in ["set_ik_position", "set_ik_rotation", "set_ik_hint_position", "set_look_at_position"]:
		err(e, "PGD0022", "A `SimulatedSystem` can't call `PurrAnimator.%s`. Call it in the script of the node the PurrAnimator is under." % name)
		return ["", ""]
	_mark_animator(sys_pid, true)
	needs.time = true
	if name == "set_look_at_weight":
		if n < 1 or n > 5:
			err(e, "PGD0022", "`PurrAnimator.set_look_at_weight` takes `(weight[, body_weight[, head_weight[, eyes_weight[, clamp_weight]]]])`.")
			return ["", ""]
		var weights := PackedStringArray()
		for arg: Dictionary in e.args:
			var w := _ik_value(arg, name, "weight")
			if w == "":
				return ["", ""]
			weights.append(w)
		return ["Animator.SetLookAtWeight(%s, time, %s)" % [a, ", ".join(weights)], "void"]
	if name == "set_look_at_position":
		if n != 1: return _bad_arity(e, "PurrAnimator." + name, 1)
		var place := _ik_value(e.args[0], name, "place")
		return ["Animator.SetLookAtPosition(%s, time, %s)" % [a, place], "void"] if place != "" else ["", ""]
	if name == "set_look_at_head":
		if n != 1: return _bad_arity(e, "PurrAnimator." + name, 1)
		var head := _anim_bone_expr(a, e.args[0], sys_pid, name)
		return ["Animator.SetLookAtHead(%s, time, %s)" % [a, head], "void"] if head != "" else ["", ""]
	if n != 2: return _bad_arity(e, "PurrAnimator." + name, 2)
	var bone := _anim_bone_expr(a, e.args[0], sys_pid, name)
	var value := _ik_value(e.args[1], name, IK_GOALS[name][1])
	return ["Animator.%s(%s, time, %s, %s)" % [IK_GOALS[name][0], a, bone, value], "void"] if bone != "" and value != "" else ["", ""]


func _anim_bone_expr(a: String, arg_node: Dictionary, sys_pid: String, name: String) -> String:
	_anim_uses(arg_node, sys_pid, "bone", arg_node)
	var v := expr(arg_node)
	if v[0] == "":
		return ""
	if not v[1] in ["String", "StringName"]:
		err(arg_node, "PGD0021", "`%s` takes a bone's name, as the Skeleton3D has it. This is a %s." % [name, v[1]])
		return ""
	return "Animator.BoneIndex(%s.controller, %s)" % [a, v[0]]


# A goal's value: a weight, or a place or a turn in the world as this node has it on its own axes
func _ik_value(arg: Dictionary, name: String, kind: String) -> String:
	var wanted: String = {"weight": "float", "place": "Vector3", "turn": "Quaternion"}[kind]
	var v := expr(arg)
	if v[0] == "":
		return ""
	if v[1] != wanted and not (kind == "weight" and v[1] == "int"):
		err(arg, "PGD0021", "`%s` takes a %s here. This is a %s." % [name, wanted, v[1]])
		return ""
	if kind == "weight":
		return v[0] if v[1] == "float" else "float(%s)" % v[0]
	if kind == "place":
		return _frame_call({"args": [arg], "line": arg.line, "col": arg.col}, "to_local", {"k": "name", "id": "self", "line": arg.line, "col": arg.col}, "")[0]
	var own: String = _transform("quaternion", arg, false)[0]
	if body_class:
		return "(Math.Inverse(%s) * %s)" % [own, v[0]]
	return "(Math.Inverse(%s) * Godot.TurnUnder(%s, %s))" % [own, _parents(), v[0]]


func _animator_method(e: Dictionary, a: String, name: String, sys_pid: String) -> Array:
	var n: int = e.args.size()
	if IK_GOALS.has(name) or name in LOOKS:
		return _animator_ik(e, a, name, sys_pid)
	match name:
		"set_trigger":
			if n != 1: return _bad_arity(e, "PurrAnimator.set_trigger", 1)
			_mark_animator(sys_pid, true)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Trigger")
			return ["Animator.SetValue(%s, %s, 1.0)" % [a, p], "void"] if p != "" else ["", ""]
		"reset_trigger":
			if n != 1: return _bad_arity(e, "PurrAnimator.reset_trigger", 1)
			_mark_animator(sys_pid, true)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Trigger")
			return ["Animator.SetValue(%s, %s, 0.0)" % [a, p], "void"] if p != "" else ["", ""]
		"set_float":
			if n != 2 and n != 4:
				err(e, "PGD0022", "`PurrAnimator.set_float` takes `(param, value)` or `(param, value, damp_time, delta_time)`.")
				return ["", ""]
			_mark_animator(sys_pid, true)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Float")
			var v := expr(e.args[1])
			if p == "" or v[0] == "": return ["", ""]
			if n == 4:
				var damp := expr(e.args[2])
				var dt := expr(e.args[3])
				if damp[0] == "" or dt[0] == "": return ["", ""]
				return ["Animator.SetValue(%s, %s, %s, %s, %s)" % [a, p, v[0], damp[0], dt[0]], "void"]
			return ["Animator.SetValue(%s, %s, %s)" % [a, p, v[0]], "void"]
		"set_bool":
			if n != 2: return _bad_arity(e, "PurrAnimator.set_bool", 2)
			_mark_animator(sys_pid, true)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Bool")
			var v := expr(e.args[1])
			return ["Animator.SetValue(%s, %s, (%s) ? 1.0 : 0.0)" % [a, p, v[0]], "void"] if p != "" and v[0] != "" else ["", ""]
		"set_integer":
			if n != 2: return _bad_arity(e, "PurrAnimator.set_integer", 2)
			_mark_animator(sys_pid, true)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Int")
			var v := expr(e.args[1])
			return ["Animator.SetValue(%s, %s, float(%s))" % [a, p, v[0]], "void"] if p != "" and v[0] != "" else ["", ""]
		"get_float":
			if n != 1: return _bad_arity(e, "PurrAnimator.get_float", 1)
			_mark_animator(sys_pid, false)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Float")
			return ["Animator.Value(%s, %s)" % [a, p], "float"] if p != "" else ["", ""]
		"get_bool":
			if n != 1: return _bad_arity(e, "PurrAnimator.get_bool", 1)
			_mark_animator(sys_pid, false)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Bool")
			return ["(Animator.Value(%s, %s) != 0.0)" % [a, p], "bool"] if p != "" else ["", ""]
		"get_integer":
			if n != 1: return _bad_arity(e, "PurrAnimator.get_integer", 1)
			_mark_animator(sys_pid, false)
			var p := _anim_param_expr(a, e.args[0], sys_pid, "Int")
			return ["int(Animator.Value(%s, %s))" % [a, p], "int"] if p != "" else ["", ""]
		"get_current_state_info", "get_next_state_info":
			if n > 1: return _bad_arity(e, "PurrAnimator." + name, 1)
			_mark_animator(sys_pid, false)
			var layer: String = str(expr(e.args[0])[0]) if n == 1 else "0"
			return ["Animator.Info(%s, %s, %s)" % [a, layer, "true" if name == "get_next_state_info" else "false"], "PurrAnimatorStateInfo"]
		"get_transition_info":
			if n > 1: return _bad_arity(e, "PurrAnimator.get_transition_info", 1)
			_mark_animator(sys_pid, false)
			var layer: String = str(expr(e.args[0])[0]) if n == 1 else "0"
			return ["Animator.Transitioning(%s, %s)" % [a, layer], "PurrAnimatorTransitionInfo"]
		"is_in_transition":
			if n > 1: return _bad_arity(e, "PurrAnimator.is_in_transition", 1)
			_mark_animator(sys_pid, false)
			var layer: String = str(expr(e.args[0])[0]) if n == 1 else "0"
			return ["Animator.InTransition(%s, %s)" % [a, layer], "bool"]
		"get_layer_weight":
			if n != 1: return _bad_arity(e, "PurrAnimator.get_layer_weight", 1)
			_mark_animator(sys_pid, false)
			return ["Animator.LayerWeight(%s, %s)" % [a, expr(e.args[0])[0]], "float"]
		"set_layer_weight":
			if n != 2: return _bad_arity(e, "PurrAnimator.set_layer_weight", 2)
			_mark_animator(sys_pid, true)
			return ["Animator.SetLayerWeight(%s, %s, %s)" % [a, expr(e.args[0])[0], expr(e.args[1])[0]], "void"]
		"get_layer_index":
			if n != 1: return _bad_arity(e, "PurrAnimator.get_layer_index", 1)
			_mark_animator(sys_pid, false)
			_anim_uses(e.args[0], sys_pid, "layer", e.args[0])
			return ["Animator.LayerIndex(%s.controller, %s)" % [a, expr(e.args[0])[0]], "int"]
		"has_state":
			if n != 2: return _bad_arity(e, "PurrAnimator.has_state", 2)
			_mark_animator(sys_pid, false)
			var layer: String = str(expr(e.args[0])[0])
			var st := _anim_state_expr(a, e.args[1], layer)
			return ["(%s >= 0)" % st, "bool"] if st != "" else ["", ""]
		"play":
			if n < 1 or n > 3:
				err(e, "PGD0022", "`PurrAnimator.play` takes `(state[, layer[, normalized_time]])`.")
				return ["", ""]
			_mark_animator(sys_pid, true)
			var layer: String = str(expr(e.args[1])[0]) if n >= 2 else "-1"
			var nt: String = str(expr(e.args[2])[0]) if n >= 3 else "(0.0 / 0.0)"
			_anim_uses(e.args[0], sys_pid, "state", e.args[0], "", int(layer) if layer.is_valid_int() else -1)
			var st := _anim_state_expr(a, e.args[0], layer)
			return ["Animator.Play(%s, %s, %s, %s)" % [a, st, layer, nt], "void"] if st != "" else ["", ""]
		"cross_fade", "cross_fade_in_fixed_time":
			if n < 2 or n > 4:
				err(e, "PGD0022", "`PurrAnimator.%s` takes `(state, duration[, layer[, normalized_offset]])`." % name)
				return ["", ""]
			_mark_animator(sys_pid, true)
			var dur: String = str(expr(e.args[1])[0])
			var layer: String = str(expr(e.args[2])[0]) if n >= 3 else "-1"
			var off: String = str(expr(e.args[3])[0]) if n >= 4 else "(0.0 / 0.0)"
			_anim_uses(e.args[0], sys_pid, "state", e.args[0], "", int(layer) if layer.is_valid_int() else -1)
			var st := _anim_state_expr(a, e.args[0], layer)
			var fixed := "true" if name == "cross_fade_in_fixed_time" else "false"
			return ["Animator.CrossFade(%s, %s, %s, %s, %s, %s)" % [a, st, dur, fixed, layer, off], "void"] if st != "" else ["", ""]
		"rebind":
			if n != 0: return _bad_arity(e, "PurrAnimator.rebind", 0)
			_mark_animator(sys_pid, true)
			return ["Animator.Rebind(%s)" % a, "void"]
	err(e, "PGD0022", "`PurrAnimator` has no simulated method `%s`." % name)
	return ["", ""]


# ---------------------------------------------------------------------------
# The player's camera and screen, as Unity's `Camera.main` in simulated code is
#
#     var mouse := get_viewport().get_mouse_position()                 (nothing: a name for what it's given)
#     var cam := get_viewport().get_camera_3d()                        (nothing)
#     var from := cam.project_ray_origin(mouse)                        float3 from = playerInput.screen0;
#     aim = cam.project_ray_normal(mouse)                              node.aim = playerInput.screen1;
#
# The largest expression made of nothing but the viewport, its camera, the pointer, the screen's size, numbers written
# there and Godot's vector math is a field of the player's input: the runner works it out on the owner's machine each
# frame (PurrLower.screen_sampler) and every machine reads what that machine sent.

const _SCREEN_RAYS := {"project_ray_origin": [1, "Vector3"], "project_ray_normal": [1, "Vector3"],
	"project_local_ray_normal": [1, "Vector3"], "project_position": [2, "Vector3"], "unproject_position": [1, "Vector2"],
	"is_position_behind": [1, "bool"]}
const _SCREEN_CAMERA3D := {"fov": "float", "near": "float", "far": "float", "size": "float", "h_offset": "float", "v_offset": "float"}
const _SCREEN_CAMERA2D_CALLS := {"get_screen_center_position": "Vector2", "get_target_position": "Vector2"}
const _SCREEN_CAMERA2D := {"zoom": "Vector2", "offset": "Vector2"}
# A vector's methods whose answer is the vector's type, and those that answer a float
const _SCREEN_SAME := ["normalized", "abs", "floor", "ceil", "round", "sign", "direction_to", "lerp", "limit_length", "rotated", "snapped", "clamp"]
const _SCREEN_FLOAT := ["length", "length_squared", "dot", "distance_to", "distance_squared_to", "angle", "angle_to", "aspect"]
# Godot's global functions of numbers: "" answers its first argument's type
const _SCREEN_FUNCS := {"abs": "", "absf": "float", "absi": "int", "clamp": "", "clampf": "float", "clampi": "int",
	"min": "", "minf": "float", "mini": "int", "max": "", "maxf": "float", "maxi": "int", "floor": "", "floorf": "float",
	"ceil": "", "ceilf": "float", "round": "", "roundf": "float", "sqrt": "float", "sin": "float", "cos": "float",
	"tan": "float", "atan2": "float", "deg_to_rad": "float", "rad_to_deg": "float", "lerp": "", "lerpf": "float",
	"float": "float", "int": "int"}
const _SCREEN_ARITH := ["+", "-", "*", "/", "%"]
const _SCREEN_TEST := ["<", ">", "<=", ">=", "==", "!="]
const _SCREEN_LOGIC := ["and", "or", "&&", "||"]


# What `e` is, where it's made of nothing but the camera, the viewport, the pointer, the screen and numbers: {leaf (it
# reads one of them), camera, pointer, sized (the screen's size), object ("viewport", "camera_3d", "camera_2d", "rect":
# no value), type (GDScript's)}; {} for anything else
func _screenish(e: Dictionary) -> Dictionary:
	match e.k:
		"num":
			return {"type": "float" if e.is_float else "int"}
		"bool":
			return {"type": "bool"}
		"paren":
			return _screenish(e.e)
		"unary":
			var w := _screenish(e.e)
			if w.is_empty() or w.get("object", "") != "":
				return {}
			var u := w.duplicate()
			if e.op in ["not", "!"]:
				u.type = "bool"
			return u
		"binary":
			var l := _screenish(e.l)
			if l.is_empty() or l.get("object", "") != "":
				return {}
			var r := _screenish(e.r)
			if r.is_empty() or r.get("object", "") != "":
				return {}
			var j := _screen_join(l, r)
			if e.op in _SCREEN_TEST or e.op in _SCREEN_LOGIC:
				j.type = "bool"
			elif e.op in _SCREEN_ARITH:
				if l.type.begins_with("Vector"):
					j.type = l.type
				elif r.type.begins_with("Vector"):
					j.type = r.type
				else:
					j.type = "int" if l.type == "int" and r.type == "int" else "float"
			else:
				return {}
			return j
		"name":
			if screen_locals.has(e.id):
				return _screenish(screen_locals[e.id])
			if e.id in ["PI", "TAU"] and not locals.has(e.id):
				return {"type": "float"}
			return {}
		"call":
			return _screenish_call(e)
		"attr":
			var o := _screenish(e.obj)
			if o.is_empty():
				return {}
			match o.get("object", ""):
				"rect":
					return _screen_leaf(o, {"sized": true, "type": "Vector2"}) if e.name == "size" else {}
				"camera_3d":
					return _screen_leaf(o, {"camera": true, "type": _SCREEN_CAMERA3D[e.name]}) if _SCREEN_CAMERA3D.has(e.name) else {}
				"camera_2d":
					return _screen_leaf(o, {"camera": true, "type": _SCREEN_CAMERA2D[e.name]}) if _SCREEN_CAMERA2D.has(e.name) else {}
				"":
					if o.type.begins_with("Vector") and (e.name in ["x", "y"] or (e.name == "z" and o.type == "Vector3")):
						var a := o.duplicate()
						a.type = "float"
						return a
	return {}


func _screenish_call(e: Dictionary) -> Dictionary:
	var args := []
	for a in e.args:
		var w := _screenish(a)
		if w.is_empty() or w.get("object", "") != "":
			return {}
		args.append(w)
	var joined := {}
	for w in args:
		joined = _screen_join(joined, w) if not joined.is_empty() else w.duplicate()
	if e.callee.k == "name":
		var id: String = e.callee.id
		if locals.has(id):
			return {}
		match id:
			"get_viewport":
				return {"leaf": true, "object": "viewport"} if args.is_empty() else {}
			"get_viewport_rect":
				return {"leaf": true, "sized": true, "object": "rect"} if args.is_empty() else {}
			"get_global_mouse_position":
				return {"leaf": true, "camera": true, "pointer": true, "type": "Vector2"} if args.is_empty() else {}
			"Vector2", "Vector3":
				if args.size() != (2 if id == "Vector2" else 3):
					return {}
				var v := joined.duplicate()
				v.type = id
				return v
		if _SCREEN_FUNCS.has(id) and not args.is_empty():
			var f := joined.duplicate()
			f.type = _SCREEN_FUNCS[id] if _SCREEN_FUNCS[id] != "" else args[0].type
			return f
		return {}
	if e.callee.k != "attr":
		return {}
	var o := _screenish(e.callee.obj)
	if o.is_empty():
		return {}
	var name: String = e.callee.name
	var given := _screen_join(o, joined) if not joined.is_empty() else o.duplicate()
	given.erase("object")
	match o.get("object", ""):
		"viewport":
			if not args.is_empty():
				return {}
			match name:
				"get_camera_3d":
					return {"leaf": true, "camera": true, "object": "camera_3d"}
				"get_camera_2d":
					return {"leaf": true, "camera": true, "object": "camera_2d"}
				"get_mouse_position":
					return {"leaf": true, "pointer": true, "type": "Vector2"}
				"get_visible_rect":
					return {"leaf": true, "sized": true, "object": "rect"}
			return {}
		"camera_3d":
			if not _SCREEN_RAYS.has(name) or args.size() != _SCREEN_RAYS[name][0]:
				return {}
			given.type = _SCREEN_RAYS[name][1]
			given.camera = true
			return given
		"camera_2d":
			if not _SCREEN_CAMERA2D_CALLS.has(name) or not args.is_empty():
				return {}
			given.type = _SCREEN_CAMERA2D_CALLS[name]
			given.camera = true
			return given
		"":
			if not o.type.begins_with("Vector"):
				return {}
			if name in _SCREEN_SAME:
				given.type = o.type
				return given
			if name in _SCREEN_FLOAT or (name == "cross" and o.type == "Vector2"):
				given.type = "float"
				return given
			if name == "cross" and o.type == "Vector3":
				given.type = "Vector3"
				return given
	return {}


static func _screen_join(a: Dictionary, b: Dictionary) -> Dictionary:
	var j := {"type": a.get("type", "")}
	for k in ["leaf", "camera", "pointer", "sized"]:
		if a.get(k, false) or b.get(k, false):
			j[k] = true
	return j


static func _screen_leaf(o: Dictionary, more: Dictionary) -> Dictionary:
	var j := _screen_join(o, more)
	j.leaf = true
	j.type = more.type
	return j


# The runner's GDScript of a screen expression: the viewport `viewport`, its cameras `camera_3d` and `camera_2d`, the
# pointer as the runner read it `mouse`, each local named for what it was given
func _screen_gd(e: Dictionary) -> String:
	match e.k:
		"num":
			return e.text
		"bool":
			return "true" if e.value else "false"
		"paren":
			return "(%s)" % _screen_gd(e.e)
		"unary":
			return "(%s%s)" % ["not " if e.op in ["not", "!"] else e.op, _screen_gd(e.e)]
		"binary":
			var op: String = {"&&": "and", "||": "or"}.get(e.op, e.op)
			return "(%s %s %s)" % [_screen_gd(e.l), op, _screen_gd(e.r)]
		"name":
			if screen_locals.has(e.id):   # what it was given, whole where it's one, so the same question is one field
				var given: Dictionary = screen_locals[e.id]
				var text := _screen_gd(given)
				return text if given.k in ["call", "attr", "name", "paren", "num", "bool"] else "(%s)" % text
			return e.id
		"attr":
			return "%s.%s" % [_screen_gd(e.obj), e.name]
		"call":
			var args := PackedStringArray()
			for a in e.args:
				args.append(_screen_gd(a))
			if e.callee.k == "name":
				match e.callee.id:
					"get_viewport":
						return "viewport"
					"get_viewport_rect":
						return "viewport.get_visible_rect()"
					"get_global_mouse_position":
						return "(viewport.get_canvas_transform().affine_inverse() * mouse)"
				return "%s(%s)" % [e.callee.id, ", ".join(args)]
			var o := _screenish(e.callee.obj)
			if o.get("object", "") == "viewport":
				match e.callee.name:
					"get_camera_3d":
						return "camera_3d"
					"get_camera_2d":
						return "camera_2d"
					"get_mouse_position":
						return "mouse"
			return "%s.%s(%s)" % [_screen_gd(e.callee.obj), e.callee.name, ", ".join(args)]
	return ""


# An expression as the script wrote it, for a comment and a message
func _gd_src(e: Dictionary) -> String:
	match e.k:
		"num":
			return e.text
		"bool":
			return "true" if e.value else "false"
		"str":
			return "\"%s\"" % e.text
		"name":
			return e.get("said", e.id)
		"paren":
			return "(%s)" % _gd_src(e.e)
		"unary":
			return "%s%s" % ["not " if e.op == "not" else e.op, _gd_src(e.e)]
		"binary":
			return "%s %s %s" % [_gd_src(e.l), e.op, _gd_src(e.r)]
		"attr":
			return "%s.%s" % [_gd_src(e.obj), e.name]
		"index":
			return "%s[%s]" % [_gd_src(e.obj), _gd_src(e.index)]
		"call":
			var args := PackedStringArray()
			for a in e.args:
				args.append(_gd_src(a))
			return "%s(%s)" % [_gd_src(e.callee), ", ".join(args)]
	return "it"


# `e` as a field of the player's input where it's a screen expression: [its Purr, its type]; ["", ""] where it can't
# be asked here (said); [] where it isn't one
func _screen_root(e: Dictionary) -> Array:
	var w := _screenish(e)
	if w.is_empty() or not w.get("leaf", false):
		return _screen_misused(e)
	if w.get("object", "") != "":
		var what: String = {"viewport": "the viewport", "camera_3d": "the camera", "camera_2d": "the camera", "rect": "the viewport's rectangle"}[w.object]
		err(e, "PGD0111", "`%s` is %s of this player's machine, which the match can't hold. Ask it for a value where you use it: `get_viewport().get_camera_3d().project_ray_origin(get_viewport().get_mouse_position())`, or `get_viewport().get_visible_rect().size`." % [_gd_src(e), what])
		return ["", ""]
	if kind == "command":
		err(e, "PGD0111", "`%s` asks this machine's camera or screen, and a command runs for what a player sent. Ask it where you send the command and send the answer: `Simulated.send_command(node.aim_at, [cam.project_position(mouse, 10.0)])`." % _gd_src(e))
		return ["", ""]
	if _waits:
		err(e, "PGD0111", "`%s` asks the player's camera, which is a tick's, and `%s` waits (`await`). Ask it in the node's tick and keep what you need in a field." % [_gd_src(e), fname])
		return ["", ""]
	needs.screen = true
	if not firsts.has("screen"):
		firsts["screen"] = {"line": e.line, "col": e.col}
	var sent := _camera_sent(e)
	if sent != "":   # the camera every input carries already: not sent twice
		lower.camera_read = true
		return [sent % "playerInput.purrCamera", "float"]
	if not _emitting():
		return ["playerInput.screen0", w.type]
	var name := lower.screen_field(_screen_gd(e), w.type, _gd_src(e), lower._file, e.line)
	return ["playerInput." + name, w.type]


# The camera's own numbers that every input carries (PurrCameraNow, written by the runner), as
# the read of them in the input (a format for the input): `cam.near`, `cam.far`, `cam.fov`, `cam.size`, a local given
# one. "" for anything else. The input's are a camera kept by its height, Godot's default: `fov` vertical, and `size`
# the whole height where the input sends half of it
const _CAMERA_SENT := {"near": "PurrCameraNear(%s)", "far": "PurrCameraFar(%s)", "fov": "PurrCameraFieldOfView(%s)",
	"size": "(PurrCameraSize(%s) * 2.0)"}


func _camera_sent(e: Dictionary) -> String:
	if e.k == "paren":
		return _camera_sent(e.e)
	if e.k == "name" and screen_locals.has(e.id):
		return _camera_sent(screen_locals[e.id])
	if e.k == "attr" and _CAMERA_SENT.has(e.name) and _screenish(e.obj).get("object", "") == "camera_3d":
		return _CAMERA_SENT[e.name]
	return ""


# `PlayerCamera.of(player)`: any player's camera, as their input in this tick says, read in the world
# (PurrPlayerCamera.Of). In the tick, a handler or a command, which have the world; a helper is handed the camera
func _player_camera_call(e: Dictionary, name: String) -> Array:
	if name != "of":
		err(e, "PGD0022", "`PlayerCamera` has one function, `of`: `PlayerCamera.of(player)`.")
		return ["", ""]
	if e.args.size() != 1:
		return _bad_arity(e, "PlayerCamera.of", 1)
	var p := expr(e.args[0])
	if p[0] == "":
		return ["", ""]
	if p[1] != "int" and p[1] != "PlayerID":
		err(e.args[0], "PGD0022", "`PlayerCamera.of` takes a player, an `int` such as `owner_id` or a signal's `player`, not `%s`." % p[1])
		return ["", ""]
	if _waits:
		err(e, "PGD0111", "`PlayerCamera.of` reads the players' inputs, which are a tick's, and `%s` waits (`await`). Read it in the node's tick and keep what you need in a field." % fname)
		return ["", ""]
	if kind == "helper" and not info.get("bound_sim", {}).has(fname):
		err(e, "PGD0111", "`PlayerCamera.of` reads the players' inputs in the match, and `%s` is a helper. Read it in the tick or the handler that calls `%s`, and hand the camera on: `func %s(cam: PlayerCamera)`." % [fname, fname, fname])
		return ["", ""]
	return ["PurrPlayerCamera.Of(%s)" % _as_player_id(p), "PlayerCamera"]


const _PLAYER_CAMERA := {"position": ["position", "Vector3"], "rotation": ["rotation", "Quaternion"],
	"fov": ["fieldOfView", "float"], "aspect": ["aspect", "float"], "near": ["nearClipPlane", "float"],
	"far": ["farClipPlane", "float"], "orthographic": ["orthographic", "bool"], "size": ["orthographicSize", "float"]}


func _player_camera_attr(e: Dictionary, cam: String, name: String, target: bool) -> Array:
	if not _PLAYER_CAMERA.has(name):
		err(e, "PGD0022", "`PlayerCamera` has no `%s`. It has `position`, `rotation`, `fov`, `aspect`, `near`, `far`, `orthographic` and `size`." % name)
		return ["", ""]
	if target:
		err(e, "PGD0022", "`PlayerCamera.%s` is what the player's input says, so it can't be set. Keep what you work out of it in a variable." % name)
		return ["", ""]
	# The input's camera by Unity's convention, read with Godot's meanings: a camera that looks
	# along its -z, and `size` the whole height
	if name == "rotation":
		return ["PurrCameraLookingBack(%s.rotation)" % cam, "Quaternion"]
	if name == "size":
		return ["(%s.orthographicSize * 2.0)" % cam, "float"]
	return ["%s.%s" % [cam, _PLAYER_CAMERA[name][0]], _PLAYER_CAMERA[name][1]]


# `TrackedTransform.new(at, turned)`: a value in the match, where the script's own is an object
func _tracked_new(e: Dictionary) -> Array:
	if e.args.size() > 2:
		return _bad_arity(e, "TrackedTransform.new", 2)
	var parts := PackedStringArray()
	for i in e.args.size():
		var v := expr(e.args[i])
		if v[0] == "":
			return ["", ""]
		if v[1] != ["Vector3", "Quaternion"][i]:
			err(e.args[i], "PGD0022", "`TrackedTransform.new` takes a Vector3 and a Quaternion, not `%s`." % v[1])
			return ["", ""]
		parts.append("%s = %s" % [["position", "rotation"][i], v[0]])
	return ["TrackedTransform { %s }" % ", ".join(parts) if not parts.is_empty() else "TrackedTransform { }", "TrackedTransform"]


# (Read alone: a script's own is an object, which each variable that holds it would see changed, and the match's a value)
func _tracked_attr(e: Dictionary, of: String, name: String, target: bool) -> Array:
	if name != "position" and name != "rotation":
		err(e, "PGD0022", "`TrackedTransform` has no `%s`. It has `position` and `rotation`." % name)
		return ["", ""]
	if target:
		err(e, "PGD0022", "Simulated code only reads a TrackedTransform's `%s`. Make a new one instead: `TrackedTransform.new(at, turned)`." % name)
		return ["", ""]
	return ["%s.%s" % [of, name], "Vector3" if name == "position" else "Quaternion"]


# A use of the camera or the viewport that isn't a value of the screen's: said, ["", ""]; [] for code that isn't one
func _screen_misused(e: Dictionary) -> Array:
	var obj = null
	if e.k == "call" and e.callee.k == "attr":
		obj = e.callee.obj
	elif e.k == "attr":
		obj = e.obj
	if obj == null:
		return []
	var o := _screenish(obj)
	if o.get("object", "") == "":
		return []
	var name: String = e.callee.name if e.k == "call" else e.name
	if e.k == "call" and o.object == "camera_3d" and _SCREEN_RAYS.has(name):
		err(e, "PGD0111", "`%s` asks the camera of something the match holds, and the camera is worked out on the owner's machine before the tick, from the pointer and the screen alone. Ask it of the pointer (`get_viewport().get_mouse_position()`) and numbers, or work it out in a view (`_process`)." % _gd_src(e))
	else:
		err(e, "PGD0111", "`%s` is of Godot's own %s, which the match doesn't have. Read what you need from what the camera works out (`project_ray_origin`, `project_ray_normal`, `project_position`), the pointer (`get_viewport().get_mouse_position()`) or the screen's size (`get_viewport().get_visible_rect().size`)." % [_gd_src(e), "camera" if o.object.begins_with("camera") else "viewport"])
	return ["", ""]


# `var cam := get_viewport().get_camera_3d()`, `var mouse := get_viewport().get_mouse_position()`: no statement, a
# name for what it's given, read where it's used (as Unity's `Ray ray = ...;`). One given another value later is a
# local as any is, but a camera's
func _screen_local(s: Dictionary) -> bool:
	if s.value == null:
		return false
	var w := _screenish(s.value)
	if w.is_empty() or not w.get("leaf", false):
		return false
	if assigned.has(s.name):
		if w.get("object", "") == "":
			return false
		err(s, "PGD0111", "`%s` names this machine's camera or viewport, so it's given once: give it no other value, and ask the camera where you use it." % s.name)
		locals[s.name] = "Failed"
		return true
	because(ANOTHER_NAME)
	screen_locals[s.name] = s.value
	locals[s.name] = w.get("type", "Screen") if w.get("object", "") == "" else "Screen"
	return true


# `at = get_viewport().get_mouse_position()` into the match: a place on this player's screen, which another player's
# screen is another size of. As Unity's PixelKept: keep a place in the world or a fraction of the screen
func _pixel_kept(s: Dictionary) -> bool:
	var w := _screenish(s.value)
	if w.is_empty() or not w.get("pointer", false) or w.get("camera", false) or w.get("sized", false) or not str(w.get("type", "")).begins_with("Vector"):
		return false
	var t: Dictionary = s.target
	var field := ""
	if t.k == "name" and not locals.has(t.id):
		field = t.id
	elif t.k == "attr":
		field = t.name
	if field == "":
		return false
	err(s.value, "PGD0111", "`%s` is in pixels of this player's screen, so `%s` would mean nothing on other machines. Keep a place in the world (`cam.project_position(mouse, 10.0)`) or a fraction of the screen (`mouse / get_viewport().get_visible_rect().size`)." % [_gd_src(s.value), field])
	return true
