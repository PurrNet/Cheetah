class_name Hero
extends SimulatedIdentity
# What did before the attributes: it lowers as it did, and each call is told as the attribute it is (old_calls.warned).
# old_calls/hero.updated is what Update Scripts makes of it

signal damaged(amount: int)
signal healed

var hp := 3
var aim := Vector3.ZERO
var turn := 0.0
static var winner := 0
static var scores: Dictionary[int, int] = {}
var _flash := 0.0


func _ready() -> void:
	Simulated.position(aim)
	Simulated.rotation(turn)
	Simulated.match_result(winner, scores)
	# Aims before it moves, wherever the two are written
	Simulated.on(tick, _aim)
	Simulated.on(tick, _move)   # each tick
	Simulated.on(tick, _early).before(Stages.TICK)
	Simulated.on(tick, _late).after(Stages.PHYSICS)
	Simulated.on(damaged, _hurt)
	Simulated.on(healed, _hurt_none)
	Simulated.on(Simulated.player_joined, _join)
	Simulated.changed("hp", _on_hp)
	Simulated.local(damaged, _show)
	Simulated.verified(damaged, _confirm)
	Simulated.changed_local("hp", _show_hp)
	Simulated.changed_verified("hp", _confirm_hp)
	Simulated.view_call(_play)
	Simulated.view_call_verified(_play_late)
	Simulated.command(rename).with_ownership()
	Simulated.command(report).with_sender().secret()
	Simulated.command(cheat).with_sender().dev()
	Simulated.command(zoom).dev().local()
	_flash = 1.0


## Moves it.
func _move(delta: float) -> void:
	position += aim * delta


func _aim(delta: float, input: Look) -> void:
	turn += input.yaw * delta
	aim = Vector3(turn, 0, 0)


func _late(_delta: float) -> void:
	hp += 1


func _early(_delta: float) -> void:
	winner = hp


func _hurt(amount: int) -> void:
	hp -= amount
	_play(amount)
	_play_late()


func _hurt_none() -> void:
	hp = 3


func _join(player: int) -> void:
	scores[player] = 0


func _on_hp(before: int, after: int) -> void:
	if after < before:
		healed.emit()


func _show(amount: int) -> void:
	_flash = amount


func _confirm(_amount: int) -> void:
	_flash = 0.0


func _show_hp(now: int) -> void:
	_flash = now


func _confirm_hp(now: int) -> void:
	_flash = now


func _play(amount: int) -> void:
	_flash = amount


func _play_late() -> void:
	_flash = 0.0


func rename(to: int) -> void:
	hp = to


func report(_sender: int, whom: int) -> void:
	hp = whom


func cheat(_sender: int) -> void:
	hp = 100


func zoom(by: float) -> void:
	_flash = by
