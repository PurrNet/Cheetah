@abstract
class_name Mover
extends Node3D

var way = 1.0


@abstract func speed() -> float

@abstract func turned() -> void


func _physics_process(delta):
	position.x += speed() * way * delta
