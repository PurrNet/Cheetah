## Another node of the scene, named by its path in simulated code: `@onready var door: Door = $"../Door"`, `%Door`,
## `get_node("../Door")` where it's used, and `get_tree().current_scene.get_node("Door")`, which a node that code made reaches
## the scene's by. Any node with a place will do, one with no script too.
## A path from the code's own node is a field of its class that the build fills, as the Inspector fills an exported one; one
## from the scene's root is in the singleton GodotReached, which each scene's fill sets. While the build reads a scene, Godot
## itself says what each path names there (reach), so a path means what it does in Godot.
## `ctx` is a PurrLowerCtx and `lower` its PurrLower, neither named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrLowerNode
extends RefCounted

const CODE := "PGD0209"
## The name of the field made for a node that code names where it uses it, with its number in the class after
const FIELD := "godot_node_"
## What the match has of the nodes found from the scene's root
const REACHED := "GodotReached"

static var _asked := {}   # a script's text: what `asked` says of it


## The paths a script's text has nodes by: {own (from its own node), scene (from the scene's root)}. Those only local code
## names too: which are the match's, the lowering says (`named`)
static func asked(script: Script) -> Dictionary:
	var own := {}
	var scene := {}
	while script != null:
		var its := asked_in(script.source_code)
		own.merge(its.own)
		scene.merge(its.scene)
		script = script.get_base_script()
	return {"own": own, "scene": scene}


static func asked_in(text: String) -> Dictionary:
	if not (text.contains("$") or text.contains("%") or text.contains("get_node")):
		return {"own": {}, "scene": {}}
	if _asked.has(text):
		return _asked[text]
	var own := {}
	var scene := {}
	for met in RegEx.create_from_string("\\$(?:\"([^\"\\n]*)\"|'([^'\\n]*)'|((?:\\.\\.?/|%?\\w+/?)+))").search_all(text):
		own[met.get_string(1) + met.get_string(2) + met.get_string(3)] = true
	for met in RegEx.create_from_string("%(?:\"([^\"\\n]*)\"|(\\w+(?:/\\w+)*))").search_all(text):
		own["%" + met.get_string(1) + met.get_string(2)] = true
	for met in RegEx.create_from_string("((?:get_parent\\(\\)\\s*\\.\\s*)*)(current_scene\\s*\\.\\s*|get_current_scene\\(\\)\\s*\\.\\s*)?get_node(?:_or_null)?\\(\\s*[&^]?[\"']([^\"'\\n]*)[\"']").search_all(text):
		if met.get_string(2) != "":
			scene[met.get_string(3)] = true
		else:
			own["../".repeat(met.get_string(1).count("get_parent")) + met.get_string(3)] = true
	_asked[text] = {"own": own, "scene": scene}
	return _asked[text]


## The node that `path` names from `from` in a scene the build made to read, as Godot finds it: {is (its class), place (whether
## the match can have it), to (the path from `root` of the node it's an entity by), part (whether it's a SimulatedComponent)}.
## {} where there's none
static func reach(root: Node, from: Node, path: String) -> Dictionary:
	if path == "" or path.begins_with("/"):   # (an absolute path needs the tree, which the scene isn't in)
		return {}
	var found := from.get_node_or_null(NodePath(path))
	if found == null or (found != root and not root.is_ancestor_of(found)):
		return {}
	var script := found.get_script() as Script
	var part := false
	var base := script
	while base != null:
		part = part or base.get_global_name() == "SimulatedComponent"
		base = base.get_base_script()
	var on := found.get_parent() if part and found != root else found
	return {"is": PurrSchema.class_of(script) if script != null else found.get_class(), "native": found.get_class(), "part": part, "to": str(root.get_path_to(on)),
		"place": (on is Node3D or on is Node2D) and not (on is Joint3D or on is Joint2D or on is CollisionPolygon3D)}


## Each path of a script on `node`, by what it names there
static func reached(root: Node, node: Node) -> Dictionary:
	var script := node.get_script() as Script
	var out := {}
	if script != null and script.is_class("GDScript"):
		for path: String in asked(script).own:
			out[path] = reach(root, node, path)
	return out


