class_name Backpack
extends SimulatedIdentity
# A game's own data classes, each answer added to `said`. data.answers has them, and is held to both sides:
# lower_cases.gd runs this file in Godot, and purrc_e2e_godot_data runs its lowered Purr

const FULL := 9
enum Kind { FOOD, TOOL = 4 }

class Reward:
	var gold := 5
	var names: Array[String] = []


class Slot extends RefCounted:
	var item := 0
	var count := 1
	var kind := Kind.FOOD
	var marks: Array[int] = []
	var reward := Reward.new()
	var bonus: Reward

	func _init(id: int, start := 2) -> void:
		item = id
		self.count = start

	func take(amount: int) -> int:
		var had := count
		count = maxi(count - amount, 0)
		marks.append(amount)
		if is_empty():
			reward.gold += 1
		return had - count

	func is_empty() -> bool:
		return count <= 0

	func add_twice(amount: int) -> void:
		take(-amount)
		self.take(-amount)

	static func tool(id: int) -> Slot:
		var made := Slot.new(id, FULL)
		made.kind = Kind.TOOL
		return made


# Nothing changes one once it's made, so any number of places may hold it
class Price:
	var gold := 0
	func _init(of: int) -> void:
		gold = of


var said: Array[int] = []
var slots: Array[Slot] = []
var held: Slot
var by_id: Dictionary[int, Slot] = {}
var prices: Array[Price] = []
var best: Price
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	made()
	named()
	loops()
	methods()
	none()
	mapped()
	handed()
	kept_values()


func made() -> void:
	var first := Slot.new(3)
	first.count += 4
	first.marks.append(7)
	slots.append(first)
	slots.append(Slot.new(5, 1))
	slots.push_back(Backpack.Slot.tool(8))
	for i in 2:
		var each := Slot.new(20 + i)
		each.reward.gold = i
		slots.append(each)
	for slot in slots:
		said.append(slot.item * 100 + slot.count * 10 + slot.reward.gold)
	said.append(slots[2].kind)


func named() -> void:
	var slot := slots[0]
	slot.count += 1
	slot.marks.append(9)
	slot.reward.gold -= 2
	slot.reward.names.append("a")
	said.append(slots[0].count)
	said.append(slots[0].marks.size())
	said.append(slots[0].reward.gold)
	said.append(slots[0].reward.names.size())
	var at := 1
	var other := slots[at]
	at = 0
	other.count = 6
	said.append(slots[1].count)
	var reward := slots[1].reward
	reward.gold = 40
	said.append(slots[1].reward.gold)
	slots[-1].count = 12
	said.append(slots[slots.size() - 1].count)


func loops() -> void:
	for slot in slots:
		if slot.item == 5:
			continue
		slot.count += 1
	for slot: Slot in slots:
		said.append(slot.count)
	for i in slots.size():
		var slot := slots[i]
		slot.take(1)
		if slot.item == 8:
			slots.remove_at(i)
			break
	said.append(slots.size())
	said.append(slots[1].count)
	said.append(slots.find_custom(func(s: Slot) -> bool: return s.item == 20))


func methods() -> void:
	said.append(slots[0].take(2))
	said.append(slots[0].count)
	said.append(slots[1].take(100))
	if slots[1].is_empty() and slots[1].take(1) == 0:
		said.append(slots[1].reward.gold)
	slots[1].add_twice(3)
	said.append(slots[1].count)
	said.append(slots[1].marks.size())
	var own := Slot.new(1, 5)
	said.append(own.take(2) + own.count)


func none() -> void:
	said.append(1 if held == null else 0)
	if held:
		said.append(1000)
	held = Slot.new(4, 4)
	if held != null and held.count == 4:
		held.count -= 1
		held.marks.append(1)
	said.append(held.count + held.marks.size())
	said.append(held.take(1))
	said.append(held.count)
	said.append(1 if held.bonus == null else 0)
	held.bonus = Reward.new()
	held.bonus.gold += 3
	said.append(held.bonus.gold)
	slots[0].bonus = Reward.new()
	slots[0].bonus.gold = 21
	said.append(slots[0].bonus.gold)
	held = null
	said.append(0 if held else 1)


func mapped() -> void:
	by_id[3] = Slot.new(3, 3)
	by_id[9] = Slot.new(9, 1)
	by_id[3].count += 2
	var three := by_id[3]
	three.count *= 2
	said.append(by_id[3].count)
	for id in by_id:
		by_id[id].count += id
	for slot: Slot in by_id.values():
		slot.count += 100
	said.append(by_id[3].count)
	said.append(by_id[9].count)
	var found: Slot = by_id.get(9)
	if found != null:
		found.count = 77
	var missing: Slot = by_id.get(4)
	if missing == null:
		said.append(by_id[9].count)
	said.append(by_id.size())


func handed() -> void:
	drain(slots[0], 3)
	said.append(slots[0].count)
	drain(by_id[3], 10)
	said.append(by_id[3].count)
	held = Slot.new(2, 8)
	drain(held, 1)
	said.append(held.count)
	keep(Slot.new(30, 3))
	said.append(slots[slots.size() - 1].item)
	said.append(total(slots))
	var out: Slot = slots.pop_back()
	out.count = 50
	slots.push_front(out)
	said.append(slots[0].count)
	said.append(worth(slots[1]))


func drain(slot: Slot, amount: int) -> void:
	if amount > 1:
		drain(slot, amount - 1)
	slot.count -= 1
	ticks += 1


func keep(slot: Slot) -> void:
	slots.append(slot)


func total(of: Array[Slot]) -> int:
	var sum := 0
	for slot in of:
		sum += slot.count
	return sum


func worth(slot: Slot) -> int:
	return slot.count * slot.reward.gold


func kept_values() -> void:
	prices.append(Price.new(4))
	prices.append(Price.new(11))
	best = prices[0]
	for price in prices:
		if price.gold > best.gold:
			best = price
	said.append(best.gold)
	said.append(cheapest().gold)
	prices.clear()
	said.append(best.gold)


func cheapest() -> Price:
	var least := prices[0]
	for price in prices:
		if price.gold < least.gold:
			least = price
	return least
