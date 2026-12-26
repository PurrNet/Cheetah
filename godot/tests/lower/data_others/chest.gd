class_name Chest
extends SimulatedIdentity
class Slot:
	var item := 0
	var count := 1
	func _init(id: int) -> void:
		item = id
var slots: Array[Slot] = []
var total := 0
func _ready() -> void:
	Simulated.on(tick, _step)
func _step(_delta: float) -> void:
	slots.append(Slot.new(1))
	total = worth(slots[0])
func worth(of: Slot) -> int:
	return of.count * 2
func put(slot: Slot) -> void:
	slots.append(slot)
func best() -> int:
	var at := -1
	for i in slots.size():
		if at < 0 or slots[i].count > slots[at].count:
			at = i
	return at
