class_name LinkProblems
extends SimulatedCharacterBody3D

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D
@onready var way: NavigationLink3D = $Way
@export var flat: NavigationLink2D

var kept: Dictionary[int, int] = {}


#@simulate
func _ask(_delta: float) -> void:
	way.set_navigation_map(RID())
	var rid := way.get_rid()
	way.width = 2.0
	way.enabled |= true
	way.end_position = 2.0
	way.set_global_end_position(3.0)
	way.navigation_layers = 1.5
	way.get_navigation_layer_value("jump")
	way.end_position.w = 1.0
	var made := NavigationLink3D.new()
	Navigation.set_links(self, way)
	Navigation.set_links([way])
	Navigation.set_link(self, way)
	way.set_enabled(true, false)


#@on(agent.link_reached)
func _leap(details: Dictionary) -> void:
	kept = details
	details.position = Vector3.ZERO
	var rid = details.rid
	var normal = details.link_normal
	details["owner"] = self
	print(details)


#@on(agent.waypoint_reached)
func _corner(details: Dictionary) -> void:
	position = details.get("link_exit_position", 1.0)


#@on(agent.link_reached)
func _wrong(details: Vector3) -> void:
	position = details


#@on(agent.links_reached)
func _unknown(_details: Dictionary) -> void:
	pass
