class_name Player
extends SimulatedRigidBody3D

# A player. Its owner moves with WASD or the arrows and fires with Space, left Ctrl or the left mouse button.
# After three hits the shooter scores and the player returns to its corner.

signal damaged(amount: int, from: Player)
signal scored(points: int)
@warning_ignore("unused_signal")   # emitted by the arena
signal restarted

@export var speed := 6.0
@export var bullet_scene: PackedScene
var hp := 3
var score := 0
var number := 0
var home := Vector3.ZERO
var reload := 0                 # ticks until it can fire again


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(tick, _step)
	Simulated.on(damaged, _hurt)
	Simulated.on(scored, _add_score)
	Simulated.on(restarted, _reset)
	Simulated.local(damaged, _hit)


func _setup() -> void:
	hp = 3


func _step(_delta: float) -> void:
	var move := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	var direction := Vector3(move.x, 0.0, move.y)
	linear_velocity = direction * speed
	if direction.length_squared() > 0.0:
		quaternion = Quaternion(Basis.looking_at(direction))
	if reload > 0:
		reload -= 1
	if reload == 0 and Input.is_action_pressed("fire"):
		var bullet := bullet_scene.instantiate() as Bullet
		bullet.position = position - basis.z * 0.9
		bullet.quaternion = quaternion
		bullet.shooter = self
		add_sibling(bullet)
		reload = 8


func _hurt(amount: int, from: Player) -> void:
	hp -= amount
	if hp > 0:
		return
	from.scored.emit(1)
	hp = 3
	position = home


func _add_score(points: int) -> void:
	score += points


func _reset() -> void:
	hp = 3
	score = 0
	position = home


# Local to this machine: a hit flashes the body red. `_flash` is local because of its `_`.
var _flash := 0.0


func _hit(_amount: int, _from: Player) -> void:
	_flash = 0.25


# Every frame on this machine: the player's colour, paler at one health, red after a hit
func _process(delta: float) -> void:
	_flash = maxf(_flash - delta, 0.0)
	var mesh := get_node_or_null("Body") as MeshInstance3D
	if mesh:
		var material := mesh.get_surface_override_material(0) as StandardMaterial3D
		if material == null:
			material = StandardMaterial3D.new()
			mesh.set_surface_override_material(0, material)
		var color := Colors.of(number)
		material.albedo_color = color if hp > 1 else color.lerp(Color.WHITE, 0.6)
		if _flash > 0.0:
			material.albedo_color = Color(1.0, 0.15, 0.1)
	var label := get_node_or_null("Label") as Label3D
	if label:
		label.text = "%s%s  %d" % ["you  " if is_owner else "", Colors.name_of(number), score]
