class_name Unit
extends SimulatedIdentity

# What a class under this one writes again, wherever it's called from: a command, another node, a system, an `await`

@export var target: Unit
var hp := 10
var moves := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(spawned, _begin)
	Simulated.command(mend).with_sender()
	Simulated.command(rest).with_ownership()


# A command's helper, which Soldier writes again: a Soldier's `mend` runs its own
func mend(sender: int, by: int) -> void:
	if owner_id == sender:
		heal(by)
	moves += 1


func rest() -> void:
	heal(1)


func heal(by: int) -> void:
	hp += by


func strength() -> int:
	return hp


# One that is over at once here, and waits in Soldier
func flee(_by: int) -> void:
	hp -= 1


func settle(far: bool) -> void:
	if not far:
		hp += 1
	else:
		await get_tree().create_timer(0.5).timeout
	hp += 2


func nearest() -> Unit:
	return target


func _step(_delta: float) -> void:
	if target != null and target.strength() > 3:
		target.heal(2)


func _begin() -> void:
	await settle(true)
	if target != null:
		await target.flee(2)
		target.flee(1)
		await nearest().settle(false)
	await flee(3)
