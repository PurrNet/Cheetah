class_name BigBag
extends BaseBag
var last: Item
func _ready() -> void:
	Simulated.on(tick, _step)
func _step(_delta: float) -> void:
	add(3)
	items[0].tag("old")
	items.back().id += 1
	items.front().id += 1
	var one: Item = items[0]
	one.id = one.id + items[items.size() - 1].id
	last = Item.new()
	last.id = one.id
	while items.size() > 4:
		var gone := items.pop_front()
		if gone.id > 3:
			last = gone
	items.sort_custom(func(a, b): return a.id < b.id)
	var many := items.filter(func(x): return x.id > 2).size()
	var sum := 0
	for i in range(items.size()):
		sum += items[i].id
	last.id = sum + many
