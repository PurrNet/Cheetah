class_name Player
extends CharacterBody3D

@export var speed = 5.0
@export var shot_scene: PackedScene
var coins = 0
var shots = 0
var _cooldown := 0.0

@onready var label = $Label3D
@onready var home = position


func _ready():
	label.text = "Go"


func _physics_process(delta):
	var direction = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	velocity.x = direction.x * speed
	velocity.z = direction.y * speed
	velocity.y -= 9.8 * delta
	move_and_slide()
	_cooldown -= delta
	if Input.is_action_pressed("ui_accept") and _cooldown <= 0.0:
		_shoot()
	if position.y < -5.0:
		position = home


func collect(worth):
	coins += worth
	label.text = "%d coins" % coins
	var tween = create_tween()
	tween.tween_property(label, "scale", Vector3.ONE * 1.5, 0.1)
	tween.tween_property(label, "scale", Vector3.ONE, 0.1)


func _shoot():
	_cooldown = 0.5
	shots += 1
	var shot = shot_scene.instantiate()
	shot.position = position + Vector3(0, 0, -1)
	get_parent().add_child(shot)
