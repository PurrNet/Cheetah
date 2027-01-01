## Which nodes a game's own code moves and frees, as far as the Purr it became tells: those of a class, by the type of what a
## line names, or those the scenes set a field to, where no code gives that field another. PurrLowerCarried.moves asks it of
## each such line, so that what stands still in the match is known to. For GDScript and C#.
##
## What it isn't sure of may be any node at all: with one too few, a body would stay behind the node it's under, with no word of it.
@tool
class_name PurrLowerWho
extends RefCounted

## What is before a name as a type is, and is none
const WORDS := ["return", "else", "in", "await", "new", "out", "mut", "with", "without", "is", "as", "case"]

## The calls on a list that put no other node in it
const READS := ["Has", "Contains", "IndexOf", "TryGet", "Clear", "Remove", "RemoveAt"]

## A line that moves a node, frees one, or keeps one when the scene changes
const TOUCHES := "mut (?:Transform|Box[23]D\\.Body)\\b|world\\.Edit<(?:Transform|Box[23]D\\.Body)>\\(|Godot\\.(?:Set\\w*Of|PutUnder|PutBeside|KeepParts)|\\.SetParent\\(|\\.Destroy\\("

## The classes of the node whose own code is entered, or the words that may be one, where the Purr has none of them
var own := PackedStringArray()

var _code: String
var _typed: Dictionary
var _classes := {}   # the components of the code
var _fields := {}    # "<Class>.<field>": its type
var _given := {}     # a name: whether code gives it something past where it's declared
var _places := {}    # each word of the code: where it is (_places_of)
var _swaps := false  # whether any function gives a node back in one of its parameters
var _space := ""     # the namespace the entered code is in
var _head := ""      # its signature
var _names := {}     # its variables: {deep: how far in it is, who: the nodes it may be, in: the class whose fields it has, rows: the classes of a query's nodes, parts: {name: class} in one}

var _component_at := RegEx.create_from_string("(?m)^([ \\t]*)(?:\\[[^\\n]*\\] )?(namespace|component) ([\\w.]+)")
var _field_at := RegEx.create_from_string("(?:^|[\\n{;])\\s*(?:\\[[^\\n]*\\] )?([A-Za-z_][\\w.]*(?:<[^()=;]*>)?) (\\w+)(?= = |;)")
var _touches := RegEx.create_from_string(TOUCHES)
var _query := RegEx.create_from_string("query \\(([^()]*)\\) (\\w+)")
var _call := RegEx.create_from_string("([A-Za-z_][\\w.]*)\\(")
var _word := RegEx.create_from_string("[A-Za-z_][\\w.]*")
var _generic := RegEx.create_from_string("<[^()=;]*?>+(?= )")
var _declares := RegEx.create_from_string("(?:^|[\\s({,])(?:out )?(?:mut )?([A-Za-z_][\\w.]*(?:<[^()=;]*>)?) (\\w+)(?= = | in |[;,)])")
var _tries := RegEx.create_from_string("world\\.TryGet<([\\w.]+)>\\([^;()]*(?:\\([^()]*\\)[^;()]*)*, out (?:mut )?var (\\w+)\\)")
var _edits := RegEx.create_from_string("world\\.Edit<([\\w.]+)>\\(.*?, (\\w+)\\)(?: \\{|$)")
var _node := RegEx.create_from_string("^(?:List<|Map<.*, )?Entity(?:<([\\w.]+)>)?>?$")
var _cast := RegEx.create_from_string("^Entity<([\\w.]+)>\\(")
var _gets := RegEx.create_from_string("^world\\.Get<([\\w.]+)>\\(")
var _type_before := RegEx.create_from_string("([\\w.]+|>|\\]) $")
var _holder := RegEx.create_from_string("[\\w.\\])]*\\.$")


