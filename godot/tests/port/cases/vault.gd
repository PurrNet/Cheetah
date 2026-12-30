class_name Vault
extends Node3D

@onready var block: NavigationObstacle3D = $Block
@onready var way: NavigationRegion3D = $Way
var shut = false
var left = 0.0


func _physics_process(delta):
	left -= delta
	if left <= 0.0:
		left = 4.0
		shut = not shut
		block.set_affect_navigation_mesh(shut)
		block.velocity = Vector3.ZERO
		way.set_enabled(not shut)
	if shut and not block.get_affect_navigation_mesh():
		rotate_y(delta)
