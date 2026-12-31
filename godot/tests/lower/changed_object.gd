class_name ChangedObject
extends SimulatedIdentity

# #@on_changed of a variable that holds an object: the object's own fields count, and what those hold, whatever name they
# were changed by. The old one is as it was before the tick's change

class Coin:
	var worth := 0

class Bag:
	var gold := 0
	var coin := Coin.new()

class Pack:
	var weight := 0

var bag := Bag.new()
var other := Bag.new()
var pack := Pack.new()
var heard := 0
var was_gold := 0
var held := 0


#@simulate
func _step(_delta: float) -> void:
	other = bag
	other.gold += 5
	bag.coin.worth += 1
	pack.weight += 1


#@on_changed(bag)
func _on_bag(old_bag: Bag, new_bag: Bag) -> void:
	heard += new_bag.gold - old_bag.gold
	was_gold = old_bag.gold


#@on_changed(pack)
func _on_pack() -> void:
	held = pack.weight