## `typed`: what the Purr doesn't say of the nodes that GDScript's lines name, {the words it names one by: {its class, "body" for
## one that has one and "" for any: true}}
func _init(code: String, typed := {}) -> void:
	_code = code
	_typed = typed
	_swaps = RegEx.create_from_string("[(,] ?(?:out |mut )+Entity\\b").search(code) != null
	var spaces := []   # [how far in, its full name]
	for m in _component_at.search_all(code):
		var deep := m.get_string(1).length()
		while not spaces.is_empty() and spaces.back()[0] >= deep:
			spaces.pop_back()
		var name: String = (spaces.back()[1] + "." if not spaces.is_empty() else "") + m.get_string(3)
		if m.get_string(2) == "namespace":
			spaces.append([deep, name])
			continue
		_classes[name] = true
		var from := code.find("{", m.get_end())
		for f in _field_at.search_all(code.substr(from, code.find("}", from) - from)):
			_fields[name + "." + f.get_string(2)] = f.get_string(1)


## The pieces of the code that move a node or free one, each [the namespace it's in, its lines from its signature on]
func pieces() -> Array:
	var out := []
	var spaces := []
	var space := ""
	var its := PackedStringArray()
	var touched := false
	for line in _code.split("\n"):
		var deep := line.length() - line.lstrip(" \t").length()
		if deep == line.length():
			continue
		if deep <= 4 * spaces.size() and line[deep] != "{":
			if touched:
				out.append([space, its])
			its = PackedStringArray()
			touched = false
			while not spaces.is_empty() and deep <= spaces.back()[0]:
				spaces.pop_back()
			space = spaces.back()[1] if not spaces.is_empty() else ""
			if line.substr(deep).begins_with("namespace "):
				space = (space + "." if space != "" else "") + line.substr(deep + 10).get_slice(" ", 0)
				spaces.append([deep, space])
				continue
		its.append(line)
		touched = touched or _touches.search(line) != null
	if touched:
		out.append([space, its])
	return out


## Goes into one of them, `head` its signature
func enter(space: String, head: String) -> void:
	_space = space
	_head = head
	_names.clear()
	# Its own node has the components it takes as they are: another's are a node's, or a query's, where it moves none
	var its := _generic.sub(head, "", true)
	for q in _query.search_all(its):
		if not q.get_string(1).contains("mut "):
			its = its.replace(q.get_string(), "")
	var words := Array(_word.search_all(its)).map(func(m: RegExMatch) -> String: return m.get_string())
	var classes := []
	for word: String in words:
		classes.append_array(_named(word))
	for called in _call.search_all(its):   # `Crate_push(` is one of Crate's
		var name := called.get_string(1)
		for i in range(1, name.length()):
			if name[i] == "_":
				classes.append_array(_named(name.substr(0, i)))
	own = PackedStringArray(classes if not classes.is_empty() else words)
	_declared(_query.sub(head, "_", true), 0)
	for q in _query.search_all(head):
		var row := {"deep": 0, "rows": [], "parts": {}}
		for part in q.get_string(1).split(", "):
			var said := part.trim_prefix("mut ").split(" ")
			var of := _named(said[1] if said[0] == "with" and said.size() == 2 else said[0])
			row.rows.append_array(of)
			if said[0] != "with" and said.size() == 2 and of.size() == 1:
				row.parts[said[1]] = of[0]
		_names[q.get_string(2)] = row


## Whether this is what it calls its own node
func is_own(said: String) -> bool:
	return said == "this" or said in ["me", "self"] and RegEx.create_from_string("\\bgiven \\(.*\\bEntity %s\\b" % said).search(_head) != null


## Takes in the variables of its next line, `deep` in
func read(line: String, deep: int) -> void:
	for name: String in _names.keys():
		if deep < _names[name].deep:
			_names.erase(name)
	_declared(line, deep)


