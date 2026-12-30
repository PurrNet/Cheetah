class_name NoScene
extends SimulatedIdentity

# null is no scene, -1: 0 is the first one

@export var big: PackedScene
var held: PackedScene = null
var on := false
var seen := 0


#@simulate
func _step(_delta: float) -> void:
	var one: PackedScene = big if on else null
	var two: PackedScene
	if held == null and one == null and two == null:
		held = picked()
	elif held and not one:
		held = null
	if held == (big if not on else null):
		seen += 1
	if big if on else null:
		seen += 1
	keep(null if on else held)
	keep(null)


func picked() -> PackedScene:
	return big if on else null


func keep(scene: PackedScene) -> void:
	if scene:
		seen += 1


# A list or a dictionary of them has none as -1 too, where it is made, grown, asked or emptied
var scenes: Array[PackedScene] = []
var by: Dictionary[int, PackedScene] = {}


#@simulate
func _lists(_delta: float) -> void:
	scenes = [null, big]
	scenes.append(null)
	scenes.resize(5)
	scenes += [null]
	seen += scenes.count(null) + scenes.find(null)
	if held in [null] or null in scenes:
		seen += 1
	held = scenes.pop_back()
	if scenes.pop_front() == null and scenes.pop_at(0) == big:
		seen += 1
	by = {1: null, 2: big}
	if by.get(1) == null and by.get(9) == null and not by.get(9):
		seen += 1
	match held:
		null:
			seen += 1
		_:
			seen += 2


# ...and in an `if else` beside another list of them, whatever its condition says
var word := "default"


#@simulate
func _sides(_delta: float) -> void:
	scenes = two(word == "[default]")
	scenes.append_array([] if on else [null])
	scenes.assign([null, null] if word == "default" else [big])
	seen += two(on).count(null) + none_or_one(on).size()
	for scene in (scenes if on else [null]):
		keep(scene)


func two(empty: bool) -> Array[PackedScene]:
	return [null, null] if empty else [big, null]


func none_or_one(one: bool) -> Array[PackedScene]:
	return [null] if one else []
