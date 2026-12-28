class_name Enemy
extends SimulatedRigidBody3D

# The parent: its _tick, handler and command run for every Enemy, a Minion's too, and a Boss's where Boss doesn't
# write them again

signal hurt(amount: int)

const SPEED := 2.0
var hp := 3


#@simulate
func _step(_delta: float) -> void:
	hp = maxi(hp, 0)
	if hp == 0:
		mend()


# Calls heal(), which a Minion writes again: a Minion runs its own copy of this and of _step, calling its heal
func mend() -> void:
	heal()


#@on(hurt)
func _hurt(amount: int) -> void:
	hp -= amount


func heal() -> void:
	hp += 1


#@command @sender
func taunt(_sender: int, by: int) -> void:
	hp += by
