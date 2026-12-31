class_name RigWalker
extends SimulatedIdentity

# Test-only: goes from goal to goal by what its agent says, as play_agents.gd has Godot's own NavigationAgent3D do beside it.
# What it was told and where it went is kept for that to look at

@export var goals: PackedVector3Array
@export var speed := 4.0
@export var strays := -1   # the tick it's put 4 m off its way in
@export var narrows := -1   # the tick it stops walking the mud in

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var ticks := 0
var leg := -1
var trail: Array[Vector3] = []
var told: Array[Vector3] = []   # what, in which tick, on which leg: 1 path_changed, 2 waypoint_reached, 3 target_reached, 4 navigation_finished, 5 link_reached
var corners: Array[Vector3] = []   # where each waypoint_reached was
var links: Array[Vector3] = []   # where each link it reached begins and where it leads
var ends: Array[Vector3] = []   # where each leg's path ends, as it was asked
var reachable: Array[bool] = []


#@simulate
func _walk(delta: float) -> void:
	ticks += 1
	if ticks < 10:
		return
	if ticks == strays:
		position += Vector3(0, 0, 4)
	if ticks == narrows:
		agent.set_navigation_layer_value(4, false)
	if agent.is_navigation_finished():
		if leg + 1 >= goals.size():
			return
		leg += 1
		agent.target_position = goals[leg]
		ends.append(agent.get_final_position())
		reachable.append(agent.is_target_reachable())
	position = position.move_toward(agent.get_next_path_position(), speed * delta)
	trail.append(position)


#@on(agent.path_changed)
func _changed() -> void:
	told.append(Vector3(1, ticks, leg))


#@on(agent.waypoint_reached)
func _passed(details: Dictionary) -> void:
	told.append(Vector3(2, ticks, leg))
	corners.append(details.position)


#@on(agent.link_reached)
func _crosses(details: Dictionary) -> void:
	told.append(Vector3(5, ticks, leg))
	links.append(details.link_entry_position)
	links.append(details.link_exit_position)


#@on(agent.target_reached)
func _there() -> void:
	told.append(Vector3(3, ticks, leg))


#@on(agent.navigation_finished)
func _done() -> void:
	told.append(Vector3(4, ticks, leg))
