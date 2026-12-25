class_name Player
extends SimulatedIdentity

# The player's input a plain script sets, as a parameter: of the tick, wherever it's written, of a handler of the node,
# and handed on to helpers, this node's and another's

signal hurt(amount: int)

var heading := 0.0
var shots := 0
var crouch := false
var reach := Aim.REACH
var mark: Player


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(hurt, _hurt)


func _step(delta: float, aim: Aim) -> void:
	heading = aim.yaw
	position += aim.wish(4.0) * delta
	steer(aim, delta)
	crouch = aim.stance == Aim.Stance.CROUCH or aim.crouched()
	var now := aim
	if now.target != null:
		now.target.follow(aim)
		mark = now.target
	if aim.fire:
		shots += 1
		Simulated.view(func() -> void: print(aim.yaw, " ", shots))


func _hurt(amount: int, aim: Aim) -> void:
	shots -= amount + aim.slot


func steer(aim: Aim, delta: float) -> void:
	position.y += aim.move.x * delta


func follow(aim: Aim) -> void:
	heading = aim.yaw
