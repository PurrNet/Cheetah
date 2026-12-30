class_name SceneKeeper
extends SimulatedIdentity

# Test-only: purr_godot_scenes' node kept across scene changes (reparent(get_tree().root)):
# the first level's copy keeps itself, a later level's copy frees itself, and each tick it reads which scene the match has
# and the match's time since it came (Match.time_since_level_load), with the tick it read it at.

@export var pack: PackedScene
@export var mark: PackedScene
var born := -1
var seen_path := ""
var seen_name := ""
var since := 0.0
var since_at := 0


#@on(early_spawned)
func _setup() -> void:
	# This node starts in the opening scene and lives for the whole match.
	if Match.tick > 0:
		queue_free()
		return
	born = Match.tick
	var made := pack.instantiate() as ScenePack
	add_sibling(made)
	var kept := mark.instantiate() as SceneMark
	kept.stays = true
	kept.position = Vector3(0, 40, 0)
	get_tree().root.add_child.call_deferred(kept)
	var beside := mark.instantiate() as SceneMark
	beside.stays = true
	beside.position = Vector3(0, 40, 20)
	owner.add_sibling(beside)
	reparent(get_tree().root)


#@simulate
func _step(_delta: float) -> void:
	seen_path = get_tree().current_scene.scene_file_path
	seen_name = get_tree().current_scene.name
	since = Match.time_since_level_load
	since_at = Match.tick


# Adds a mark to the scene the match has, where it has none: this node is in none itself
#@simulate
func _marks(_delta: float) -> void:
	for one: SceneMark in Simulated.find_all(SceneMark):
		if not one.stays:
			return
	var made := mark.instantiate() as SceneMark
	made.position = Vector3(0, 40, 9)
	get_tree().current_scene.add_child(made)
