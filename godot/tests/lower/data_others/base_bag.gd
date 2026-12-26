class_name BaseBag
extends SimulatedIdentity
class Item:
	var id := 0
	var tags: Array[String] = []
	func tag(t: String) -> void:
		tags.append(t)
var items: Array[Item] = []
func add(id: int) -> void:
	var it := Item.new()
	it.id = id
	it.tag("new")
	items.append(it)
