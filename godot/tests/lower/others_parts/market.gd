class_name Market
extends SimulatedIdentity

# A part of a field of each node a loop finds, changed as a field of its is

var price := 3


#@simulate
func _sell(_delta: float) -> void:
	for farmer: Farmer in Simulated.find_all(Farmer):
		farmer.gold += price
		farmer.bag["turnip"] = farmer.bag.get("turnip", 0) + 1
		farmer.bag.erase("bean")
		farmer.recent.append(farmer.gold)
		farmer.recent[0] += price
		farmer.tool.uses += 1
		if farmer.recent.size() > 4:
			farmer.recent.remove_at(0)