func _declared(line: String, deep: int) -> void:
	for m in _declares.search_all(line):
		var type := m.get_string(1)
		var name := m.get_string(2)
		if type in WORDS:
			continue
		var after := line.substr(m.get_end())
		var its := {}
		var many := type.begins_with("List<")
		if after.begins_with(" in "):
			its = _each(_until(after.substr(4), ")"))
		elif after.begins_with(" = "):
			var value := _until(after.substr(3), ";")
			its = _is(value)
			many = many or not value.ends_with("]") and its.get("who", {}).get("fields", []).any(func(field: String) -> bool: return _fields[field].begins_with("List<"))
		var typed := _of_type(type)
		if its.is_empty() or typed.has("who") and not its.get("who", {}).has("fields") or _is_given(name, many):
			its = typed   # (which is what it is whatever it's given)
		if _names.has(name) and _names[name].deep < deep:
			its = {}   # (past this one the name is the outer one's again)
		_names[name] = {"deep": deep}.merged(its)
	for m in _tries.search_all(line) + _edits.search_all(line):
		_names[m.get_string(2)] = {"deep": deep}.merged(_of_type(m.get_string(1)))


## The nodes that may be the one `said` names here: {of: those of these classes, fields: those these "<Class>.<field>" are set to,
## body: whether any that has a body may, any: whether any at all may}
## ...`body`: it surely has one
func who(said: String, body := false) -> Dictionary:
	var its := _who(said)
	if not its.is_empty():
		return its
	if body or not _typed.has(said):
		return {"body": true} if body else {"any": true}
	var of: Array = _typed[said].keys()
	if "" in of:
		return {"any": true}
	return {"of": of.filter(func(type: String) -> bool: return type != "body"), "body": "body" in of}


func _who(said: String) -> Dictionary:
	while said.begins_with("(") and _closes(said, 0) == said.length() - 1:
		said = said.substr(1, said.length() - 2)
	if is_own(said):
		return {"of": Array(own)}
	if said.ends_with("]"):
		said = said.substr(0, _opens(said, said.length() - 1))
	if _names.has(said):
		return _names[said].get("who", {})
	var cast := _cast.search(said)
	if cast != null and _closes(said, cast.get_end() - 1) == said.length() - 1:
		return _of_type("Entity<%s>" % cast.get_string(1)).get("who", {})
	var at := said.rfind(".")
	var left := said.substr(0, maxi(at, 0))
	var name := said.substr(at + 1)
	if name == "entity" and not _names.get(left, {}).get("rows", []).is_empty():
		return {"of": _names[left].rows}
	var from := _component(left)
	if name == "other" and (from.begins_with("Box3D.") or from.begins_with("Box2D.")):   # what a body met
		return {"body": true}
	var type: String = _fields.get(from + "." + name, "")
	if _node.search(type) != null and not type.begins_with("Map<") and not _is_given(name, type.begins_with("List<")):
		return {"fields": [from + "." + name]}
	return _of_type(type).get("who", {})


# The class whose fields an expression has: a component's variable, another node's (`world.Get<Door>(x)`), or a query's row's
func _component(said: String) -> String:
	if _names.has(said):
		return _names[said].get("in", "")
	var gets := _gets.search(said)
	if gets != null and _closes(said, gets.get_end() - 1) == said.length() - 1:
		return _of_type(gets.get_string(1)).get("in", "")
	return _names.get(said.get_slice(".", 0), {}).get("parts", {}).get(said.get_slice(".", 1), "") if said.count(".") == 1 else ""


# What a variable set to this is
func _is(said: String) -> Dictionary:
	var its := _who(said)
	if not its.is_empty():
		return {"who": its}
	var from := _component(said)
	return {"in": from} if from != "" else {}


# ...one that is each of these in turn
func _each(said: String) -> Dictionary:
	if _names.get(said, {}).has("rows"):
		return {"rows": _names[said].rows, "parts": _names[said].parts}
	var its := _who(said)
	return {"who": its} if not its.is_empty() else {}


# ...and one of this type
func _of_type(type: String) -> Dictionary:
	var node := _node.search(type)
	if node != null:
		var of := _named(node.get_string(1))
		return {"who": {"of": of}} if not of.is_empty() else {}
	if type.begins_with("Box3D.") or type.begins_with("Box2D."):
		return {"in": type}
	var its := _named(type)
	return {"in": its[0]} if its.size() == 1 else {}