## A path that an expression finds a node by: {path, from ("": the code's own node, "scene": the scene's root), maybe (whether
## finding none is right), said}. {} for anything else; `worked_out` in place of `path` for one that isn't written there
static func path_of(e: Dictionary) -> Dictionary:
	while e.k == "paren":
		e = e.e
	if e.k == "scene_node":
		return {"path": e.path, "from": "", "maybe": false, "said": e.text}
	if e.k != "call":
		return {}
	var name: String = e.callee.get("id", "") if e.callee.k == "name" else e.callee.get("name", "") if e.callee.k == "attr" else ""
	if not name in ["get_node", "get_node_or_null"]:
		return {}
	var up := ""
	var from := ""
	if e.callee.k == "attr":
		var on: Dictionary = e.callee.obj
		if PurrLowerMade.tree_of(on) == "current_scene":
			from = "scene"
		else:
			while on.k == "call" and on.args.is_empty() and (on.callee.k == "name" and on.callee.id == "get_parent" or on.callee.k == "attr" and on.callee.name == "get_parent"):
				up += "../"
				on = on.callee.obj if on.callee.k == "attr" else {"k": "name", "id": "self"}
			if on.k != "name" or on.id != "self":
				return {"other": true, "from": "", "maybe": false, "said": name}
	var maybe := name == "get_node_or_null"
	if e.args.size() != 1 or e.args[0].k != "str":
		return {"worked_out": true, "from": from, "maybe": maybe, "said": name}
	var path: String = e.args[0].text
	return {"path": up + path, "from": from, "maybe": maybe, "said": "%s%s(\"%s\")" % ["get_tree().current_scene." if from != "" else "get_parent().".repeat(up.length() / 3), name, path]}


## The node an expression finds by its path, as [text, type]: [] for any other expression
static func found(ctx: RefCounted, e: Dictionary) -> Array:
	var at := path_of(e)
	if at.is_empty():
		return []
	var lower: RefCounted = ctx.lower
	if at.has("other"):
		ctx.err(e, CODE, "`%s` finds a node from this script's own node, or from `get_tree().current_scene`. Write the whole path from there: `$\"../Door/Handle\"`. Or have the other node's script hold it in a field, and read that." % at.said)
		return ["", ""]
	if at.has("worked_out"):
		ctx.err(e, CODE, "`%s` needs its path written there, as in `%s(\"Door\")`: the build finds the node. To choose one as the game runs, hold them in a field: `@onready var doors: Array[Door] = [$Door1, $Door2]`." % [at.said, at.said])
		return ["", ""]
	if at.path == "" or at.path.begins_with("/"):
		ctx.err(e, CODE, "`%s` starts from the tree's root, which the match doesn't have. Start from the scene's: `get_tree().current_scene.get_node(\"Door\")`." % at.said)
		return ["", ""]
	if at.from == "" and ctx.info.is_empty():
		ctx.err(e, CODE, "`%s` starts from a node, and this code runs for none. Start from the scene's root, `get_tree().current_scene.get_node(\"Door\")`, or take the node as a parameter." % at.said, at.said)
		return ["", ""]
	var kinds: Array = lower.node_finder.call(ctx.info.get("file", ""), at.path, at.from == "scene") if lower.node_finder.is_valid() else []
	var some := kinds.filter(func(one: Dictionary) -> bool: return not one.is_empty())
	if lower.node_finder.is_valid() and some.is_empty() and (at.from == "scene" or not kinds.is_empty()):
		ctx.err(e, CODE, none_said(at, kinds.is_empty() or at.from == "scene"), at.said)
		return ["", ""]
	if not some.is_empty() and some.all(func(one: Dictionary) -> bool: return not one.place):
		ctx.err(e, CODE, no_place(at.said, some[0].is), at.said)
		return ["", ""]
	var type := "Entity"
	if not some.is_empty() and some.all(func(one: Dictionary) -> bool: return one.is == some[0].is):
		type = "Entity:" + some[0].is if lower._classes.has(some[0].is) else lower._ctx_type(some[0].is)
		if not type.begins_with("Entity"):
			type = "Entity"
	if at.from == "scene":
		lower.reached_from_scene[at.path] = true
		ctx.needs.statics[REACHED] = maxi(ctx.needs.statics.get(REACHED, 0), 1)
		return ["%s.%s" % [lower._statics_name(REACHED), slot(at.path)], type]
	var fields: Dictionary = ctx.info.fields
	var name := ""
	for field: String in fields:
		if field.begins_with(FIELD) and fields[field].nodes == [at.path]:
			name = field
	if name == "":
		name = FIELD + str(fields.values().filter(func(f: Dictionary) -> bool: return f.name.begins_with(FIELD)).size())
		fields[name] = {"k": "var", "name": name, "type": type.trim_prefix("Entity:") if type != "Entity" else "Node", "value": null, "line": e.line, "col": e.col, "export": false,
			"nodes": [at.path], "maybe": true, "made": true, "file": lower._file, "said": at.said}
		lower.node_fields.get_or_add(ctx.info.name, []).append(name)
	fields[name].maybe = fields[name].maybe and at.maybe
	return ctx.expr({"k": "name", "id": name, "own": true, "line": e.line, "col": e.col})


