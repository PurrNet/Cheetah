## What did before the attributes, as the attributes: `Simulated.on(tick, _move)` in `_ready` is `#@simulate` above
## `func _move`, and `Simulated.absolute(at)` in an input's `_init` is `#@absolute` above `var at`. The old calls work as
## they did, and the build says of each what to write instead (PurrLower); Project > Tools > Cheetah: Update Scripts writes
## it in every script (`PurrBuild.new().update_scripts()` in code).
@tool
class_name PurrGDUpgrade
extends RefCounted

const CODE := "PGD0133"
const TEMPLATE := "# Called when the node enters the scene tree for the first time."   # Godot's, over the `_ready` it writes
const EVERY := "Project > Tools > Cheetah: Update Scripts does it in every script."


## Each old call of a script read by PurrGDParser that has an attribute: [{call (`Simulated.on`), line, last, col, marks:
## [{text (`#@simulate`), above (`func _move`), at (its line)}]}]. One that names what another script declares has none.
## `guesses`: what an input's `_init` says of its fields (PurrLower.guess_marks: not asked here, as a cycle of names leaks
## the scripts at exit)
static func old_calls(c: Dictionary, guesses := []) -> Array:
	var out := []
	var at := {}   # a function or a field: [what declares it, its line]
	for f in c.funcs:
		at["%s()" % f.name] = ["static func " + f.name if f.get("static", false) else "func " + f.name, f.line]
	for v in c.fields:
		at[v.name] = ["var " + v.name, v.line]
	for v in c.statics:
		at[v.name] = ["static var " + v.name, v.line]
	var orders := _orders(c, at)
	for b in c.bindings + c.commands + c.view_calls:
		if b.has("mark"):
			continue
		var marks := []
		if b.kind in ["position", "rotation", "match_result"]:
			for a in b.args:
				marks.append(_above(at, a.get("id", "") if a.k == "name" else "", "#@" + b.kind))
		else:
			var fn: Dictionary = b.args.back() if not b.args.is_empty() else {"k": ""}
			var text := written(b)
			marks.append(_above(at, fn.id + "()" if fn.k == "name" and text != "" else "", text + orders.get(b, "")))
		if not marks.is_empty() and not marks.has({}):
			out.append({"call": "Simulated." + b.kind, "line": b.line, "last": b.last, "col": b.col, "marks": marks})
	for m: Dictionary in guesses:
		var mark := _above(at, m.name, "#@" + m.mark + ("(%s)" % m.value if m.get("value", "") != "" else ""))
		if not mark.is_empty() and PurrGDAttributes.KNOWN.has(m.mark):
			out.append({"call": "Simulated." + m.mark, "line": m.line, "last": m.line, "col": m.col, "marks": [mark]})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.line < b.line)
	return out


static func _above(at: Dictionary, name: String, text: String) -> Dictionary:
	return {"text": text, "above": at[name][0], "at": at[name][1]} if at.has(name) else {}


## What the build says of one
static func says(old: Dictionary) -> String:
	var above := " and ".join(old.marks.map(func(m: Dictionary) -> String: return "`%s` (line %d)" % [m.above, m.at]))
	return "`%s` is obsolete. Write `%s` on the line above %s, and remove this line. %s" % [old.call, old.marks[0].text, above, EVERY]


## The old calls that say again what an attribute above the function says already: [{line, col, message}]
static func twice(c: Dictionary) -> Array:
	var said := {}
	var out := []
	var all: Array = c.bindings + c.commands + c.view_calls
	for b in all:
		if b.has("mark") and not b.args.is_empty() and b.args.back().k == "name":
			said[b.args.back().id + written(b).get_slice(" @after", 0).get_slice(" @before", 0).get_slice(" @with", 0).get_slice(" @sender", 0)] = b.line
	for b in all:
		if b.has("mark") or b.args.is_empty() or b.args.back().k != "name":
			continue
		var text := written(b).get_slice(" @after", 0).get_slice(" @before", 0).get_slice(" @with", 0).get_slice(" @sender", 0)
		if text != "" and said.has(b.args.back().id + text):
			out.append({"line": b.line, "col": b.col, "message": "`%s` has `%s` above it already (line %d), and this would have it twice. Remove this line." % [
				b.args.back().id, text, said[b.args.back().id + text]]})
	return out


