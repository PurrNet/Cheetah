extends CharacterBody2D

enum State { IDLE, CHASE }

# How far it sees
@export var sight = 200.0
@export var health_bar: ProgressBar
var state = State.IDLE
var target
var health = 100
var speed: float = 80.0
var _flash_time = 0.0
var _hits := 0

@onready var sprite = $Sprite2D
@onready var start_position = position


func _ready() -> void:
	randomize()
	# Each one starts a bit different
	var extra = randf_range(-10.0, 10.0)
	speed += extra
	sprite.play("idle")
	$HitBox.area_entered.connect(_on_hit_box_area_entered)


func _process(delta: float) -> void:
	_flash_time = max(0.0, _flash_time - delta)
	sprite.modulate = Color.RED if _flash_time > 0.0 else Color.WHITE


func _physics_process(delta: float) -> void:
	match state:
		State.IDLE:
			_look()
		State.CHASE:
			var direction = (target.global_position - global_position).normalized()
			velocity = direction * speed
			sprite.flip_h = direction.x < 0
			move_and_slide()
	if position.distance_to(start_position) > 1000.0:
		queue_free()


func _look():
	for body in get_tree().get_nodes_in_group("players"):
		if global_position.distance_to(body.global_position) < sight:
			target = body
			state = State.CHASE
			return


func hurt(damage = 10):
	health -= damage
	_hits += 1
	_flash_time = 0.2
	var tween = create_tween()
	tween.tween_property(sprite, "scale", Vector2(1.2, 1.2), 0.1)
	tween.tween_property(sprite, "scale", Vector2.ONE, 0.1)
	if health <= 0:
		$DeathSound.play()
		await get_tree().create_timer(0.5).timeout
		queue_free()


func _on_hit_box_area_entered(area):
	hurt()
