## Nodes that simulated code finds by their paths, as the build reads them of a scene and the lowering writes them
## (PurrLowerNode): which are in the match, where each is held, and what is said of a path that names none. The scenes are made
## and checked as shapes_cases.gd's are. What they do when played is tests/paths. Run by purr_godot_lower.
extends "res://tests/pointed_cases.gd"

const DOOR := "class_name CaseDoor%d\nextends SimulatedIdentity\n\nvar open := false\n"


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_ways()
	_shown()
	_from_root()
	_none()
	_wrong_type()
	_no_place_of()
	_helpers()
	_components()
	_in_ready()
	print("%d of %d scenes of nodes found by their paths as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# As PurrBuild.lower_project lowers, of this scene alone
func _lower(root: Node, scripts: Array) -> PurrLower:
	var build := PurrBuild.new()
	var simulated := {}
	for s: Dictionary in scripts:
		simulated[s.path] = "component" if s.text.contains("extends SimulatedComponent") else true
		build._from_scene.merge(PurrLowerNode.asked_in(s.text).scene)
	var scene := []
	build._walk(root, root, simulated, scene)
	build._from_root(root, scene)
	var lower := PurrLower.new()
	lower.node_finder = func(script: String, path: String, from_scene: bool) -> Array:
		if from_scene:
			return [PurrLowerNode.reach(root, root, path)]
		return ([root] + root.find_children("*", "", true, false)).filter(func(n: Node) -> bool: return n.get_script() != null and n.get_script().resource_path == script).map(
			func(n: Node) -> Dictionary: return PurrLowerNode.reached(root, n).get(path, {}))
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _door() -> Dictionary:
	return _script(DOOR % cases)


func _class_of(s: Dictionary) -> String:
	return s.text.get_slice("\n", 0).get_slice(" ", 1)


func _ways() -> void:
	var d := _door()
	var s := _script("extends SimulatedIdentity\n\n@onready var door: Node3D = $\"../Door\"\n@onready var same := $\"../Door\"\n@onready var spot: Marker3D = %Spot\n@onready var both: Array[Node3D] = [$\"../Door\", %Spot]" + TICKS
		+ "\tsame.open = true\n\tdoor.position.x += 1.0\n\t$\"../Door\".open = true\n\tget_node(\"../Door\").open = true\n\tget_parent().get_node(\"Door\").open = true\n\tposition = spot.position + both[1].position + $Tip.global_position\n")
	var root := _root([_node(Node3D.new(), "Lever", s, [_node(Marker3D.new(), "Tip", {}, [])]), _node(Node3D.new(), "Door", d, []), _node(Marker3D.new(), "Spot", {}, []), _node(Node3D.new(), "Other", {}, [])])
	root.get_node("Lever").owner = root
	root.get_node("Spot").owner = root
	root.get_node("Spot").unique_name_in_owner = true
	_case("a node is named by its path as a field, a list and where it's used", _lower(root, [s, d]), [
		"door = node_2", "same = node_2", "spot = node_3", "both = [node_2, node_3]", "godot_node_0 = node_2", "godot_node_1 = node_1"], [], ["// Other", "godot_node_2"])


func _shown() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar at := 0.0" + TICKS + "\tat += 1.0\n\n\nfunc _process(_delta: float) -> void:\n\t$Mesh.visible = true\n")
	_case("one only this machine's code names isn't in the match", _lower(_root([_node(Node3D.new(), "Lever", s, [_node(MeshInstance3D.new(), "Mesh", {}, [])])]), [s]), [], [], ["Lever/Mesh", "godot_node_"])
	var uses := _script("extends SimulatedIdentity\n" + TICKS + "\t$Mesh.visible = true\n")
	_case("...and what it shows is said in simulated code", _lower(_root([_node(Node3D.new(), "Lever", uses, [_node(MeshInstance3D.new(), "Mesh", {}, [])])]), [uses]), [],
		["PGD0060 `$Mesh.visible` is what this machine shows, so simulated code can't use it. Use it in `Simulated.view(func(): ...)` or `_process`."])


func _from_root() -> void:
	var d := _door()
	var s := _script("extends SimulatedIdentity\n\nvar door: Node3D\n\n#@on(spawned)\nfunc _came() -> void:\n\tdoor = get_tree().current_scene.get_node(\"Door\")\n\tposition = get_tree().current_scene.get_node(\"Spots/Mark_1\").global_position\n")
	_case("a path from the scene's root is the scene's to fill", _lower(_root([_node(Node3D.new(), "Hero", s, []), _node(Node3D.new(), "Door", d, []),
		_node(Node3D.new(), "Spots", {}, [_node(Marker3D.new(), "Mark_1", {}, [])])]), [s, d]), ["reached.at_Door = default;", "reached.at_Door = node_1;", "reached.at_Spots_2f_Mark__1 = node_2;",
		"door = godotReached.at_Door;"])
	var none := _script("extends SimulatedIdentity\n\n#@on(spawned)\nfunc _came() -> void:\n\tposition = get_tree().current_scene.get_node(\"Nobody\").global_position\n")
	_case("...and one that no scene has is said", _lower(_root([_node(Node3D.new(), "Hero", none, [])]), [none]), [], [
		":5 PGD0209 No scene of the match has a node at `get_tree().current_scene.get_node(\"Nobody\")`. Write its path from the scene's root"])


func _none() -> void:
	var s := _script("extends SimulatedIdentity\n\n@onready var spot: Node3D = $Spto" + TICKS + "\tposition = spot.position\n")
	_case("a path that names none is said", _lower(_root([_node(Node3D.new(), "Lever", s, [_node(Marker3D.new(), "Spot", {}, [])])]), [s]), [], [
		":3 PGD0209 `$Spto` names no node in "])
	var two := _script("extends SimulatedIdentity\n" + TICKS + "\tif get_node_or_null(\"Spot\") != null:\n\t\tposition.x += 1.0\n")
	_case("`get_node_or_null` may find none on one node, where another has it", _lower(_root([_node(Node3D.new(), "A", two, [_node(Marker3D.new(), "Spot", {}, [])]), _node(Node3D.new(), "B", two, [])]), [two]),
		["godot_node_0 = node_1"])
	var sure := _script(two.text.replace("get_node_or_null", "get_node"))
	_case("...and `get_node` says which has none", _lower(_root([_node(Node3D.new(), "A", sure, [_node(Marker3D.new(), "Spot", {}, [])]), _node(Node3D.new(), "B", sure, [])]), [sure]), [], [
		"PGD0209 `get_node(\"Spot\")` names no node in "])


func _wrong_type() -> void:
	var body := _script("extends SimulatedIdentity\n\n@onready var spot: StaticBody3D = $Spot" + TICKS + "\tposition = spot.position\n")
	_case("a path to a node of another type is said", _lower(_root([_node(Node3D.new(), "Lever", body, [_node(Marker3D.new(), "Spot", {}, [])])]), [body]), [], [
		":3 PGD0209 `spot` of "])


func _no_place_of() -> void:
	var s := _script("extends SimulatedIdentity\n" + TICKS + "\t$Name.text = \"x\"\n")
	_case("a node with no place is said", _lower(_root([_node(Node3D.new(), "Lever", s, [_node(Label.new(), "Name", {}, [])])]), [s]), [], [
		"PGD0209 `$Name` is a Label, which has no place, so the match doesn't have it. Use it in `Simulated.view(func(): ...)` or `_process`."])


func _helpers() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar at := 0.0" + TICKS + "\tat += 1.0\n\n\nfunc flash() -> void:\n\t$Mesh.visible = true\n\t$Tip.position = Vector3.ZERO\n\n\nfunc _process(_delta: float) -> void:\n\tflash()\n")
	_case("a helper of this machine's brings nothing in", _lower(_root([_node(Node3D.new(), "Lever", s, [_node(MeshInstance3D.new(), "Mesh", {}, []), _node(Marker3D.new(), "Tip", {}, [])])]), [s]),
		[], [], ["godot_node_", "Lever/Mesh", "Lever/Tip"])


func _components() -> void:
	var part := _script("class_name CasePart%d\nextends SimulatedComponent\n\nvar keys := 2\n" % cases)
	var s := _script("extends SimulatedIdentity\n" + TICKS + "\t$\"../Door/Lock\".keys -= 1\n")
	_case("a component is found by its node's path", _lower(_root([_node(Node3D.new(), "Lever", s, []), _node(Node3D.new(), "Door", {}, [_node(Node.new(), "Lock", part, [])])]), [s, part]),
		["godot_node_0 = node_1", "%s>(" % _class_of(part)])
	var inner := _script("extends SimulatedComponent\n\nvar at := Vector3.ZERO" + TICKS + "\tat = $\"../Tip\".global_position\n")
	var own := _script("extends SimulatedIdentity\n\nvar age := 0" + TICKS + "\tage += 1\n")
	_case("...and finds others from its own", _lower(_root([_node(Node3D.new(), "Lever", own, [_node(Node.new(), "Part", inner, []), _node(Marker3D.new(), "Tip", {}, [])])]), [own, inner]), ["godot_node_0 = node_1"])


func _in_ready() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar spot: Node3D\nvar far: Node3D\n" + TICKS + "\tposition = spot.position\n\n\nfunc _ready() -> void:\n\tspot = $\"Spot\"\n\tspot = get_node(\"Spot\")\n\tfar = get_tree().current_scene.get_node(\"Far\")\n\tfar = null\n")
	_case("a match's field that `_ready` finds a node for is told where it goes", _lower(_root([_node(Node3D.new(), "Lever", s, [_node(Marker3D.new(), "Spot", {}, [])]), _node(Node3D.new(), "Far", {}, [])]), [s]), [], [
		"PGD0099 `spot` is the match's, so this machine's code can't set it. Find the node where the field is declared: `@onready var spot: Node3D = $\"Spot\"`.", "`@onready var spot: Node3D = get_node(\"Spot\")`.",
		"PGD0099 `far` is the match's, so this machine's code can't set it. Move this line to a function with `#@on(spawned)` above it.", "PGD0099 Change `far` in a simulated handler"])
