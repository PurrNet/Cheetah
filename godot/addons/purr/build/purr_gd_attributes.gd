## The attributes of a simulated script, in comments that start with `#@` on the lines above a function or a field, named
## as C#'s are:
##   #@simulate                        func _move(delta: float) -> void: runs every tick
##   #@simulate @after(_move)          ...after another
##   #@on(damaged)                     runs in the match as the signal is emitted
##   #@on(damaged) @local              ...on this machine, as predicted (`@local @verified`: once it's confirmed)
##   #@on_changed(hp)                  runs as the field changes
##   #@command @with_ownership         a player's machine sends it, the owner's alone (`@sender`: anyone's)
##   #@view_call                       simulated code calls it, and it runs on this machine
##   #@should_predict                  says whether the machine of the player it's asked about predicts the node
##   #@position                        var aim: what the match smooths
## Godot takes them for comments, so what is wrong with one is said here: a name that is none, one that is above nothing,
## and one that a space or a second `#` made a comment.
@tool
class_name PurrGDAttributes
extends RefCounted

const CODE := "PGD0132"
const FUNC := "a function"
const FIELD := "a field"
## Every attribute: what it's above, what it takes in its brackets ("" for none), and what it does
const KNOWN := {
	"simulate": [FUNC, "", "runs the function every tick"],
	"on": [FUNC, "damaged", "runs the function when a signal is emitted"],
	"on_changed": [FUNC, "hp", "runs the function when a field changes"],
	"command": [FUNC, "", "lets a player's machine send the function"],
	"view_call": [FUNC, "", "lets simulated code call a function of this machine"],
	"should_predict": [FUNC, "", "says whether a player's machine predicts the node"],
	"after": [FUNC, "_move", "runs it after another function, a class or a stage"],
	"before": [FUNC, "_move", "runs it before another function, a class or a stage"],
	"local": [FUNC, "", "runs it on this machine"],
	"verified": [FUNC, "", "runs it once the server confirmed it"],
	"with_ownership": [FUNC, "", "only the owner sends the command"],
	"sender": [FUNC, "", "anyone sends the command, and its first parameter is who did"],
	"secret": [FUNC, "", "keeps the command on the server"],
	"dev": [FUNC, "", "keeps the command to development builds"],
	"position": [FIELD, "", "smooths corrections of the field"],
	"rotation": [FIELD, "", "smooths corrections of the field along the shortest turn"],
	"match_result": [FIELD, "", "makes the static variable a part of what the match came to"],
	"absolute": [FIELD, "", "a guess of another player's input keeps the field"],
	"dont_extrapolate": [FIELD, "", "a guess of another player's input lets go of the field"],
	"accumulate": [FIELD, "", "adds up what is set of the field between two ticks"],
	"precision": [FIELD, "0.01", "how fine a TrackedTransform is sent, in metres"],
}
## What makes the match or a player's machine run a function: every other attribute above one says more of one of these
const RUNS := ["simulate", "on", "on_changed", "command", "view_call", "should_predict"]
const MANY := ["on", "on_changed", "after", "before"]   # which may be above a function more than once
## What says more of one of RUNS, and of which
const WITH := {"with_ownership": ["command"], "sender": ["command"], "secret": ["command"], "dev": ["command"],
	"after": ["simulate", "on", "on_changed"], "before": ["simulate", "on", "on_changed"], "local": ["on", "on_changed", "command"],
	"verified": ["on", "on_changed", "view_call"]}
const OF_INPUT := ["absolute", "dont_extrapolate", "accumulate", "precision"]

static var _near_miss := RegEx.create_from_string("(?m)^[ \\t]*#(?:[ \\t]+|#+[ \\t]*)@(%s)\\b" % "|".join(KNOWN.keys()))


## Whether a text may have any: most of the project's scripts have none
static func may_have(source: String) -> bool:
	return source.contains("#@") or (source.contains("@") and _near_miss.search(source) != null)


