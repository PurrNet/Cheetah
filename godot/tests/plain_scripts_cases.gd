## A plain node's script (`extends SimulatedIdentity`) on a physics body: refused where simulated code has the node's own
## place, which is the body's in the match (PurrLower._on_a_body), and fine where none does. Each
## case is a scene made here of Godot's nodes, walked and lowered as the build does its main scene. Run by purr_godot_lower.
extends SceneTree

const HEAD := "class_name %s\nextends %s\n\nvar hp := 3\n\nfunc _ready() -> void:\n\tSimulated.on(tick, _step)\n\n"

var failed := 0
var cases := 0


func _initialize() -> void:
	var moves := HEAD % ["PlainA", "SimulatedIdentity"] + "func _step(_delta: float) -> void:\n\thp += 1\n\tposition.x += 1.0\n"
	_case("a RigidBody3D whose plain script moves it", _node(RigidBody3D.new(), "Crate", "plain_a", moves), "plain_a:11 PGD0120 ",
		["Crate in res://arena.tscn, which has PlainA, is a RigidBody3D", "Make PlainA extend SimulatedRigidBody3D instead of SimulatedIdentity."])
	_case("a Node3D with the same script", _node(Node3D.new(), "Crate", "plain_a", moves), "")
	_case("a StaticBody3D, which no simulated base is for", _node(StaticBody3D.new(), "Wall", "plain_a", moves), "plain_a:11 PGD0120 ",
		["Change the node to an AnimatableBody3D and make PlainA extend SimulatedAnimatableBody3D."])
	var counts := HEAD % ["PlainB", "SimulatedIdentity"] + "func _step(_delta: float) -> void:\n\thp += 1\n"
	_case("a RigidBody3D whose plain script never has its place", _node(RigidBody3D.new(), "Crate", "plain_b", counts), "")
	var helped := HEAD % ["PlainC", "SimulatedIdentity"] + "func _step(_delta: float) -> void:\n\tnudge()\n\nfunc nudge() -> void:\n\trotation.y = 1.0\n"
	_case("the place in a function its tick calls", _node(Area3D.new(), "Zone", "plain_c", helped), "PGD0120 ", ["Make PlainC extend SimulatedArea3D"])
	var child := "class_name PlainD\nextends PlainA\n"
	_case("the place in the class it extends", _node(CharacterBody3D.new(), "Hero", "plain_d", child, [["plain_a", moves]]), "plain_a:11 PGD0120 ",
		["which has PlainD, is a CharacterBody3D", "Make PlainA extend SimulatedCharacterBody3D"])
	var flat := HEAD % ["PlainE", "SimulatedIdentity2D"] + "func _step(_delta: float) -> void:\n\trotation += 0.1\n"
	_case("a RigidBody2D", _node(RigidBody2D.new(), "Ball", "plain_e", flat), "plain_e:10 PGD0120 ", ["Make PlainE extend SimulatedRigidBody2D instead of SimulatedIdentity2D."])
	var asks := HEAD % ["PlainF", "SimulatedIdentity"] + "func _step(_delta: float) -> void:\n\tfor b: PlainB in Simulated.find_all(PlainB):\n\t\tb.scale = Vector3.ONE * 2.0\n"
	_case("another node's scale, set by this one's", _node(RigidBody3D.new(), "Crate", "plain_b", counts, [["plain_f", asks]]), "plain_f:11 PGD0120 ", ["which has PlainB, is a RigidBody3D"])
	var system := "class_name PlainSystem\nextends SimulatedSystem\n\nstatic func _ready() -> void:\n\tSimulated.on(Simulated.tick, _all)\n\nstatic func _all(b: PlainB) -> void:\n\tb.position.y += 0.1\n"
	_case("a system's, over its nodes", _node(RigidBody3D.new(), "Crate", "plain_b", counts, [["plain_system", system]]), "plain_system:8 PGD0120 ", ["which has PlainB, is a RigidBody3D"])
	var car := VehicleBody3D.new()
	car.name = "Car"
	var wheel := _node(VehicleWheel3D.new(), "FrontLeft", "plain_a", moves, [], car)
	_case("a car's wheel, which has no script of its own", wheel, "arena:0 PGD0120 ", ["Car/FrontLeft has the simulated script PlainA, and a car's wheel has none", "in a SimulatedComponent under the wheel."])
	_case("a joint", _node(PinJoint3D.new(), "Hook", "plain_b", counts), "arena:0 PGD0120 ", ["Hook has the simulated script PlainB, and a joint has none", "the script of a body it joins."])
	_case("a 2D joint", _node(PinJoint2D.new(), "Hook", "plain_e", flat), "arena:0 PGD0120 ", ["Hook has the simulated script PlainE, and a joint has none"])
	_made(moves)
	print("%d of %d plain scripts on bodies as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# A node of the scene with its script, `more` scripts beside it: [the node, the scripts for PurrLower]
# `under`: a node above it. The file the node has is only its base: Godot knows none of the classes made here
func _node(node: Node, called: String, file: String, text: String, more := [], under: Node = null) -> Array:
	var scripts := []
	for m: Array in more + [[file, text]]:
		scripts.append({"path": _write(m[0], "extends SimulatedIdentity2D\n" if node is Node2D else "extends SimulatedIdentity\n"), "text": m[1]})
	node.name = called
	node.set_script(load(scripts.back().path))
	var root: Node = Node2D.new() if node is Node2D else Node3D.new()
	if under != null:
		under.add_child(node)
	root.add_child(under if under != null else node)
	return [node, scripts]


func _write(file: String, text: String) -> String:
	var path := "res://tests/%s.gd" % file
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
	return path


# What the build says of a scene: `want` is "<script>:<line> <code> " of the one problem it has, "" for none
func _case(name: String, made: Array, want: String, says := []) -> void:
	var root: Node = made[0]
	while root.get_parent() != null:
		root = root.get_parent()
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s: Dictionary in made[1]:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.lower(made[1], scene, {}, "Test")
	root.free()
	_held(name, lower, want, says)


func _held(name: String, lower: PurrLower, want: String, says: Array) -> void:
	cases += 1
	var said := lower.errors.map(func(e: Dictionary) -> String: return "%s:%d %s %s" % [e.file.get_file().get_basename(), e.line, e.code, e.message])
	if said.size() == (0 if want == "" else 1) and (want == "" or (want in said[0] and says.all(func(s: String) -> bool: return s in said[0]))):
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s: wanted `%s` %s, and the build said\n    %s" % [name, want, says, "\n    ".join(said)])


# A scene code instantiates, whose root is the body
func _made(moves: String) -> void:
	var crate := RigidBody3D.new()
	crate.name = "Crate"
	crate.set_script(load(_write("plain_a", "extends SimulatedIdentity\n")))
	var packed := PackedScene.new()
	packed.pack(crate)
	ResourceSaver.save(packed, "res://tests/plain_crate.tscn")
	crate.free()
	var maker := "extends SimulatedIdentity\n\nfunc _ready() -> void:\n\tSimulated.on(tick, _step)\n\nfunc _step(_delta: float) -> void:\n\tvar made := preload(\"res://tests/plain_crate.tscn\").instantiate() as PlainA\n\tadd_sibling(made)\n"
	_case("the root of a scene code instantiates", _node(Node3D.new(), "Maker", "plain_maker", maker, [["plain_a", moves]]), "plain_a:11 PGD0120 ",
		["the root in res://tests/plain_crate.tscn, which has PlainA, is a RigidBody3D"])
