## `#@should_predict`: a function that says whether the machine of the player it is handed predicts its node, in place of what
## Project Settings > Cheetah > Prediction says of that node. In a node's script it takes the player alone, and its node is
## the one asked about; in a SimulatedSystem it is static, and takes what the nodes it speaks for have too:
##   #@should_predict
##   func _chases_me(player: int) -> bool:
##       return target == player
## The match asks it (Purr's `predict`), so it's simulated code that only reads: what it does beside that is said here, in
## the script's words, as is what it does in a function it calls. Other code of the match calls it as any function, so it is
## written as one, and as the filter that calls it. A class under its own has it too, and may write it again.
## `lower` is a PurrLower, not named, as a cycle of names leaks the scripts at exit.
@tool
class_name PurrLowerFilters
extends RefCounted

const CODE := "PGD0140"
const MARK := "#@should_predict"
const DELAY := 1   # of PurrLower.PREDICTIONS

var any := false           # whether the game has one: only then is what its functions do kept (note)
var asked: Array = []      # each as `note` has it, with what it calls: {name, cls, file, line, sites, does}
var names := {}            # what each is in Purr: the script's function, "Chaser._chases_me"
var _gives := {}           # ...and whose what it gives is (PurrLowerWhose)
var _noted := {}           # "<Class>.<function>" of each other function: what it does that none may (note)


## What the script `c` marks, of its class `info`: each as its class's, with those of the class it extends
func declare(lower: RefCounted, c: Dictionary, info: Dictionary) -> void:
	info.filters = lower._classes[info.parent].filters.duplicate() if info.get("parent", "") != "" else {}
	var own := {}
	for m: Dictionary in c.get("filters", []):
		info.filters[m.name] = {"cls": c.name, "line": m.line, "col": m.col}
		own[m.name] = m
	for name: String in info.filters:
		any = true
		lower._player_types["param:%s.%s.0" % [c.name, name]] = "PlayerID"
		for f: Dictionary in c.funcs:
			if f.name == name:
				_fits(lower, c, info, f, own.get(name, {"line": f.line, "col": 1}))


func _fits(lower: RefCounted, c: Dictionary, info: Dictionary, f: Dictionary, at: Dictionary) -> void:
	var of: Dictionary = info.filters[f.name]
	var runs: bool = info.bound_sim.has(f.name) or info.bound_local.has(f.name) or info.cmd_names.has(f.name) or info.view_calls.has(f.name) \
		or lower._is_inherited_bound(info, f.name)
	if f.get("rpc", false):
		pass   # said of every one
	elif runs:
		lower._error(at.line, at.col, CODE, "`%s` has `%s`%s, and something else runs it%s. Give each a function of its own." % [f.name, MARK,
			" in %s" % of.cls if of.cls != c.name else "", " in a class that %s extends" % c.name if lower._is_inherited_bound(info, f.name) else ""])
	elif f.get("static", false):
		lower._error(f.line, 1, CODE, "`%s` is static, so no node is asked about. Remove `static`, or move it to a script that extends SimulatedSystem." % f.name)
	elif f.params.is_empty():
		lower._error(f.line, 1, CODE, "`%s` must take the player whose machine asks. Write `func %s(player: int) -> bool:`." % [f.name, f.name])
	elif f.params.size() > 1:
		var more: Dictionary = f.params[1]
		lower._error(more.line, more.col, CODE, "`%s` takes the player alone. %s" % [f.name, "It's asked about one player: remove `%s`." % more.name if more.type in ["", "int"]
			else "It isn't run every tick: remove `%s`." % more.name if more.type == "float"
			else "Find other nodes with `Simulated.find_all(%s)`, or write a static one in a SimulatedSystem." % (more.type if lower._classes.has(more.type) else "Class")])
	elif not f.params[0].type in ["", "int", "PlayerID"]:
		lower._error(f.params[0].line, f.params[0].col, CODE, "`%s` is asked about a player, which is an `int`. Write `func %s(player: int) -> bool:`." % [f.name, f.name])
	else:
		_answers(lower, f, at)


