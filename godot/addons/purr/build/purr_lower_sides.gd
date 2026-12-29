## Which side a function without a `_` is on, worked out from what it does and what it calls: the match's (it changes
## the match, or does what only the match can), this machine's (it uses Godot's own nodes or a `_` field), or neither,
## which both sides may call. Doing one of the two is right, whether anything calls it or not. What is wrong is where they
## meet: a function that does both is told at its line of this machine's, and a call from one side to the other at the call.
## `lower` is a PurrLower, not named, as a cycle of names leaks the scripts at exit.
@tool
class_name PurrLowerSides
extends RefCounted


## What changes the node it is called on, in the match alone
const CHANGES := ["queue_free", "reparent", "move_and_slide", "move_and_collide", "give_ownership", "remove_ownership", "apply_central_impulse",
	"apply_impulse", "apply_central_force", "apply_force", "apply_torque_impulse", "apply_torque"]

## "<Class>.<function>" of each helper lowered: {name, cls, f, file, from, to (its lines of the Purr), errs (what lowering
## it said), sites (the helpers it calls: [{key, line, col}]), viewed (those it calls in a Simulated.view), spawns (the line
## it spawns a node on, 0 for none)}
var helpers := {}
## The same of every other function that the match runs: {file, sites, viewed}
var roots: Array[Dictionary] = []
## The functions that change the match, by name, for the reading of this machine's code (PurrLower._check_view_access)
var names := {}

var _changes := {}   # what each helper changes of the match, as asked (changes)
var _uses := {}      # what each uses of this machine's, as asked (uses)


## What the function `key` changes of the match, itself or in one it calls: {does, line, file}, {} for nothing
func changes(lower: RefCounted, key: String) -> Dictionary:
	if _changes.has(key):
		return _changes[key]
	_changes[key] = {}   # while it's worked out: one that calls itself
	var h: Dictionary = helpers.get(key, {})
	if h.is_empty():
		var f: Dictionary = lower.function_of(key)
		if not f.is_empty():
			_changes[key] = _own_change(lower, key.get_slice(".", 0), f, {})
		return _changes[key]
	var own := _own_change(lower, h.cls, h.f, h)
	if own.is_empty():
		for site in h.sites:
			var its := changes(lower, site.key)
			if not its.is_empty():
				own = its
				break
	_changes[key] = own
	return own


func _own_change(lower: RefCounted, cls: String, f: Dictionary, h: Dictionary) -> Dictionary:
	var found: Dictionary = lower.first_change(cls, f.get("tokens", []))
	if h.get("spawns", 0) > 0 and (found.is_empty() or h.spawns < found.line):
		found = {"does": "spawns a node", "line": h.spawns}
	if not found.is_empty():
		found.file = h.get("file", lower.file_of(cls))
	return found


## What the helper `key` uses of this machine's, itself or in one it calls: {what, line, file}, {} for nothing, and for one
## that changes the match too, whose own lines are told
func uses(lower: RefCounted, key: String) -> Dictionary:
	if _uses.has(key):
		return _uses[key]
	_uses[key] = {}
	var h: Dictionary = helpers.get(key, {})
	if h.is_empty() or not changes(lower, key).is_empty():
		return {}
	for e in h.errs:
		if e.get("local", "") != "":
			_uses[key] = {"what": e.local, "line": e.line, "file": e.file}
			return _uses[key]
	for site in h.sites:
		var its := uses(lower, site.key)
		if not its.is_empty():
			_uses[key] = its
			break
	return _uses[key]


