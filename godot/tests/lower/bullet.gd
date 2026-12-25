class_name Bullet
extends SimulatedIdentity

# The Unity demo's bullet as far as GDScript lowers today: it flies along its own facing and is gone after its life

const TOP_SPEED := 30.0
const STEPS: int = 3

@export var speed := 16.0
@export var cap := TOP_SPEED
@export var radius: float = 0.3
var life: int = 40              # ticks
var hits := 0
var _flash := 0.0               # `_`: this machine's, never the match's
var leader: Bullet              # another node of the match: its fields read and written


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.command(boost).with_sender()


func _step(delta: float) -> void:
	position += -basis.z * speed * delta
	life -= 1
	if life <= 0:
		queue_free()
		return
	for i in range(3):
		hits += i
	if Input.is_physical_key_pressed(KEY_SPACE) and Input.is_action_just_pressed("move_left"):
		print("life ", life, " {not a hole}")
	var away := global_position.length()
	scale = Vector3.ONE * clampf(away * 0.1, 0.5, 2.0)
	quaternion = quaternion.normalized()
	if leader != null and leader.life > life:
		leader.hits += 1
		speed = leader.speed
	match life:
		1, 2:
			hits += STEPS
		10 when speed > TOP_SPEED:
			speed = Bullet.TOP_SPEED
		_:
			pass
	match life % 4:
		0:
			hits += 1


# A command with parameters: what the sender passed, the same on every machine
func boost(_sender: int, by: float, toward: Vector3, times: int) -> void:
	speed += by * times
	if toward.length() > 0.0:
		life += 1


func _process(_delta: float) -> void:
	# This machine's: never read by the lowering, whatever GDScript it holds
	var label := get_node_or_null("Label") as Label3D
	if label:
		label.text = "%d" % life
	_flash += _delta
	match life:
		0: pass


func _helper_of_the_view(names: Array[String]) -> Dictionary:
	return {"n": names.size()}
