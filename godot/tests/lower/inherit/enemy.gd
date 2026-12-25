class_name Enemy
extends SimulatedRigidBody3D

# The parent: its _tick, handler and command run for every Enemy, a Minion's too, and a Boss's where Boss doesn't
# write them again

signal hurt(amount: int)

const SPEED := 2.0
var hp := 3


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(hurt, _hurt)
	Simulated.command(taunt).with_sender()


func _step(_delta: float) -> void:
	hp = maxi(hp, 0)
	if hp == 0:
		mend()


# Calls heal(), which a Minion writes again: a Minion runs its own copy of this and of _step, calling its heal
func mend() -> void:
	heal()


func _hurt(amount: int) -> void:
	hp -= amount


func heal() -> void:
	hp += 1


func taunt(_sender: int, by: int) -> void:
	hp += by