# ...and what one of either kind gives
func _answers(lower: RefCounted, f: Dictionary, at: Dictionary) -> void:
	if not f.ret in ["", "bool"]:
		lower._error(f.line, 1, CODE, "`%s` must say yes or no, and it gives `%s`. Write `-> bool`." % [f.name, f.ret])
	elif lower._ctx_script._stmts_have_await(f.body):
		lower._error(f.line, 1, CODE, "`%s` waits (`await`), and it's asked in the middle of a tick. Remove the `await`." % f.name)
		f.body = []
	elif _bare(lower, f.body) > 0:
		lower._error(_bare(lower, f.body), 1, CODE, "`%s` must say yes or no here. Write `return false`." % f.name)
	elif not _returns(f.body):
		lower._error(f.line, 1, CODE, "`%s` can end without an answer. Give it a last line, `return false`." % f.name)
	elif lower.prediction == DELAY:
		lower._error(at.line, at.col, CODE, "Nothing asks `%s`: Project Settings > Cheetah > Prediction is Delay, which predicts nothing. Choose Rollback there, or remove `%s`." % [f.name, MARK])
	f.ret = "bool"


# The line of a `return` in `stmts` that gives nothing, 0 for none
static func _bare(lower: RefCounted, stmts: Array) -> int:
	for pair: Array in lower._ctx_script._all_stmts(stmts):
		if pair[0].k == "return" and pair[0].value == null:
			return pair[0].line
	return 0


# Whether every way through `stmts` ends in a `return`
static func _returns(stmts: Array) -> bool:
	for s: Dictionary in stmts:
		match s.k:
			"return", "abstract":
				return true
			"if":
				if s.else_body != null and _returns(s.else_body) and s.branches.all(func(b: Array) -> bool: return _returns(b[1])):
					return true
			"match":
				if s.branches.all(func(b: Dictionary) -> bool: return _returns(b.body)) and s.branches.any(_takes_all):
					return true
			"while":
				if s.cond.k == "bool" and s.cond.value and not _breaks(s.body):
					return true
	return false


static func _takes_all(b: Dictionary) -> bool:
	return b.get("guard") == null and b.patterns.any(func(p: Dictionary) -> bool: return p.k == "bind" or p.k == "name" and p.id == "_")


static func _breaks(stmts: Array) -> bool:
	return stmts.any(func(s: Dictionary) -> bool:
		return s.k == "break" or s.k == "if" and (s.branches.any(func(b: Array) -> bool: return _breaks(b[1])) or s.else_body != null and _breaks(s.else_body)) \
			or s.k == "match" and s.branches.any(func(b: Dictionary) -> bool: return _breaks(b.body)))