## Once every function is lowered: says what is wrong where the two sides meet, and gives back the helpers whose lines
## the match can't have, which nothing of it calls
func settle(lower: RefCounted) -> Array:
	var match_runs := roots.duplicate()
	for key in helpers:
		var h: Dictionary = helpers[key]
		var change := changes(lower, key)
		if change.is_empty():
			continue
		match_runs.append(h)
		for e in h.errs:
			if e.get("local", "") != "":
				e = e.duplicate()
				e.message = "`%s` %s (%s), so it is simulated code, and `%s` is this machine's. Put this line in `Simulated.view(func(): ...)` or in a function of its own." % [
					h.name, change.does, _at(change, e.file), e.local]
			_say(lower, e)
	var reached := {}
	var asked := match_runs.duplicate()
	while not asked.is_empty():
		for site in asked.pop_back().sites:
			if not reached.has(site.key):
				reached[site.key] = true
				if helpers.has(site.key):
					asked.append(helpers[site.key])
	for r in match_runs:
		for site in r.sites:
			var use := uses(lower, site.key)
			if not use.is_empty():
				_say(lower, {"file": r.file, "line": site.line, "col": site.col, "code": "PGD0021", "message": _call_words(site.key, use, r.file)})
		for site in r.viewed:
			var change := changes(lower, site.key)
			if not change.is_empty():
				_say(lower, {"file": r.file, "line": site.line, "col": site.col, "code": "PGD0099",
					"message": "`Simulated.view` can't call `%s`, which %s (%s). Call it before the view." % [site.key.get_slice(".", 1), change.does, _at(change, r.file)]})
	var out := {}
	for key in helpers:
		var h: Dictionary = helpers[key]
		if not changes(lower, key).is_empty():
			continue
		if not uses(lower, key).is_empty():
			out[key] = true
		elif not h.errs.is_empty():
			out[key] = true
			if reached.has(key):   # What the match has no way to do, on neither side: told at its line
				for e in h.errs:
					_say(lower, e)
	var more := true
	while more:   # ...and what calls one of those
		more = false
		for key in helpers:
			if not out.has(key) and changes(lower, key).is_empty() and helpers[key].sites.any(func(site: Dictionary) -> bool: return out.has(site.key)):
				out[key] = true
				more = true
	return out.keys()


func _call_words(key: String, use: Dictionary, file: String) -> String:
	var h: Dictionary = helpers[key]
	var said := "`%s` uses `%s` (%s), which is this machine's, so simulated code can't call it. " % [h.name, use.what, _at(use, file)]
	if h.f.ret in ["", "void"]:
		return said + "To show it from here, write `Simulated.view(func(): %s(...))`." % h.name if not h.f.params.is_empty() else said + "To show it from here, write `Simulated.view(func(): %s())`." % h.name
	return said + "Work it out from simulated fields, or send it to the match with a command."


## `line 12`, or `player.gd line 12` where it's in another script than what is told
func _at(at: Dictionary, file: String) -> String:
	return "line %d" % at.line if at.file == file else "%s line %d" % [at.file.get_file(), at.line]


## Where in the text of `file` a change is, for a message told there
func where(change: Dictionary, file: String) -> String:
	return _at(change, file)


## The functions of simulated scripts by name, which a scene's connection may name (PurrWired)
func wireable(lower: RefCounted) -> Dictionary:
	var out := {}
	for cls: String in lower._classes:
		for f: Dictionary in lower._classes[cls].funcs:
			out[f.name] = true
	return out


## What is wrong with a signal connected in the editor to the function `name` of the script `file`, as its message goes on
## after "...is connected in the editor to ", or "". `own`: a signal of that same node's
func wired(lower: RefCounted, file: String, name: String, sig: String, own: bool) -> String:
	for cls: String in lower._classes:
		if lower._classes[cls].file != file:
			continue
		var run: Array = lower.nearest_run(cls, name)
		if run.is_empty():
			return ""
		var change := changes(lower, "%s.%s" % [run[0], name])
		if change.is_empty():
			return ""
		var said := "`%s`, which %s (%s), and it calls it on this machine only. " % [name, change.does, _at(change, "")]
		if own and (sig.begins_with("body_") or sig.begins_with("area_")):
			return said + "Disconnect it there, and write `#@on(%s)` on the line above it." % sig
		if lower._classes[run[0]].cmd_names.has(name):
			return said + "Connect a function that sends it: `Simulated.send_command(%s, [...])`." % name
		return said + "Connect a function that sends a command, and call `%s` in the command." % name
	return ""


func _say(lower: RefCounted, e: Dictionary) -> void:
	lower.say(e)
