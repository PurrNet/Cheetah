extends CharacterBody3D

@export var _camera: Camera3D
var jumps := 0


func _physics_process(_delta: float) -> void:
	var body := $Body
	if velocity.x != 0.0:
		body.visible = velocity.x < 0.0
	elif velocity.z > 0.0:
		body.visible = true
	else:
		$Dust.hide()
	_steer()


func _steer() -> void:
	var dir := Vector3(1, 0, 0)
	var cam_basis := _camera.global_transform.basis
	dir = cam_basis * dir
	velocity = dir * 5.0
	move_and_slide()
	_lean()


func _lean() -> void:
	var tilt := $Body.rotation as Vector3
	var lean: float = tilt.x * 2.0
	$Shadow.rotation = tilt
	velocity.x = lean
