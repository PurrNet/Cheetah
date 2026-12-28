class_name SceneArena
extends SimulatedIdentity

# Test-only: purr_godot_scenes' level (rig.tscn, level_2.tscn): the tick its copy came at, and the commands that change
# the match's scene, the level again and the next level.

@export var level := 1
@export var part: PackedScene
var born := -1
var keeper_tick := -1
var keeper_count := 0


#@on(early_spawned)
func _setup() -> void:
	born = Match.tick


#@simulate
func _observe(_delta: float) -> void:
	keeper_count = 0
	for keeper: SceneKeeper in Simulated.find_all(SceneKeeper):
		keeper_count += 1
		keeper_tick = keeper.since_at


# A second scene beside the level, away from it, and gone again
#@command @sender
func open_part(_sender: int) -> void:
	var made := part.instantiate() as ScenePart
	made.position = Vector3(20, 0, 0)
	add_sibling(made)


#@command @sender
func close_part(_sender: int) -> void:
	for made: ScenePart in Simulated.find_all(ScenePart):
		made.queue_free()


#@command @sender
func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


#@command @sender
func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://tests/scenes/level_2.tscn")
