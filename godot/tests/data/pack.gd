class_name DataPack
extends SimulatedIdentity

# Test-only: data classes of every place a script keeps one, changed each tick, which play.gd reads off the node

enum Kind { FOOD, TOOL = 4 }

class Reward:
	var gold := 5
	var names: Array[String] = []


class Slot:
	var item := 0
	var count := 1
	var kind := Kind.FOOD
	var at := Vector3.ZERO
	var marks: Array[int] = []
	var reward := Reward.new()
	var bonus: Reward
	var holder: DataPack

	func _init(id: int, start := 2) -> void:
		item = id
		count = start

	func worth() -> int:
		return count * reward.gold


const PRICES := {"apple": 3, "axe": 12}

static var shared := Reward.new()

var stock: Dictionary[String, int] = {"axe": 2}
var paid := 0
var slots: Array[Slot] = []
var by_id: Dictionary[int, Slot] = {}
var held: Slot
var first := Slot.new(7)
var ticks := 0
var _said := ""   # this machine's: what the view was handed


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	paid = PRICES["axe"] * stock["axe"] + ticks
	if ticks == 1:
		for i in 3:
			slots.append(Slot.new(i))
		by_id[4] = Slot.new(4, 40)
	if ticks == 30:
		slots.remove_at(0)
	var slot := slots[1]
	slot.count += 1
	slot.kind = Kind.TOOL
	slot.at.y += 1.0
	if slot.marks.size() < 3:
		slot.marks.append(ticks)
	else:
		slot.marks.clear()
	slot.reward.gold = ticks
	slot.holder = self
	by_id[4].reward.names = ["a", "b"]
	first.count = ticks
	shared.gold = ticks
	# Nothing in the hand for twenty ticks, then something, over and over
	held = null if ticks / 20 % 2 == 0 else Slot.new(ticks, 3)
	if held != null:
		held.bonus = Reward.new()
		held.bonus.gold = ticks
	Simulated.view(func(): _said = "%d %d %d" % [slot.count, slot.worth(), slots.size()])