## Those of a SimulatedSystem's script
func declare_static(lower: RefCounted, c: Dictionary, sys: Dictionary) -> void:
	sys.filters = {}
	for m: Dictionary in c.get("filters", []):
		var f: Dictionary = lower._find_func_any(c.name, m.name)
		if not f.get("static", false):
			continue   # said of every function there
		any = true
		if sys.bound_sim.has(m.name) or sys.view_calls.has(m.name):
			lower._error(m.line, m.col, CODE, "`%s` has `%s`, and something else runs it. Give each a function of its own." % [f.name, MARK])
			continue
		var players: Array = range(f.params.size()).filter(func(i: int) -> bool: return f.params[i].type in ["", "int", "PlayerID"])
		var others: Array = f.params.filter(func(p: Dictionary) -> bool: return not p.type in ["", "int", "PlayerID"])
		if players.is_empty():
			lower._error(f.line, 1, CODE, "`%s` must take the player whose machine asks. Add a parameter, `player: int`." % f.name)
		elif players.size() > 1 and players.any(func(i: int) -> bool: return f.params[i].type == ""):
			lower._error(f.line, 1, CODE, "`%s` must say what each parameter is. Write it with types, like `enemy: Enemy, player: int`." % f.name)
		elif players.size() > 1:
			var more: Dictionary = f.params[players[1]]
			lower._error(more.line, more.col, CODE, "`%s` is asked about one player. Remove `%s`." % [f.name, more.name])
		elif others.is_empty():
			lower._error(f.line, 1, CODE, "`%s` takes no node, so it speaks for none. Add the class of those it's for, like `enemy: Enemy`." % f.name)
		elif others.any(func(p: Dictionary) -> bool: return p.type == "float"):
			var time: Dictionary = others.filter(func(p: Dictionary) -> bool: return p.type == "float")[0]
			lower._error(time.line, time.col, CODE, "`%s` isn't run every tick, so there is no `%s` to hand it. Remove it." % [f.name, time.name])
		elif others.any(func(p: Dictionary) -> bool: return lower.is_input(p.type)):
			var given: Dictionary = others.filter(func(p: Dictionary) -> bool: return lower.is_input(p.type))[0]
			lower._error(given.line, given.col, CODE, "`%s` only reads the match, and `%s` is what a player does in one tick. Keep what you need of it in a field." % [f.name, given.name])
		else:
			sys.filters[m.name] = {"cls": c.name, "line": m.line, "col": m.col, "player": players[0]}
			lower._player_types["param:%s.%s.%d" % [c.name, m.name, players[0]]] = "PlayerID"
		_answers(lower, f, m)


## Writes the filter of `info`'s own `f`, a function of the script's that is written already
func emit(lower: RefCounted, info: Dictionary, f: Dictionary) -> void:
	if f.get("abstract", false):   # (no node is of that class alone)
		return
	var name := _name(lower, info.name, f.name)
	lower._emit("\npredict %s(%s)\n{\n    return %s_%s(player);\n}" % [name, ", ".join(["PlayerID player", "with " + info.name] + lower._withouts(info, f.name)), info.name, f.name], lower._file, f.line)


## ...and that of a SimulatedSystem's, whose parameters are the filter's
func emit_static(lower: RefCounted, sys: Dictionary, f: Dictionary) -> void:
	var at: int = sys.filters[f.name].player
	var p: Dictionary = f.params[at]
	var ctx: RefCounted = lower._ctx_of({}, "filter")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.scope_class = sys.name
	ctx.view_owner = sys.name
	ctx.ret_type = "bool"
	ctx.assigned = lower._assigned_too(f.body)
	ctx.locals[p.name] = "PlayerID"
	var taken := f.duplicate()
	taken.params = f.params.filter(func(one: Dictionary) -> bool: return one != p)
	if not lower._bind_system_params(ctx, sys, taken, 0):
		return
	ctx.run(f.body)
	note(lower, ctx, sys.name, f)
	var set_again: bool = ctx.assigned.has(p.name)
	lower._emit_body(ctx, f, sys.file, "\npredict %s(%s)" % [_name(lower, sys.name, f.name), ", ".join(["PlayerID " + p.name + ("__given" if set_again else "")] + lower._system_params(ctx))],
		["mut PlayerID %s = %s__given;" % [p.name, p.name]] if set_again else [])


func _name(lower: RefCounted, cls: String, fn: String) -> String:
	var name := "%s_%s" % [cls, lower._unused_name(fn + "_asked")]
	names[name] = "%s.%s (%s)" % [cls, fn, MARK] if lower._classes.has(cls) else "%s.%s" % [cls, fn]   # (one that calls the script's)
	return name


# ---------------------------------------------------------------------------
# What one may not do: change the match, or read what isn't the match's

## Keeps what the function `f` of `cls`, lowered by `ctx`, does of that, and what it calls
func note(lower: RefCounted, ctx: RefCounted, cls: String, f: Dictionary) -> void:
	if not any:
		return
	var its := {"name": f.name, "cls": cls, "file": lower._file, "line": f.line, "sites": ctx.side.sites, "does": _does(lower, ctx, f)}
	var info: Dictionary = lower._classes.get(cls, lower._systems.get(cls, {}))
	if info.get("filters", {}).has(f.name):
		asked.append(its)
	_noted["%s.%s" % [cls, f.name]] = its


