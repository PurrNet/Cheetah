class_name FoundMaker
extends SimulatedIdentity

# Test-only: makes scenes by paths worked out as the game runs, which nothing else names (rig.tscn, play_found.gd)

var ticks := 0
var made: Array[FoundItem]
var hurt := 0
var none := false
var more := false
var listed := 0
var bows := 0
var last := ""


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		make("sword", 1.0)
		make("more/bow", 2.0)
	if ticks == 10:
		var gone: PackedScene = load("res://tests/found/items/%s.tscn" % "nothing")
		none = gone == null
		listed = Simulated.scenes(FoundItem).size()
		for scene in Simulated.scenes(FoundBow):
			bows += 1
		var every := Simulated.scenes(FoundItem)
		var picked := every[every.size() - 1]
		last = "sword" if picked == load("res://tests/found/items/%s.tscn" % "sword") else "another"
	if not more and ticks % 30 == 0:   # an item that only a build made as the match plays has (play_found.gd)
		var added: PackedScene = load("res://tests/found/items/%s.tscn" % "added")
		if added != null:
			more = true
			make("added", 3.0)


func make(id: String, x: float) -> void:
	var item := load("res://tests/found/items/%s.tscn" % id).instantiate() as FoundItem
	item.position = Vector3(x, 0, 0)
	add_child(item)
	hurt += item.damage
	made.append(item)