## What a line of this machine's code finds a node with, where `at` is the `=` before it and nothing comes after: "" for any other
static func assigned_at(tokens: Array, at: int) -> String:
	if at >= tokens.size() or tokens[at].text != "=":
		return ""
	var text := ""
	for i: int in range(at + 1, tokens.size()):
		if tokens[i].k in ["newline", "indent", "dedent"]:
			break
		text += "\"%s\"" % tokens[i].text if tokens[i].k == "str" else tokens[i].text
	return text if RegEx.create_from_string("^(\\$|%|(get_parent\\(\\)\\.|get_tree\\(\\)\\.current_scene\\.)*get_node(_or_null)?\\()[^()]*\\)?$").search(text) != null else ""


## GodotReached's field for a path from the scene's root: what a name can't have by its number (a C# game's too: ReachedSlot)
static func slot(path: String) -> String:
	var out := "at_"
	for i in path.length():
		var c := path.unicode_at(i)
		out += path[i] if c >= 48 and c <= 57 or c >= 65 and c <= 90 or c >= 97 and c <= 122 else "__" if c == 95 else "_%x_" % c
	return out


static func none_said(at: Dictionary, from_scene: bool) -> String:
	if from_scene:
		return "No scene of the match has a node at `%s`. Write its path from the scene's root, as the Scene dock shows it." % at.said
	return "`%s` names no node from this script's own. Write its path from there. A node that code makes isn't in the scene when it's read: find the scene's with `get_tree().current_scene.get_node(\"%s\")`." % [at.said, at.path.get_file().trim_prefix("%")]


static func no_place(said: String, cls: String) -> String:
	return "`%s` is a %s, which has no place, so the match doesn't have it. Use it in `Simulated.view(func(): ...)` or `_process`." % [said, cls]


## Gives each field that says which node it holds by its path (the parser's `nodes`) that node, in what the build read of a scene:
## the field's links, as an exported one has them. `root`: what they're under, where it isn't one of them
static func link(lower: RefCounted, nodes: Array, file: String, root := {}) -> void:
	for n: Dictionary in ([root] if not root.is_empty() else []) + nodes:
		if n.has("from_scene") and n.from_scene.any(func(path: String) -> bool: return lower.reached_from_scene.has(path)):
			n["sought"] = true
		for holder: Dictionary in [n] + n.get("components", []):
			for cls: String in lower._classes.get(holder.get("class", ""), {}).get("chain", []):
				var fields: Dictionary = lower._classes[cls].fields
				for name: String in fields:
					if fields[name].has("nodes"):
						_fill(lower, holder, fields[name], name, cls, file)


static func _fill(lower: RefCounted, holder: Dictionary, field: Dictionary, name: String, cls: String, file: String) -> void:
	var held := []
	var type: String = field.type.trim_prefix("Array[").trim_suffix("]")
	for path: String in field.nodes:
		var to: Dictionary = holder.get("reach", {}).get(path, {})
		var said: String = field.get("said", path if path.begins_with("%") else "$" + path if RegEx.create_from_string("^[\\w./%]+$").search(path) != null else "$\"%s\"" % path)
		var problem := ""
		if to.is_empty():
			var from: String = holder.get("path", ".")
			problem = "`%s` names no node in %s from %s. %s" % [said, file, "its root" if from == "." else from,
				"A scene that code makes has only its own nodes. Find the opened scene's with `get_tree().current_scene.get_node(\"%s\")`." % path.get_file().trim_prefix("%") if path.begins_with("..") and from == "."
				else "Write its path from there, or use `get_node_or_null(\"%s\")` where a scene may have none." % path]
			if field.get("maybe", false):
				lower.unmet.get_or_add([cls, name], [field, problem])
				held.append("")
				continue
		elif not to.place:
			problem = no_place(said, to.is)
		elif not field.get("made", false) and not _is(lower, to, type):
			problem = "`%s` of %s is a %s, and `%s` is a %s." % [name, cls, type, said, to.is]
		if problem != "":
			var was: String = lower._file
			lower._file = field.get("file", lower._classes[cls].file)
			lower._error(field.line, field.col, CODE, problem)
			lower._file = was
			return
		held.append(to.to)
		lower.unmet[[cls, name]] = []
	if held.all(func(path: String) -> bool: return path == ""):
		return
	holder.get_or_add("links", {})[name] = held if field.type.begins_with("Array") else held[0]


