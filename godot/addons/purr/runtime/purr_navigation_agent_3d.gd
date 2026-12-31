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
## With [member avoidance_enabled] ticked, agents go around each other and around [NavigationObstacle3D]s: set the
## [member velocity] it wants every tick, and move the node by the one [signal velocity_computed] hands back, which hits none.
## [codeblock]
## #@simulate
## func _walk(_delta: float) -> void:
##     agent.velocity = position.direction_to(agent.get_next_path_position()) * speed
##
## #@on(agent.velocity_computed)
## func _on_velocity_computed(safe_velocity: Vector3) -> void:
##     velocity = safe_velocity
##     move_and_slide()
## [/codeblock]
## This machine's own code ([code]_process[/code], a view) reads what the match shows this frame. What it would change stays
## as the match has it, with an error that says so.

## Its path changed: it was given somewhere to go, or strayed from the way there.
signal path_changed
## It came near enough to a corner of its path to go for the next. [param details] has where that is, as [code]position[/code], and its
## [code]type[/code]: [constant NavigationPathQueryResult3D.PATH_SEGMENT_TYPE_LINK] where a link begins. Then it has what [signal link_reached]'s has too.
signal waypoint_reached(details: Dictionary)
## It came to where a [NavigationLink3D] begins, and its path goes on at the other end. Code that does nothing here has the node walk
## straight there. [param details] has the link's own ends in the world, as [code]link_entry_position[/code] and [code]link_exit_position[/code], and the
## link as [code]owner[/code]. A jump over it, which begins in the next tick:
## [codeblock]
## #@on(agent.link_reached)
## func _leap(details: Dictionary) -> void:
##     velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4
##     leaping = true
## [/codeblock]
signal link_reached(details: Dictionary)
## It came as near to its target as [member target_desired_distance].
signal target_reached
## It came to the target, or as near as can be walked.
signal navigation_finished
## How to go this tick to hit no other agent and no obstacle, once simulated code has set [member velocity]. What the match runs for it
## ([code]#@on(agent.velocity_computed)[/code]) moves the node, in the same tick. This machine's own code hears it each frame.
signal velocity_computed(safe_velocity: Vector3)

@export_group("Pathfinding")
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

@export_group("Avoidance")
## Whether it goes around other agents and [NavigationObstacle3D]s, and other agents around it. Off, [signal velocity_computed] has the velocity as it was wanted.
@export_custom(PROPERTY_HINT_GROUP_ENABLE, "") var avoidance_enabled := false:
	get: return _setting("avoids", avoidance_enabled)
	set(value):
		if not _kept("set avoidance_enabled"):
			avoidance_enabled = value
## How tall it is: an agent above or below another doesn't go around it.
@export_range(0.01, 100, 0.01, "or_greater", "suffix:m") var height := 1.0:
	get: return _setting("height", height)
	set(value):
		if not _kept("set height"):
			height = value
## How wide it is, from its middle: agents keep theirs clear of each other's. It's no wider for the NavigationMesh, which is baked for one size.
@export_range(0.01, 100, 0.01, "or_greater", "suffix:m") var radius := 0.5:
	get: return _setting("radius", radius)
	set(value):
		if not _kept("set radius"):
			radius = value
## How far off it sees others.
@export_range(0.1, 10000, 0.01, "or_greater", "suffix:m") var neighbor_distance := 50.0:
	get: return _setting("sight.range", neighbor_distance)
	set(value):
		if not _kept("set neighbor_distance"):
			neighbor_distance = value
## How many others it goes around at once, the nearest of them.
@export_range(1, 10000, 1, "or_greater") var max_neighbors := 10:
	get: return _setting("sight.most", max_neighbors)
	set(value):
		if not _kept("set max_neighbors"):
			max_neighbors = value
## How far ahead in time it looks at how others go. Longer, it turns earlier, and has fewer ways left in a crowd.
@export_range(0, 10, 0.01, "or_greater", "suffix:s") var time_horizon_agents := 1.0:
	get: return _setting("sight.horizon", time_horizon_agents)
	set(value):
		if not _kept("set time_horizon_agents"):
			time_horizon_agents = value
## How far ahead in time it looks at where [NavigationObstacle3D]s are and go. At 0 it goes around one only as it comes to it.
@export_range(0, 10, 0.01, "or_greater", "suffix:s") var time_horizon_obstacles := 0.0:
	get: return _setting("sight.obstacles", time_horizon_obstacles)
	set(value):
		if not _kept("set time_horizon_obstacles"):
			time_horizon_obstacles = value
