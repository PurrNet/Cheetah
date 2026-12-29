## What a file of cases/godot/<2d or 3d>/ extends (cases_2d.gd, cases_3d.gd): it makes scenarios in `cases()`, each a
## scene of nodes as the editor would make them, with scripts from its folder's scripts/. Godot saves each as a .tscn, and
## that file is what both the engine and the match play.
extends RefCounted

## Ticks a second, Godot's own
const RATE := 60

var made: Array[Dictionary] = []   # {name, says, ticks, watch, allow, unit, reads, root}
var folder := ""                   # "2d" or "3d", before each scenario's name
var root: Node                     # the scene of the scenario being made


func cases() -> void:
	pass


## Begins a scenario: what's added next is in its scene. `says` is what happens in it, in a sentence. `allow` is what this
## one allows of a kind of value where that isn't what its folder's scenarios do, like {"place": {"within": 0.2}}
func scenario(name: String, seconds: float, says: String, allow := {}) -> void:
	root = _root()
	root.name = "Main"
	var allowed := _allowed()
	for kind: String in allow:
		allowed[kind] = allowed.get(kind, {}).merged(allow[kind], true)
	made.append({"name": folder + "/" + name, "says": says, "ticks": roundi(seconds * RATE), "watch": {}, "allow": allowed,
		"unit": _unit(), "reads": {}, "root": root})


## Adds a node to the scene, under `under` where it isn't the scene's root, and gives it back
func add(node: Node, name: String, under: Node = null) -> Node:
	node.name = name
	(under if under != null else root).add_child(node)
	assert(String(node.name) == name, "%s: two nodes are named %s" % [made.back().name, name])
	return node


## Gives a node a script of the folder's scripts/, and its exported values as the Inspector would have them
func script(node: Node, file: String, values := {}) -> Node:
	node.set_script(load("res://scripts/%s.gd" % file))
	for field: String in values:
		assert(field in node, "scripts/%s.gd has no %s" % [file, field])
		node.set(field, values[field])
	return node


## What the trace has of a node each tick: "place", "turn" and "size" of a node (in the world), and the variables of its
## script by their names, which are flags, numbers, counts or words by their type. `kind` names another for a variable
func watch(node: Node, what: String, kind := "") -> void:
	var now: Dictionary = made.back()
	for one in what.split(" ", false):
		var value := "%s %s" % [node.name, one]
		assert(one in ["place", "turn", "size"] or one in node, "%s has no %s to watch" % [node.name, one])
		now.watch[value] = one if one in ["place", "turn", "size"] else (kind if kind != "" else _kind_of(node.get(one)))
		now.reads[value] = [str(root.get_path_to(node)), one]


## ...and of a bone of a Skeleton3D: its pose's place, turn and size, by its name
func watch_bone(skeleton: Skeleton3D, bone: String, what: String) -> void:
	var now: Dictionary = made.back()
	for one in what.split(" ", false):
		now.watch["%s %s" % [bone, one]] = one
		now.reads["%s %s" % [bone, one]] = [str(root.get_path_to(skeleton)), one, bone]


static func _kind_of(value: Variant) -> String:
	match typeof(value):
		TYPE_BOOL: return "flag"
		TYPE_INT: return "count"
		TYPE_STRING, TYPE_STRING_NAME: return "word"
	return "number"


func _root() -> Node:
	return null


func _allowed() -> Dictionary:
	return {}


func _unit() -> String:
	return ""
