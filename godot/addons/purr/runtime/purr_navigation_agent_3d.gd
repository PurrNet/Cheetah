@icon("res://addons/purr/icons/PurrNavigationAgent3D.svg")
class_name PurrNavigationAgent3D
extends Node

## Tells a node of the match the way over the scene's [NavigationRegion3D]s, the same on every machine, as Godot's
## [NavigationAgent3D] does: it gives the next point to go to, and the node's own code moves it there.
##
## Add it as a child of a simulated node and read it with
## [code]@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D[/code], or take an
## [code]agent: PurrNavigationAgent3D[/code] parameter in a static function.
## Simulated code sets its [member target_position] and asks it for [method get_next_path_position]:
## [codeblock]
## #@simulate
## func _chase(_delta: float) -> void:
##     agent.target_position = target.position
##     if agent.is_navigation_finished():
##         return
##     velocity = position.direction_to(agent.get_next_path_position()) * speed
##     move_and_slide()
## [/codeblock]
## This machine's own code ([code]_process[/code], a view) reads what the match shows this frame. What it would change stays
## as the match has it, with an error that says so. Agents walk through each other.

## Its path changed: it was given somewhere to go, or strayed from the way there.
signal path_changed
## It came near enough to a corner of its path to go for the next.
signal waypoint_reached(position: Vector3)
## It came as near to its target as [member target_desired_distance].
signal target_reached
## It came to the target, or as near as can be walked.
signal navigation_finished

## How near it comes to a corner of its path before it goes for the next.
@export_range(0.1, 100, 0.01, "or_greater", "suffix:m") var path_desired_distance := 1.0:
	get: return _setting("pathDesired", path_desired_distance)
	set(value):
		if not _kept("set path_desired_distance"):
			path_desired_distance = value
## How near it comes to its target to have reached it.
@export_range(0.1, 100, 0.01, "or_greater", "suffix:m") var target_desired_distance := 1.0:
	get: return _setting("targetDesired", target_desired_distance)
	set(value):
		if not _kept("set target_desired_distance"):
			target_desired_distance = value
## How much lower than its path the node goes: [method get_next_path_position] is that far under it.
@export_range(-100, 100, 0.01, "or_greater", "or_less", "suffix:m") var path_height_offset := 0.0:
	get: return _setting("heightOffset", path_height_offset)
	set(value):
		if not _kept("set path_height_offset"):
			path_height_offset = value
## This far off its path it looks for another.
@export_range(0.01, 100, 0.01, "or_greater", "suffix:m") var path_max_distance := 5.0:
	get: return _setting("maxDistance", path_max_distance)
	set(value):
		if not _kept("set path_max_distance"):
			path_max_distance = value
## The navigation layers it walks: those of the [NavigationRegion3D]s.
@export_flags_3d_navigation var navigation_layers := 1:
	get:
		var shown := _shown()
		return shown.layers(self, navigation_layers) if shown else navigation_layers
	set(value):
		if not _kept("set navigation_layers"):
			navigation_layers = value

## Where it's going. Simulated code sets it, and the path there is found as it's next asked.
var target_position: Vector3:
	get:
		var shown := _shown()
		return shown.target(self) if shown else Vector3.ZERO
	set(_value):
		_only("set target_position")


const _Shown = preload("res://addons/purr/runtime/agent_shown.gd")


# What the match shows, which the runner reads: null with no runner, or outside the tree
func _shown() -> _Shown:
	var runner: Node = get_tree().root.get_node_or_null("Purr") if is_inside_tree() else null
	return runner.get(&"_agents") if runner else null


func _setting(field: String, own: float) -> float:
	var shown := _shown()
	return shown.setting(self, field, own) if shown else own


# Whether the match has this agent, so that a change by this machine's code is left undone, and said
func _kept(change: String) -> bool:
	var shown := _shown()
	return shown != null and shown.kept(self, change, "Change it in simulated code (a function with #@simulate, #@on(...) or "
		+ "#@command above it), and send a command to ask for it from here.")


# The same of what simulated code alone does, whether the match has it or not
func _only(change: String) -> void:
	if not _kept(change):
		push_error("Purr: this machine's code can't %s on a PurrNavigationAgent3D, whose way the match finds. Do it in simulated code: a function of the node above it, with #@simulate, #@on(...) or #@command above that." % change)


## Whether it walks a navigation layer, from 1 to 32.
func get_navigation_layer_value(layer_number: int) -> bool:
	return navigation_layers & (1 << (layer_number - 1)) != 0


## Has it walk a navigation layer, from 1 to 32, or not.
func set_navigation_layer_value(layer_number: int, value: bool) -> void:
	navigation_layers = navigation_layers | (1 << (layer_number - 1)) if value else navigation_layers & ~(1 << (layer_number - 1))


## The place to go to next: the corner of its path it's on its way to. Where the node is, with nowhere to go.
func get_next_path_position() -> Vector3:
	var shown := _shown()
	return shown.place(self, false) if shown else Vector3.ZERO


## Whether it's done: at its target, at the end of its path, or with nowhere to go.
func is_navigation_finished() -> bool:
	var shown := _shown()
	return shown.finished(self) if shown else true


## Whether its path comes as near to its target as [member target_desired_distance].
func is_target_reachable() -> bool:
	var shown := _shown()
	return shown != null and shown.reachable(self)


## Whether it came to its target since that was set.
func is_target_reached() -> bool:
	var shown := _shown()
	return shown != null and shown.reached(self)


## How far its target is from the node, straight.
func distance_to_target() -> float:
	var shown := _shown()
	return shown.distance(self) if shown else 0.0


## Where its path ends.
func get_final_position() -> Vector3:
	var shown := _shown()
	return shown.place(self, true) if shown else Vector3.ZERO


## Every corner of its path, those it passed too.
func get_current_navigation_path() -> PackedVector3Array:
	var shown := _shown()
	return shown.path(self) if shown else PackedVector3Array()


## Which corner of its path it's on its way to.
func get_current_navigation_path_index() -> int:
	var shown := _shown()
	return shown.index(self) if shown else 0
