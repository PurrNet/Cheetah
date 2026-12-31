class_name SceneNone
extends SimulatedIdentity

# A scene that may be none: `null` is no scene, and not the first one of the game

const FIRST := preload("res://scene_none.tscn")

@export var usual: PackedScene
var next: PackedScene
var hp := 3


func pick(n: int) -> PackedScene:
	if n > 3:
		return null
	return FIRST


func add(scene: PackedScene) -> void:
	if scene:
		add_child(scene.instantiate() as SceneNone)


#@simulate
func _given(_delta: float) -> void:
	next = null
	next = FIRST if hp > 1 else null
	add(null)
	add(next)
	var late: PackedScene
	if hp > 2:
		late = usual
	if not late or pick(hp) == null:
		hp += 1
	var all: Array[PackedScene] = [null, FIRST]
	if all[0] != null:
		hp = 1


#@simulate
func _matched(_delta: float) -> void:
	match pick(hp):
		null:
			hp = 2
		FIRST:
			hp = 1
