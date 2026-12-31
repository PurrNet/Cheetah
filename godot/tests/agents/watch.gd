class_name RigWatch
extends Node

# Test-only: a plain script, as a HUD is. It asks a walker's agent what the match shows of it, hears its signals, and once
# tries to change it, which play_agents.gd sees refused

@export var walker: Node3D
@export var meets: Node3D
@export var crosser: Node3D
@export var turner: Node3D

var frames := 0
var walking := 0        # the frames it was on its way in
var wrong := PackedStringArray()
var heard: Array[int] = [0, 0, 0, 0]
var changes := false    # set by play_agents.gd
var safe: Array[Vector3] = []   # what `meets` was said to go by, each frame
var links: Array = []   # what `crosser` and `turner` said of each link they came to: whose, of whom, and its ends


func _ready() -> void:
	var agent := walker.get_node("PurrNavigationAgent3D") as PurrNavigationAgent3D
	agent.path_changed.connect(func() -> void: heard[0] += 1)
	agent.waypoint_reached.connect(func(details: Dictionary) -> void: heard[1] += 1 if details.position != Vector3.ZERO else 100)
	agent.target_reached.connect(func() -> void: heard[2] += 1)
	agent.navigation_finished.connect(func() -> void: heard[3] += 1)
	(meets.get_node("PurrNavigationAgent3D") as PurrNavigationAgent3D).velocity_computed.connect(func(at: Vector3) -> void: safe.append(at))
	for one: Node3D in [crosser, turner]:
		(one.get_node("PurrNavigationAgent3D") as PurrNavigationAgent3D).link_reached.connect(func(details: Dictionary) -> void:
			links.append([one.name, details.owner.name, details.link_entry_position, details["link_exit_position"], details.type, details.rid.is_valid()]))


func _process(_delta: float) -> void:
	var agent := walker.get_node("PurrNavigationAgent3D") as PurrNavigationAgent3D
	if changes:
		changes = false
		for i in 2:
			agent.target_position = Vector3(50, 0, 0)
			agent.path_max_distance = 50.0
	if agent.is_navigation_finished():
		return
	frames += 1
	var way := agent.get_current_navigation_path()
	if way.is_empty():
		return
	walking += 1
	var next := agent.get_next_path_position()
	if next.distance_to(way[agent.get_current_navigation_path_index()] - Vector3(0, agent.path_height_offset, 0)) > 0.001:
		_say("the next place is %s, and its corner %s" % [next, way])
	if agent.get_final_position().distance_to(way[-1] - Vector3(0, agent.path_height_offset, 0)) > 0.001:
		_say("its last place is %s, and its path %s" % [agent.get_final_position(), way])
	if agent.is_target_reached():
		_say("it has reached its target and isn't finished")
	if absf(agent.distance_to_target() - walker.global_position.distance_to(agent.target_position)) > 0.001:
		_say("its target is %s off" % agent.distance_to_target())
	if agent.is_target_reachable() != (agent.get_final_position().distance_to(agent.target_position) <= agent.target_desired_distance):
		_say("whether it can be reached is %s" % agent.is_target_reachable())


func _say(what: String) -> void:
	if wrong.size() < 5:
		wrong.append(what)
