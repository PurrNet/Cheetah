class_name Bullet
extends SimulatedArea3D

# Flies straight until it hits something. It damages players and targets, pushes bodies and then disappears.

@export var speed := 16.0
@export var push := 3.0
var life := 40                  # ticks
var shooter: Player
var spent := false              # already hit something this tick


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(body_entered, _touched)


func _step(delta: float) -> void:
	position -= basis.z * speed * delta
	life -= 1
	if life <= 0:
		queue_free()


func _touched(body: Node3D) -> void:
	if spent or body == shooter:
		return
	if body is Player:
		(body as Player).damaged.emit(1, shooter)
	if body is Target:
		(body as Target).damaged.emit(1, shooter)
	if body is RigidBody3D:
		(body as RigidBody3D).apply_central_impulse(-basis.z * push)
	spent = true
	queue_free()
