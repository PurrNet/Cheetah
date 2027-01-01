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
	var room := AABB()

	func _init(id: int, start := 2) -> void:
		item = id
		count = start

	func worth() -> int:
		return count * reward.gold


class Bag:
	var best := Slot.new(0)


const PRICES := {"apple": 3, "axe": 12}

static var shared := Reward.new()

var stock: Dictionary[String, int] = {"axe": 2}
var paid := 0
var slots: Array[Slot] = []
var by_id: Dictionary[int, Slot] = {}
var held: Slot
var worn := Slot.new(0)   # `slots[1]` too, and what the bags have
var maybe: Slot           # ...and so is this, which can be null
var pouch := Bag.new()
var bags: Array[Bag] = []
var first := Slot.new(7)
var ticks := 0
var zone := Rect2(1, 2, 3, 4)
var cells := Rect2i(1, 2, 3, 4)
var rooms: Array[AABB] = []
var plots: Dictionary[String, Rect2] = {}
var claimed: Array[Rect2] = []
var _said := ""   # this machine's: what the view was handed
var _seen := ""   # and the rectangles


#@command @sender
func claim(_sender: int, area: Rect2, tiles: Rect2i, room: AABB, more: Array[Rect2]) -> void:
	claimed = [area, Rect2(tiles), Rect2(room.position.x, room.position.z, room.size.x, room.size.z)]
	claimed.append_array(more)


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	paid = PRICES["axe"] * stock["axe"] + ticks
	if ticks == 1:
		for i in 3:
			slots.append(Slot.new(i))
		bags.append(Bag.new())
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
	zone.position.x = ticks
	cells.size.y = ticks
	rooms = [AABB(Vector3(ticks, 1, 2), Vector3(3, 4, 5))]
	plots["home"] = zone.grow(1.0)
	slot.room = rooms[0]
	worn = slot
	maybe = slot
	pouch.best = slot
	bags[0].best = slot
	var box := rooms[0]
	Simulated.view(func(): _said = "%d %d %d" % [slot.count, slot.worth(), slots.size()])
	Simulated.view(func(): _seen = "%s %s" % [box, zone.end])
