class_name Player
extends SimulatedIdentity

signal given(aim: Aim)

var last: Aim
var heading := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(spawned, _later)
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.command(_turn).with_ownership()


func _step(_delta: float, aim: Aim) -> void:
	aim.yaw = 1.0
	heading = aim.pitch
	heading = aim._mine
	heading = aim.clumsy()
	heading = aim.reaches()
	heading = aim.missing()
	var kept := [aim]
	Purr.set_input(null)
	marks()
	gives()
func _later(aim: Aim) -> void:
	await get_tree().create_timer(1.0).timeout
	heading = aim.yaw


func _joined(_player: int, aim: Aim) -> void:
	heading = aim.yaw


func _turn(aim: Aim) -> void:
	heading = aim.yaw


func waits(aim: Aim) -> void:
	await get_tree().create_timer(1.0).timeout
	heading = aim.yaw


func gives() -> Aim:
	return null


func _process(_delta: float) -> void:
	Simulated.absolute(heading)


func marks() -> void:
	Simulated.dont_extrapolate(heading)
	Simulated.accumulate(heading)