## Those of a script whose tokens are `toks`, by what they're above: [{kind (FUNC or FIELD), name, static, line, col (of
## that name), cls (the class inside the script it's in, "" for the script's own), marks: [{name, line, col, args: its
## tokens}], runs (for a function): the marks of each line that has something run it, with those of the lines that only say
## more, `#@after(_move)`}]. `parser`: the PurrGDParser that asks, whose `_mark_error` is told what is wrong (not named,
## as a cycle of names leaks the scripts at exit).
static func read(source: String, toks: Array, parser: RefCounted) -> Array:
	var say: Callable = parser._mark_error
	var out := []
	var at := 0         # the token after the comment
	var line := 1
	var line_at := 0    # where that line starts
	var open := {}      # the attributes no function or field has come to yet, by the token they are above
	for miss in _near_miss.search_all(source):
		if _right_above(source, miss.get_end()) and not _in_text(toks, miss.get_start()):
			say.call({"line": source.count("\n", 0, miss.get_start(1)) + 1, "col": miss.get_start(1) - source.rfind("\n", miss.get_start(1)) - 1},
				"This is a comment, not an attribute. Write `#@%s`, with one `#` and no space." % miss.get_string(1))
	var hit := source.find("#@")
	while hit >= 0:
		var ends := source.find("\n", hit)
		if ends < 0:
			ends = source.length()
		while at < toks.size() - 1 and toks[at].end <= hit:
			at += 1
		line += source.count("\n", line_at, hit)
		line_at = source.rfind("\n", hit) + 1 if hit > 0 else 0
		var before := source.substr(line_at, hit - line_at).strip_edges()
		var inside: bool = toks[at].k == "str" and toks[at].pos < hit
		if inside or before.begins_with("#"):
			hit = source.find("#@", hit + 2)
			continue
		var col := hit - line_at + 1
		if before != "":
			say.call({"line": line, "col": col}, "An attribute is on a line of its own, above the function or the field it's for.")
		else:
			var its := _line(source.substr(hit + 1, ends - hit - 1), line, col, hit + 1, parser)
			var above := _above(toks, at)
			if not its.is_empty():
				if not open.has(above):
					open[above] = []
				open[above].append_array(its)
		hit = source.find("#@", ends)
	for above: int in open:
		var its := _whose(toks, above)
		if its.is_empty():
			say.call(open[above][0], "`#@%s` is above nothing it can be for. Put it on the line above %s of the script." % [open[above][0].name, KNOWN[open[above][0].name][0]])
			continue
		its.marks = _fitting(open[above], its, say)
		if not its.marks.is_empty():
			out.append(its)
	return out


# Whether a function or a field is on the line under `at`, past other attributes and Godot's annotations: one commented out
# with its function (`##@simulate`, `#func _move`) is nothing to say of
static func _right_above(source: String, at: int) -> bool:
	for line in source.substr(at, 2000).split("\n").slice(1):
		line = line.strip_edges()
		if line.begins_with("func ") or line.begins_with("static ") or line.begins_with("var "):
			return true
		if not line.begins_with("@") and not line.begins_with("#@") and _near_miss.search(line) == null:
			return false
		if line.begins_with("@") and (line.contains(" var ") or line.contains(" func ")):
			return true
	return false


static func _in_text(toks: Array, pos: int) -> bool:
	return toks.any(func(t: Dictionary) -> bool: return t.k == "str" and t.pos < pos and pos < t.end)