## A registration as its attribute, "" for one that reads as none
static func written(b: Dictionary) -> String:
	var here: String = {"local": " @local", "verified": " @local @verified", "changed_local": " @local", "changed_verified": " @local @verified"}.get(b.kind, "")
	match b.kind:
		"on", "local", "verified":
			var sig := PurrGDParser.signal_text(b.args[0]) if b.args.size() == 2 else ""
			if sig == "":
				return ""
			return ("#@simulate" if sig in ["tick", "Simulated.tick"] else "#@on(%s)" % sig) + here + _ordered(b.chain)
		"changed", "changed_local", "changed_verified":
			if b.args.size() != 2 or not b.args[0].k in ["str", "name"]:
				return ""
			return "#@on_changed(%s)" % (b.args[0].text if b.args[0].k == "str" else b.args[0].id) + here + _ordered(b.chain)
		"command":
			return "#@command" + "".join(b.chain.map(func(ch: Dictionary) -> String: return " @" + {"with_sender": "sender"}.get(ch.name, ch.name)))
		"view_call": return "#@view_call"
		"view_call_verified": return "#@view_call @verified"
	return ""


static func _ordered(chain: Array) -> String:
	return "".join(chain.map(func(ch: Dictionary) -> String: return " @%s(%s)" % [ch.name, _target(ch)]))


static func _target(ch: Dictionary) -> String:
	return PurrGDParser.signal_text(ch.args[0]) if ch.args.size() == 1 else ""


# Functions the match runs at once go in the order `_ready` names them, and with attributes in the order they're
# written: the `@after(...)` each needs to go where it did, by its registration
static func _orders(c: Dictionary, at: Dictionary) -> Dictionary:
	var out := {}
	var groups := {}   # what runs them, and where in the tick: them in the order they go
	for b in c.bindings:
		if not b.kind in ["on", "changed"] or b.args.size() != 2 or b.args[1].k != "name" or not at.has(b.args[1].id + "()"):
			continue
		var stage := ""
		for ch in b.chain:
			if _target(ch).begins_with("Stages.") and (ch.name == "after" or _target(ch) == "Stages.TICK"):
				stage += ch.name + _target(ch)
		var key := written(b).get_slice(" ", 0) + stage
		if not groups.has(key):
			groups[key] = []
		groups[key].append(b)
	for group: Array in groups.values():
		for i in group.size():
			var b: Dictionary = group[i]
			if b.has("mark"):
				continue
			var its: int = at[b.args[1].id + "()"][1]
			var said := ""
			if i > 0 and at[group[i - 1].args[1].id + "()"][1] > its and not _ordered_with(b, group[i - 1]):
				said += " @after(%s)" % group[i - 1].args[1].id
			for other: Dictionary in group.slice(i + 1):
				if other.has("mark") and at[other.args[1].id + "()"][1] < its and not _ordered_with(b, other):
					said += " @before(%s)" % other.args[1].id
			if said != "":
				out[b] = said
	return out


static func _ordered_with(a: Dictionary, b: Dictionary) -> bool:
	return a.chain.any(func(ch: Dictionary) -> bool: return _target(ch) == b.args[1].id) or b.chain.any(func(ch: Dictionary) -> bool: return _target(ch) == a.args[1].id)