## The fastest it goes to get around others.
@export_range(0.01, 10000, 0.01, "or_greater", "suffix:m/s") var max_speed := 10.0:
	get: return _setting("maxSpeed", max_speed)
	set(value):
		if not _kept("set max_speed"):
			max_speed = value
## Whether it goes around others in all three directions, as what flies does. Agents that do and those that don't take no notice of
## each other, and neither do obstacles whose setting is another.
@export var use_3d_avoidance := false:
	get: return _setting("volume", use_3d_avoidance)
	set(value):
		if not _kept("set use_3d_avoidance"):
			use_3d_avoidance = value
## Whether [signal velocity_computed] goes up and down as [member velocity] does, without [member use_3d_avoidance]. Off, it stays level.
@export var keep_y_velocity := true:
	get: return _setting("keepsHeight", keep_y_velocity)
	set(value):
		if not _kept("set keep_y_velocity"):
			keep_y_velocity = value
## The avoidance layers it's on: those whose [member avoidance_mask] has one of them go around it.
@export_flags_avoidance var avoidance_layers := 1:
	get: return _setting("layers", avoidance_layers) & 0xFFFFFFFF
	set(value):
		if not _kept("set avoidance_layers"):
			avoidance_layers = value
## The avoidance layers of the agents and the obstacles it goes around.
@export_flags_avoidance var avoidance_mask := 1:
	get: return _setting("sight.mask", avoidance_mask) & 0xFFFFFFFF
	set(value):
		if not _kept("set avoidance_mask"):
			avoidance_mask = value
## How much it matters, from 0 to 1: it goes around those that matter as much or more, and not around those that matter less.
@export_range(0, 1, 0.01) var avoidance_priority := 1.0:
	get: return _setting("priority", avoidance_priority)
	set(value):
		if not _kept("set avoidance_priority"):
			avoidance_priority = value

## The velocity it wants, until it's set again. Simulated code sets it, and moves the node in what [signal velocity_computed]
## runs.
var velocity: Vector3:
	get:
		var shown := _shown()
		return shown.wanted(self) if shown else Vector3.ZERO
	set(_value):
		_only("set velocity")

## Where it's going. Simulated code sets it, and the path there is found as it's next asked.
var target_position: Vector3:
	get:
		var shown := _shown()
		return shown.target(self) if shown else Vector3.ZERO
	set(_value):
		_only("set target_position")


const _Shown = preload("res://addons/purr/runtime/agent_shown.gd")


func _init() -> void:
	add_to_group(&"_purr_agents")   # The runner tells each what to emit


# What the match shows, which the runner reads: null with no runner, or outside the tree
func _shown() -> _Shown:
	var runner: Node = get_tree().root.get_node_or_null("Purr") if is_inside_tree() else null
	return runner.get(&"_agents") if runner else null


func _setting(field: String, own: Variant) -> Variant:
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


## Sets [member target_position], in simulated code.
func set_target_position(position: Vector3) -> void:
	target_position = position


## Sets [member velocity], in simulated code.
func set_velocity(value: Vector3) -> void:
	velocity = value


## Tells the others how it goes already, which they go around in this tick: after a teleport, or where other code moves
## the node. For simulated code.
func set_velocity_forced(_velocity: Vector3) -> void:
	_only("call set_velocity_forced")


## Whether it's on an avoidance layer, from 1 to 32.
func get_avoidance_layer_value(layer_number: int) -> bool:
	return avoidance_layers & (1 << (layer_number - 1)) != 0


## Puts it on an avoidance layer, from 1 to 32, or takes it off.
func set_avoidance_layer_value(layer_number: int, value: bool) -> void:
	avoidance_layers = avoidance_layers | (1 << (layer_number - 1)) if value else avoidance_layers & ~(1 << (layer_number - 1))


## Whether it goes around the agents on an avoidance layer, from 1 to 32.
func get_avoidance_mask_value(mask_number: int) -> bool:
	return avoidance_mask & (1 << (mask_number - 1)) != 0


## Has it go around the agents on an avoidance layer, from 1 to 32, or not.
func set_avoidance_mask_value(mask_number: int, value: bool) -> void:
	avoidance_mask = avoidance_mask | (1 << (mask_number - 1)) if value else avoidance_mask & ~(1 << (mask_number - 1))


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