# Whether a node is a `type`, as its variable says
static func _is(lower: RefCounted, node: Dictionary, type: String) -> bool:
	if node.is == type or ClassDB.class_exists(type) and ClassDB.is_parent_class(node.native, type):
		return true
	if lower._classes.has(node.is):
		return type in lower._classes[node.is].chain or lower._classes[node.is].base == type
	return not ClassDB.class_exists(type) and not lower._classes.has(type)   # (what the type is, its own line says)


## The type of a field whose line says none, `@onready var door := $Door`: what its scenes have there
static func settle_types(lower: RefCounted, parsed: Array) -> void:
	var names := {}
	for c: Dictionary in parsed:
		names[c.name] = true
	for c: Dictionary in parsed:
		for f: Dictionary in c.fields:
			if not f.get("untyped", false):
				continue
			var some := []
			if lower.node_finder.is_valid():
				for path: String in f.nodes:
					some.append_array(lower.node_finder.call(c.file, path, false).filter(func(one: Dictionary) -> bool: return not one.is_empty()))
			var its: String = some[0].is if not some.is_empty() and some.all(func(one: Dictionary) -> bool: return one.is == some[0].is) else ""
			if names.has(its) or its in lower.NODE_TYPES:
				f.type = f.type.replace("Node", its)


## The fields made as the code was lowered, in their classes' components. `ends`: the line of the Purr each closes at
static func declare(lower: RefCounted, ends: Dictionary) -> void:
	_unused(lower)
	var classes: Array = lower.node_fields.keys()
	classes.sort_custom(func(a: String, b: String) -> bool: return ends[a] > ends[b])   # (the last first, so the others' stay)
	for cls: String in classes:
		var names: Array = lower.node_fields[cls].duplicate()
		names.reverse()   # (each goes over the one before)
		for name: String in names:
			var f: Dictionary = lower._classes[cls].fields[name]
			lower._out.insert(ends[cls], "    Entity %s; // %s" % [name, f.said])
			lower._from.insert(ends[cls], {"file": f.file, "line": f.line})


# Takes away what only code that turned out to be this machine's named (PurrLowerSides): the match has none of it
static func _unused(lower: RefCounted) -> void:
	for path: String in lower.reached_from_scene.keys():
		if not _uses(lower, slot(path), []):
			lower.reached_from_scene.erase(path)
	for cls: String in lower.node_fields.keys():
		var files: Array = lower._classes[cls].chain.map(func(of: String) -> String: return lower._classes.get(of, {}).get("file", ""))
		for name: String in lower.node_fields[cls].duplicate():
			if not _uses(lower, name, files):
				lower.node_fields[cls].erase(name)
				lower._classes[cls].fields.erase(name)


# Whether a line of the Purr has a field of this name: any, or one written from one of `files`
static func _uses(lower: RefCounted, name: String, files: Array) -> bool:
	var word := RegEx.create_from_string("\\.%s\\b" % name)
	for i: int in lower._out.size():
		if lower._out[i].contains(name) and (files.is_empty() or str(lower._from[i].get("file", "")) in files) and word.search(lower._out[i]) != null:
			return true
	return false


## The singleton with the nodes found from the scene's root, and what a scene's fill starts with: it has none of them yet
static func singleton(lower: RefCounted) -> String:
	return "\nsingleton %s // The nodes of the scene the match has that code finds from its root\n{\n%s\n}" % [REACHED,
		"\n".join(lower.reached_from_scene.keys().map(func(path: String) -> String: return "    Entity %s; // %s" % [slot(path), path.c_escape()]))]


static func begin(lower: RefCounted) -> Array:
	return lower.reached_from_scene.keys().map(func(path: String) -> String: return "reached.%s = default;" % slot(path))


## The lines that put a scene's node there, `name` its variable
static func put(lower: RefCounted, n: Dictionary, name: String) -> Array:
	return n.get("from_scene", []).filter(func(path: String) -> bool: return lower.reached_from_scene.has(path)).map(
		func(path: String) -> String: return "reached.%s = %s;" % [slot(path), name])
