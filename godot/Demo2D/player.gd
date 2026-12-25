class_name Player
extends SimulatedCharacterBody2D

# A player. Its owner runs with A and D or the arrows and jumps with Space, W or Up. It can push the crate.

@warning_ignore("unused_signal")   # emitted by the playground
signal restarted

@export var speed := 260.0
@export var jump := 520.0
var number := 0
var home := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(restarted, _reset)


func _step(delta: float) -> void:
	if not is_on_floor():
		velocity.y += 980.0 * delta
	if Input.is_action_pressed("jump") and is_on_floor():
		velocity.y = -jump
	velocity.x = Input.get_axis("move_left", "move_right") * speed
	move_and_slide()


func _reset() -> void:
	position = home
	velocity = Vector2.ZERO


# Every frame on this machine: the player's colour and name
func _process(_delta: float) -> void:
	var drawn := get_node_or_null("Body") as Polygon2D
	if drawn:
		drawn.color = Colors.of(number)
	var label := get_node_or_null("Label") as Label
	if label:
		label.text = "you" if is_owner else Colors.name_of(number)
