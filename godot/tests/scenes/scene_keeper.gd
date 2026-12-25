class_name SceneKeeper
extends SimulatedIdentity

# Test-only: purr_godot_scenes' node kept across scene changes (reparent(get_tree().root)):
# the first level's copy keeps itself, a later level's copy frees itself, and each tick it reads which scene the match has
# and the match's time since it came (Match.time_since_level_load), with the tick it read it at.

var born := -1
var seen_path := ""
var seen_name := ""
var since := 0.0
var since_at := 0


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(tick, _step)


func _setup() -> void:
	# This node starts in the opening scene and lives for the whole match.
	if Match.tick > 0:
		queue_free()
		return
	born = Match.tick
	reparent(get_tree().root)


func _step(_delta: float) -> void:
	seen_path = get_tree().current_scene.scene_file_path
	seen_name = get_tree().current_scene.name
	since = Match.time_since_level_load
	since_at = Match.tick