# The attributes of one line's text, after its `#`
static func _line(text: String, line: int, col: int, pos: int, parser: RefCounted) -> Array:
	var say: Callable = parser._mark_error
	var reader: RefCounted = parser.get_script().new()
	var toks: Array = reader._tokens(text)
	for e in reader.errors:
		say.call({"line": line, "col": col + e.col}, "This attribute can't be read: %s" % e.message)
		return []
	for t: Dictionary in toks:
		t.line = line
		t.col += col
		t.pos += pos
		t.end += pos
	var out := []
	var i := 0
	while toks[i].k != "newline" and toks[i].k != "eof":
		var t: Dictionary = toks[i]
		if t.k == "indent" or t.k == "dedent" or t.text == ",":   # C#'s way to write several
			i += 1
			continue
		if t.k != "annotation":
			say.call(t, "`%s` isn't an attribute. After the first, each starts with `@`: `#@simulate @after(_move)`." % t.text)
			return []
		var name: String = t.text.substr(1)
		i += 1
		var args := []
		var given := false
		if toks[i].text == "(" and toks[i].k == "op":
			given = true
			var depth := 0
			while toks[i].k != "eof":
				if toks[i].k == "op" and toks[i].text in ["(", "[", "{"]:
					depth += 1
				elif toks[i].k == "op" and toks[i].text in [")", "]", "}"]:
					depth -= 1
				i += 1
				if depth == 0:
					break
				args.append(toks[i])
			if depth != 0:
				say.call(t, "`#@%s(` has no closing `)`." % name)
				return []
			args.pop_back()
		if not KNOWN.has(name):
			var like := _like(name)
			say.call(t, "There is no attribute `#@%s`. %s" % [name, "Did you mean `%s`?" % written(like) if like != "" else "They are %s." % ", ".join(KNOWN.keys().map(func(k: String) -> String: return "`#@%s`" % k))])
			return []
		var takes: String = KNOWN[name][1]
		if takes == "" and given:
			say.call(t, "`#@%s` takes nothing in brackets. Write `#@%s`." % [name, name])
			return []
		if takes != "" and args.is_empty():
			say.call(t, "`#@%s` needs %s: `%s`." % [name, {"on": "a signal", "on_changed": "a field", "precision": "a number of metres"}.get(name, "what to run it %s" % name), written(name)])
			return []
		out.append({"name": name, "line": t.line, "col": t.col, "args": args})
	return out


## An attribute as it's written, with an example of what it takes
static func written(name: String) -> String:
	return "#@%s(%s)" % [name, KNOWN[name][1]] if KNOWN[name][1] != "" else "#@" + name


static func _like(name: String) -> String:
	var best := ""
	var how := 0.55
	for known: String in KNOWN:
		var near := known.similarity(name.to_snake_case())
		if near > how:
			best = known
			how = near
	return best


# The token that starts what is below a comment, past other annotations of Godot's (`@export var hp := 3`)
static func _above(toks: Array, at: int) -> int:
	while at < toks.size() - 1:
		if toks[at].k == "annotation":
			at += 1
			if toks[at].k == "op" and toks[at].text == "(":
				var depth := 0
				while toks[at].k != "eof":
					if toks[at].k == "op" and toks[at].text == "(":
						depth += 1
					elif toks[at].k == "op" and toks[at].text == ")":
						depth -= 1
					at += 1
					if depth == 0:
						break
		elif toks[at].k in ["newline", "indent", "dedent"]:
			at += 1
		else:
			break
	return at


# What the token at `at` declares, {} for nothing an attribute can be above: a function or a field of the script, or of a
# class inside it
static func _whose(toks: Array, at: int) -> Dictionary:
	var is_static: bool = toks[at].k == "kw" and toks[at].text == "static"
	var i := at + 1 if is_static else at
	if toks[i].k != "kw" or not toks[i].text in ["func", "var"] or toks[i + 1].k != "ident":
		return {}
	var depth := 0
	var cls := ""
	for k in at:
		if toks[k].k == "indent":
			depth += 1
		elif toks[k].k == "dedent":
			depth -= 1
		elif depth == 0 and toks[k].k == "kw":
			if toks[k].text == "class":
				cls = toks[k + 1].text
			elif toks[k].text in ["func", "var", "signal", "const", "enum"]:
				cls = ""
	if depth > 1 or depth == 1 and cls == "":
		return {}
	return {"kind": FUNC if toks[i].text == "func" else FIELD, "name": toks[i + 1].text, "static": is_static, "line": toks[i + 1].line,
		"col": toks[i + 1].col, "cls": cls if depth == 1 else ""}