# The classes that may go by a name here, in the namespace the code is in and those that one is in
func _named(name: String) -> Array:
	var out := []
	var space := _space
	while space != "":
		if _classes.has(space + "." + name):
			out.append(space + "." + name)
		space = space.substr(0, maxi(space.rfind("."), 0))
	return out + ([name] if _classes.has(name) else [])


# Whether any code gives a variable or a field of this name something past where it's declared: sets it, or hands it to a function
# that may. `many`: a list, which a call on it may put another in
func _is_given(name: String, many: bool) -> bool:
	var key := name + ("[]" if many else "")
	if not _given.has(key):
		_given[key] = _places_of(name).any(func(at: int) -> bool: return _gives(at, at + name.length(), many))
	return _given[key]


# Where the code has this name. A few hundred are found quicker each by itself than where every word is
func _places_of(name: String) -> Array:
	if _places.is_empty() and _given.size() < 200:
		return RegEx.create_from_string("(?<!\\w)%s(?!\\w)" % name).search_all(_code).map(func(m: RegExMatch) -> int: return m.get_start())
	if _places.is_empty():
		var words := RegEx.create_from_string("\\w+")
		var start := 0
		for line in _code.split("\n"):
			for m in words.search_all(line):
				_places.get_or_add(m.get_string(), []).append(start + m.get_start())
			start += line.length() + 1
	return _places.get(name, [])


func _gives(from: int, to: int, many: bool) -> bool:
	while to < _code.length() and _code[to] == "[":
		many = false   # (one of it)
		to = _closes(_code, to) + 1
	var after := _code.substr(to, 60)
	var next := after.strip_edges(true, false)
	var start := _code.rfind("\n", from) + 1
	var before := _code.substr(start, from - start)
	if next.begins_with("=") and not next.begins_with("=="):
		var type := _type_before.search(before)
		return type == null or type.get_string(1) in WORDS
	var called := _call.search(after)
	if called != null and called.get_start() == 1 and after[0] == ".":
		return many and not called.get_string(1) in READS
	var holder := _holder.sub(before, "")   # without the `pusher.` of `pusher.other`
	if holder.ends_with(" in "):
		return holder.contains("foreach (mut ")
	if holder.ends_with("out ") or holder.ends_with("mut "):
		return true
	return (many or _swaps) and next.left(1) in [",", ")"] and (holder.ends_with("(") or holder.ends_with(", "))


# The part of a text up to the first of these outside of any brackets, all of it where there's none
static func _until(said: String, ends: String) -> String:
	var at := 0
	while at < said.length() and not said[at] in ends:
		at = (_closes(said, at) if said[at] in "([{" else at) + 1
	return said.substr(0, at)


# Where the bracket at a place ends: the text's end where it doesn't
static func _closes(said: String, at: int) -> int:
	var deep := 0
	for i in range(at, said.length()):
		deep += 1 if said[i] in "([{" else -1 if said[i] in ")]}" else 0
		if deep == 0:
			return i
	return said.length()


# ...and where the one that ends there begins
static func _opens(said: String, at: int) -> int:
	var deep := 0
	for i in range(at, -1, -1):
		deep += 1 if said[i] in ")]}" else -1 if said[i] in "([{" else 0
		if deep == 0:
			return i
	return 0


## What the call at a place in a line is on, `at` its dot: the `world.Get<Door>(x).leaf` of `world.Get<Door>(x).leaf.Destroy()`
static func before(line: String, at: int) -> String:
	var from := at
	while from > 0:
		var c := line[from - 1]
		if c in ")]":
			from = _opens(line, from - 1)
		elif c == ">":
			from = maxi(line.rfind("<", from - 1), 0)
		elif c == "." or c == "_" or c.is_valid_int() or c.to_lower() != c.to_upper():
			from -= 1
		else:
			break
	return line.substr(from, at - from)


## The first of a call's values, from where they begin
static func first(line: String, at: int) -> String:
	return _until(line.substr(at), ",)")
