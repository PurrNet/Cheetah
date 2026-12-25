class_name SceneArena
extends SimulatedIdentity

# Test-only: purr_godot_scenes' level (rig.tscn, level_2.tscn): the tick its copy came at, and the commands that change
# the match's scene, the level again and the next level.

@export var level := 1
var born := -1
var keeper_tick := -1
var keeper_count := 0


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(tick, _observe)
	Simulated.command(restart).with_sender()
	Simulated.command(next).with_sender()


func _setup() -> void:
	born = Match.tick


func _observe(_delta: float) -> void:
	keeper_count = 0
	for keeper: SceneKeeper in Simulated.find_all(SceneKeeper):
		keeper_count += 1
		keeper_tick = keeper.since_at


func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://tests/scenes/level_2.tscn")
