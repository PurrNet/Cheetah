class_name Buyer
extends SimulatedIdentity
@export var chest: Chest
var mine: Array[Chest.Slot] = []
var hand: Chest.Slot
func _ready() -> void:
	Simulated.on(tick, _step)
func _step(_delta: float) -> void:
	if chest == null:
		return
	if chest.slots.size() > 0:
		var top := chest.slots[-1].count
		for s in chest.slots:
			chest.total += s.count
		chest.total += top
	chest.put(Chest.Slot.new(5))
	var made := Chest.Slot.new(3)
	made.count = 4
	chest.put(made)
	mine.append(Chest.Slot.new(8))
	hand = null if mine.is_empty() else mine.pop_front()
	if hand != null and hand.count > 1:
		hand.count -= 1
	if hand:
		give(hand, 3)
	var n := hand.count if hand else 0
	chest.total += n + chest.worth(hand if hand else Chest.Slot.new(1))
	give(null, 2)
func give(to: Chest.Slot, amount: int) -> void:
	if to == null:
		return
	to.count += amount