# Those that go with what they're above and with each other, [] once one is told that doesn't
static func _fitting(marks: Array, its: Dictionary, say: Callable) -> Array:
	var lines := {}
	var ran := {}
	for m: Dictionary in marks:
		if KNOWN[m.name][0] != its.kind:
			say.call(m, "`#@%s` goes above %s, and `%s` is %s." % [m.name, KNOWN[m.name][0], its.name, its.kind])
			return []
		if its.kind == FIELD or m.name in RUNS and not m.name in MANY:
			if ran.has(m.name):
				say.call(m, "`%s` has `#@%s` twice. Remove one." % [its.name, m.name])
				return []
			ran[m.name] = true
		if not lines.has(m.line):
			lines[m.line] = []
		lines[m.line].append(m)
	if its.kind == FIELD:
		return marks
	var runs := []
	var more := []   # of every one: the lines that only say more
	for line: Array in lines.values():
		if line.any(func(m: Dictionary) -> bool: return m.name in RUNS):
			runs.append(line)
		else:
			more.append_array(line)
	if runs.is_empty():
		var m: Dictionary = marks[0]
		say.call(m, "`#@%s` says more of what runs `%s`, and nothing does. Write %s." % [m.name, its.name, _with(m.name, its.name)])
		return []
	its.runs = []
	for line: Array in runs:
		if not _agree(line + more, its, say):
			return []
		its.runs.append(line + more)
	return marks


# Whether the marks of one line go together
static func _agree(marks: Array, its: Dictionary, say: Callable) -> bool:
	var has := {}
	for m: Dictionary in marks:
		if has.has(m.name) and not m.name in MANY:
			say.call(m, "`%s` has `@%s` twice. Remove one." % [its.name, m.name])
			return false
		has[m.name] = m
	for more: String in WITH:
		if has.has(more) and not WITH[more].any(func(run: String) -> bool: return has.has(run)):
			if more == "local" and has.has("simulate"):
				say.call(has.local, "`#@simulate` runs in the match, so `%s` can't be `@local`. To run code every frame on this machine, write it in `_process`." % its.name)
			else:
				say.call(has[more], "`@%s` goes with %s. Write %s." % [more, " or ".join(WITH[more].map(func(run: String) -> String: return "`#@%s`" % run)), _with(more, its.name)])
			return false
	if has.has("verified") and not has.has("view_call") and not has.has("local"):
		say.call(has.verified, "`@verified` on `%s` needs `@local`: `%s @local @verified`." % [its.name, "#@on(damaged)" if has.has("on") else "#@on_changed(hp)"])
		return false
	for alone: String in ["command", "view_call", "should_predict"]:
		var others := RUNS.filter(func(run: String) -> bool: return run != alone and has.has(run))
		if has.has(alone) and not others.is_empty():
			say.call(has[alone], "`%s` can't be both `#@%s` and `#@%s`. Give each a function of its own, which may call the same helper." % [its.name, alone, others[0]])
			return false
	if has.has("local") and (has.has("after") or has.has("before")):
		say.call(has.get("after", has.get("before")), "`@after` and `@before` order what the match runs, and `%s` is `@local`. Remove it." % its.name)
		return false
	return true


static func _with(name: String, its: String) -> String:
	match name:
		"with_ownership", "sender", "secret", "dev": return "`#@command @%s`" % ("sender" if name == "secret" else name) + (" with `@secret`" if name == "secret" else "")
		"after", "before": return "`#@simulate @%s(_move)`" % name
		"local": return "`#@on(damaged) @local`"
		"verified": return "`#@on(damaged) @local @verified`"
	return "`#@simulate` above `%s`" % its