## A script's text with the attributes its old calls are, `old` (old_calls), and without those calls: with a `_ready` or an
## `_init` they leave nothing in taken out
static func rewritten(source: String, old: Array) -> String:
	var lines := source.replace("\r\n", "\n").split("\n")
	var above := {}   # a line: what goes above it
	var gone := {}
	for one: Dictionary in old:
		var first: String = lines[one.line - 1]
		var last: String = lines[one.last - 1]
		if not first.strip_edges().begins_with("Simulated.") and not first.strip_edges().begins_with("func ") and not first.strip_edges().begins_with("static func "):
			continue   # beside another statement on its line, which someone sorts out by hand
		if first.contains(";"):
			continue
		var note := _note(last)
		var before := PackedStringArray()   # the comment over it, which goes with it
		var i: int = one.line - 2
		while i >= 0 and lines[i].strip_edges().begins_with("#") and not gone.has(i) and lines[i].begins_with("\t"):
			before.insert(0, lines[i].strip_edges())
			gone[i] = true
			i -= 1
		for m: Dictionary in one.marks:
			var to := place(lines, m.at - 1)
			if not above.has(to):
				above[to] = PackedStringArray()
			if m == one.marks[0]:
				above[to].append_array(before)
			above[to].append(m.text + note)
		for line in range(one.line - 1, one.last):
			gone[line] = true
	return edited(source, above, gone)


## The line a mark goes above, of a function or a field at the line `at`, both counted from 0
static func place(lines: PackedStringArray, at: int) -> int:
	while at > 0 and lines[at - 1].begins_with("##"):   # Godot reads a `##` comment right above what it's of
		at -= 1
	return at


## A script's text without the lines `gone` ({line: true}) and with the marks `above` ({line: them, above it}), the lines
## counted from 0. A `_ready` or an `_init` that this leaves nothing in goes too
static func edited(source: String, above: Dictionary, gone: Dictionary) -> String:
	var ends := "\r\n" if source.contains("\r\n") else "\n"
	var lines := source.replace("\r\n", "\n").split("\n")
	var out := PackedStringArray()
	var at := 0
	while at < lines.size():
		if above.has(at):
			out.append_array(above[at])
		if _opens(lines[at]) and not gone.has(at):
			var end := _end_of(lines, at)
			var kept := PackedStringArray()
			for k in range(at + 1, end):
				if not gone.has(k):
					kept.append(lines[k])
			if range(at + 1, end).any(func(k: int) -> bool: return gone.has(k)):
				while not kept.is_empty() and kept[0].strip_edges() == "":
					kept.remove_at(0)
				if kept.is_empty() or Array(kept).all(func(line: String) -> bool: return line.strip_edges() in ["", "pass"]):
					if not out.is_empty() and out[-1] == TEMPLATE:
						out.remove_at(out.size() - 1)
					var gap := 0   # over it, which the one under it is as wide as at most
					while gap < out.size() and out[-1 - gap] == "":
						gap += 1
					at = end
					while at < lines.size() and lines[at] == "" and gap > 0:
						at += 1
						gap -= 1
					if at >= lines.size():
						while not out.is_empty() and out[-1] == "":
							out.remove_at(out.size() - 1)
						out.append("")
					continue
				if Array(kept).all(func(line: String) -> bool: return line.strip_edges() == "" or line.strip_edges().begins_with("#")):
					kept.append(kept[0].substr(0, kept[0].length() - kept[0].strip_edges(true, false).length()) + "pass")
				out.append(lines[at])
				out.append_array(kept)
				at = end
				continue
		if not gone.has(at):
			out.append(lines[at])
		at += 1
	return ends.join(out)


# A line's own comment, with the space before it, which may line it up with others
static func _note(line: String) -> String:
	var text := ""
	for i in line.length():
		if line[i] in ["\"", "'"]:
			text = "" if text == line[i] else line[i] if text == "" else text
		elif line[i] == "#" and text == "":
			return " ".repeat(clampi(i - line.substr(0, i).strip_edges(false, true).length(), 1, 3)) + line.substr(i)
	return ""


static func _opens(line: String) -> bool:
	return line.begins_with("func _ready(") or line.begins_with("static func _ready(") or line.begins_with("func _init(")


# The line after the last of the function that starts at `at`, without the empty ones that follow it
static func _end_of(lines: PackedStringArray, at: int) -> int:
	var end := at + 1
	var i := at + 1
	while i < lines.size() and (lines[i].strip_edges() == "" or lines[i].begins_with("\t") or lines[i].begins_with(" ")):
		if lines[i].strip_edges() != "":
			end = i + 1
		i += 1
	return end
