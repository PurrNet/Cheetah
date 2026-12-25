class_name Score
extends SimulatedIdentity

# Keeping a node when the scene changes, and reading which scene the match has: the node
# keeps itself with Godot's own move, the copy the next scene brings frees itself; a tick and a helper it calls read the
# scene's path and name; a handler of every player's join that waits is the node's, so its wait ends with the node

var points := 0
var kept := false
var arena_ticks := 0
var last_scene := ""


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(Simulated.tick, _step)
	Simulated.on(Simulated.player_joined, _on_joined)


func _setup() -> void:
	for other: Score in Simulated.find_all(Score):
		if other != self and other.kept:
			queue_free()   # the next scene's copy: the kept one is there
			return
	kept = true
	reparent(get_tree().root)


func _step(_delta: float) -> void:
	if get_tree().current_scene.scene_file_path == "res://arena.tscn":
		arena_ticks += 1
	last_scene = scene_name()


func scene_name() -> String:
	return get_tree().current_scene.name


func _on_joined(_player: int) -> void:
	await get_tree().create_timer(2.0).timeout
	points += 1
