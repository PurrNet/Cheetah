class_name EverydayListsProblems
extends SimulatedIdentity

const WORDS: Array[String] = ["one", "two"]

var hp := 3
var tint := Color.RED
var tags: Array[int] = []
var places: Array[Vector3] = []
var names: Dictionary[int, int] = {}


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	tags = tags.filter(func(t: int) -> bool:
		var twice := t * 2
		return twice > 3)
	hp = tags.reduce(func(sum: int) -> int: return sum)
	places.max()
	tags.slice()
	tags.fill(1, 2)
	hp = int(places[0][hp])
	names.merge({1: 2.5})
	names.merge({1: 2, "two": 3})
	tint = Color.REDDISH
	hp = int(places[0][-1])
