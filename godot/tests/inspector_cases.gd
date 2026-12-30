## Lists and dictionaries set in the Inspector, as the build reads them of a scene and the lowering writes them
## (PurrLower._field_values). The scenes are made and checked as shapes_cases.gd's are. Run by purr_godot_lower.
extends "res://tests/pointed_cases.gd"


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_filled()
	_component()
	_nodes()
	_lowest()
	_infinite()
	print("%d of %d scenes with values set in the Inspector as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _filled() -> void:
	var s := _script("""class_name CaseShop
extends SimulatedIdentity

enum Kind { SLIME, BAT = 4, BOSS }

@export var costs: Dictionary[String, int]
@export var weights: Dictionary[Vector2i, float]
@export var kinds: Dictionary[Kind, Kind]
@export var stock: Dictionary[String, int] = {"axe": 2}
@export var tints: Dictionary[int, Color]
@export var wave: Array[Kind]
@export var rest: Array[Kind] = [Kind.BAT]
var seen := 0
""" + TICKS + "\tseen = costs.size() + weights.size() + kinds.size() + stock.size() + tints.size() + wave.size() + rest.size()\n")
	var shop := _node(Node3D.new(), "Shop", s, [])
	shop.costs.assign({"apple": 3, "a \"pear\"": 4})
	shop.weights.assign({Vector2i(1, 2): 1.5})
	shop.kinds.assign({4: 0, 5: 5})
	shop.stock.clear()
	shop.tints.assign({7: Color.RED})
	shop.wave.assign([0, 5])
	_case("dictionaries and lists of an enum, of every kind of key", _lower(_root([shop]), [s]), [
		"costs = [\"apple\": 3, \"a \\\"pear\\\"\": 4]", "weights = [int2(1, 2): 1.5]",
		"kinds = [CaseShop_Kind(4): CaseShop_Kind(0), CaseShop_Kind(5): CaseShop_Kind(5)]", "stock = []",
		"tints = [7: Color(1.0, 0.0, 0.0, 1.0)]", "wave = [CaseShop_Kind(0), CaseShop_Kind(5)]", "rest = [CaseShop_Kind(4)]"])


func _component() -> void:
	var s := _script("extends SimulatedComponent\n\n@export var loot: Dictionary[String, int]\nvar seen := 0" + TICKS + "\tseen = loot.size()\n")
	var chest := _script("extends SimulatedIdentity\n\nvar age := 0" + TICKS + "\tage += 1\n")
	var bag := _node(Node.new(), "Bag", s, [])
	bag.loot.assign({"gold": 5})
	_case("a component's dictionary", _lower(_root([_node(Node3D.new(), "Chest", chest, [bag])]), [s, chest]), ["loot = [\"gold\": 5]"])


func _nodes() -> void:
	var s := _script("class_name CaseHall\nextends SimulatedIdentity\n\n@export var doors: Dictionary[String, Node3D]\nvar seen := 0" + TICKS + "\tseen = doors.size()\n")
	var hall := _node(Node3D.new(), "Hall", s, [])
	var door := _node(Marker3D.new(), "Door", {}, [])
	hall.doors.assign({"north": door})
	_case("nodes in a dictionary are said, not lost", _lower(_root([hall, door]), [s]), [],
		["PGD0106 `doors` of CaseHall is a dictionary of nodes set in the Inspector, which the match can't fill. Export the nodes as an `Array` and fill the dictionary from it in simulated code."])
	hall = _node(Node3D.new(), "Hall", s, [])
	_case("...and an empty one is fine", _lower(_root([hall]), [s]), ["doors = []"])


# The lowest int, which a search for the highest score starts from: its bits, as Purr's `-2147483648` is a long
func _lowest() -> void:
	var s := _script("""class_name CaseScores
extends SimulatedIdentity

enum Rank { NONE, LAST = -2147483648 }

@export var best := 0
@export var rank: Rank
@export var cell: Vector2i
@export var all: Array[int]
var seen := 0
""" + TICKS + "\tseen = best + cell.x + all.size()\n")
	var board := _node(Node3D.new(), "Board", s, [])
	board.best = -2147483648
	board.rank = -2147483648
	board.cell = Vector2i(-2147483648, 3)
	board.all.assign([-2147483648, -2147483647])
	_case("the lowest int, alone, an enum's, in a Vector2i and in a list", _lower(_root([board]), [s]),
		["best = 0x80000000", "LAST = 0x80000000", "rank = CaseScores_Rank(0x80000000)", "cell = int2(0x80000000, 3)", "all = [0x80000000, -2147483647]"])


# Infinity, and a number over what a float holds: the largest float, as in a C# game
func _infinite() -> void:
	var s := _script("""class_name CaseReach
extends SimulatedIdentity

@export var reach := 1.0
@export var place: Vector3
var seen := 0.0
""" + TICKS + "\tseen = reach + place.x\n")
	var bow := _node(Node3D.new(), "Bow", s, [])
	bow.reach = 1e+39
	bow.place = Vector3(-INF, 0.0, 2.0)
	_case("infinity, alone and in a Vector3", _lower(_root([bow]), [s]), ["reach = 3.4028235E+38", "place = float3(-3.4028235E+38, 0.0, 2.0)"])
