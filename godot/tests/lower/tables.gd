class_name Shop
extends SimulatedIdentity
# Constant dictionaries and text, and fields that start filled, each answer added to `said`. tables.answers has them, and
# is held to both sides as data.gd's are

enum Tier { WOOD, IRON = 3 }

const COSTS: Dictionary[int, int] = {1: 50, 2: 75, 7: 120}
const WEIGHTS := {"axe": 1.5, "bow": 2}
const NAMES: Array[String] = ["axe", "bow", "sword"]
const HINTS := ["left", "right"]
const SPOTS: Dictionary[Vector2i, int] = {Vector2i(1, 2): 4, Vector2i.ZERO: 9}
const HARD := {Tier.WOOD: 1, Tier.IRON: 6}
const _KEPT := {5: 25}

static var sold: Dictionary[int, int] = {1: 1}

var said: Array[int] = []
var stock: Dictionary[String, int] = {"axe": 3, "bow": 1}
var tier := Tier.IRON


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	said.append(COSTS[1] + Shop.COSTS[7])
	said.append(COSTS.get(9, -1))
	said.append(COSTS.size())
	said.append(1 if COSTS.has(2) else 0)
	for id in COSTS:
		said.append(id * 1000 + COSTS[id])
	said.append(int(WEIGHTS["axe"] * 10.0) + int(WEIGHTS["bow"]))
	for name in NAMES:
		said.append(name.length())
	said.append(NAMES.find("sword"))
	said.append(1 if HINTS[1] == "right" else 0)
	said.append(SPOTS[Vector2i(1, 2)] + SPOTS[Vector2i.ZERO])
	said.append(HARD[tier] + _KEPT[5])
	var mine := COSTS.duplicate()
	mine[1] = 7
	said.append(mine[1] * 1000 + COSTS[1])
	stock["axe"] -= 1
	stock["sword"] = 8
	said.append(stock["axe"] * 100 + stock["bow"] * 10 + stock["sword"])
	sold[1] += 4
	said.append(sold[1])
	said.append(int(ease(0.3, 2.5) * 1000.0) + int(Vector2(2, 0).slerp(Vector2(0, 4), 0.5).length() * 100.0))