# The first thing it does that none may, {} for nothing: {says, hint, line, col}
func _does(lower: RefCounted, ctx: RefCounted, f: Dictionary) -> Dictionary:
	var found := []
	if ctx.firsts.has("changes"):
		var s := _statement(ctx, f.body, ctx.firsts.changes.line)
		found.append({"says": "changes `%s`" % ctx._gd_src(s.target) if s.get("k", "") == "assign" else "changes the match", "line": ctx.firsts.changes.line, "col": ctx.firsts.changes.col, "by": 1})
	var whose := PurrLowerWhose.new(ctx, f.body, _gives)
	for pair: Array in ctx._all_stmts(f.body):
		var s: Dictionary = pair[0]
		if s.k == "assign" and s.target.k != "name" and whose.has(s.target):
			found.append({"says": "changes `%s`" % ctx._gd_src(s.target), "line": s.line, "col": s.get("col", 1), "by": 4})
	for call: Dictionary in PurrLowerEffects._calls(f.body, func(one: Dictionary) -> bool: return not whose.handed(one).is_empty()):
		found.append({"says": "hands `%s` to `%s`, which changes it" % [ctx._gd_src(whose.handed(call)), PurrLowerWhose.name_of(call)], "line": call.line, "col": call.col, "by": 0})
	var e: Dictionary = ctx.effects.first_act(ctx, f.body, whose)
	if not e.is_empty():
		found.append({"says": "calls `%s`" % ctx._gd_src(e.callee), "line": e.line, "col": e.col, "by": 0})
	if ctx.firsts.has("of_players"):
		found.append({"says": "looks back in time" if ctx.needs.view_time else "asks for a player's input or screen", "line": ctx.firsts.of_players.line, "col": ctx.firsts.of_players.col, "by": 2,
			"hint": "Ask about the match as it is now." if ctx.needs.view_time else "Read `PlayerCamera.of(player)`, or keep what you need in a field."})
	if ctx.awaits:
		found.append({"says": "waits (`await`)", "line": f.line, "col": 1, "by": 3})
	found.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line or a.line == b.line and a.by < b.by)
	return found[0] if not found.is_empty() else {}


# The statement of `line`, the innermost
static func _statement(ctx: RefCounted, stmts: Array, line: int) -> Dictionary:
	var out := {}
	for pair: Array in ctx._all_stmts(stmts):
		if pair[0].line == line:
			out = pair[0]
	return out


## Every function is written: says what is wrong with each filter, at its own line
func settle(lower: RefCounted) -> void:
	for its: Dictionary in asked:
		lower._file = its.file
		var does: Dictionary = its.does
		if not does.is_empty():
			if lower.errors.any(func(e: Dictionary) -> bool: return e.file == its.file and e.line == does.line):
				continue   # that line is refused for what it is, in a function of any kind
			lower._error(does.line, does.col, CODE, "`%s` %s, and `%s` only reads the match. %s" % [its.name, does.says, MARK, does.get("hint", "Do it in a tick (`#@simulate`).")])
			continue
		for site: Dictionary in its.sites:
			var far := _in(site.key, {})
			if not far.is_empty():
				lower._error(site.line, site.col, CODE, "`%s` calls `%s`, which %s (%s), and `%s` only reads the match. %s" % [its.name, site.key.get_slice(".", 1), far.says,
					"line %d" % far.line if far.file == its.file else "%s line %d" % [far.file.get_file(), far.line], MARK, far.get("hint", "Do it in a tick (`#@simulate`).")])
				break
	lower._file = ""


func _in(key: String, seen: Dictionary) -> Dictionary:
	if seen.has(key) or not _noted.has(key):
		return {}
	seen[key] = true
	var its: Dictionary = _noted[key]
	if not its.does.is_empty():
		return its.does.merged({"file": its.file})
	for site: Dictionary in its.sites:
		var far := _in(site.key, seen)
		if not far.is_empty():
			return far
	return {}
