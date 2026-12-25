class_name Target
extends SimulatedAnimatableBody3D

# A target that slides back and forth. After three hits the shooter scores and the target returns three seconds later.

signal damaged(amount: int, from: Player)
@warning_ignore("unused_signal")   # emitted by the arena
signal restarted

@export var sway := 2.0
@export var pace := 1.0
var hp := 3
var down := false
var home := Vector3.ZERO
var clock := 0.0
var falls := 0                  # counts resets, so an older fall doesn't bring it back


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(tick, _step)
	Simulated.on(damaged, _hurt)
	Simulated.on(restarted, _reset)
	Simulated.local(damaged, _hit)


func _setup() -> void:
	home = position


func _step(delta: float) -> void:
	if down:
		return
	clock += delta
	position = home + Vector3.RIGHT * sin(clock * pace) * sway


func _hurt(amount: int, from: Player) -> void:
	if down:
		return
	hp -= amount
	if hp > 0:
		return
	from.scored.emit(1)
	fall()


func fall() -> void:
	var fall_number := falls
	down = true
	position = home + Vector3.DOWN * 5.0     # hidden under the floor
	await get_tree().create_timer(3.0).timeout
	if falls == fall_number:
		rise()


func rise() -> void:
	down = false
	hp = 3
	clock = 0.0
	position = home


# How far it is from home. Other nodes can call it.
func swayed() -> float:
	return position.x - home.x


func _reset() -> void:
	falls += 1
	rise()


# Local to this machine: a hit flashes it bright
var _flash := 0.0


func _hit(_amount: int, _from: Player) -> void:
	_flash = 0.2


# Every frame on this machine: white, orange, then red as it takes hits
func _process(delta: float) -> void:
	_flash = maxf(_flash - delta, 0.0)
	var mesh := get_node_or_null("Ball") as MeshInstance3D
	if mesh:
		var material := mesh.get_surface_override_material(0) as StandardMaterial3D
		if material == null:
			material = StandardMaterial3D.new()
			mesh.set_surface_override_material(0, material)
		material.albedo_color = Color(0.95, 0.95, 0.95) if hp >= 3 else (Color(1.0, 0.7, 0.3) if hp == 2 else Color(1.0, 0.3, 0.2))
		if _flash > 0.0:
			material.albedo_color = Color(1.0, 1.0, 0.4)
