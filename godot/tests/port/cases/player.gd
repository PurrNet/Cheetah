class_name Player
extends CharacterBody3D

signal died

@export var speed = 5.0
@export var bullet_scene: PackedScene
@export var hit_sound: AudioStream
var hp = 3
var _cooldown := 0.0
@onready var anim: AnimationPlayer = $AnimationPlayer
@onready var muzzle: Marker3D = $Muzzle
@onready var label = $Label3D


func _ready():
	add_to_group("players")
	$Area3D.body_entered.connect(_on_area_body_entered)
	died.connect(_on_died)
	hp = 5
	label.text = str(hp)


func _physics_process(delta):
	var dir = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	velocity.x = dir.x * speed
	velocity.z = dir.y * speed
	if not is_on_floor():
		velocity += get_gravity() * delta
	if Input.is_action_just_pressed("ui_accept") and is_on_floor():
		velocity.y = 4.5
		anim.play("jump")
	_cooldown -= delta
	move_and_slide()
	if Input.is_action_pressed("ui_select") and _cooldown <= 0.0:
		_shoot()


func _shoot():
	_cooldown = 0.3
	var bullet = bullet_scene.instantiate()
	bullet.global_position = muzzle.global_position
	get_parent().add_child(bullet)


func take_damage(amount):
	hp -= amount
	label.text = str(hp)
	print("hit")
	if hp <= 0:
		died.emit()
		queue_free()


func _on_area_body_entered(body):
	if body is Player:
		take_damage(1)


func _on_died():
	$AnimationPlayer.play("die")
