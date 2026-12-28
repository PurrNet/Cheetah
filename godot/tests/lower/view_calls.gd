class_name Knight
extends SimulatedIdentity

# View calls: local functions that simulated code calls. On this node, on another and, a static one, on none

signal struck(amount: int)

var hp := 10
var rival: Knight


#@on(struck)
func _hurt(amount: int) -> void:
	var e: int = amount
	hp -= e
	_play_hit(amount)
	self._play_hit(amount, 2.0, "heavy")
	if rival != null:
		rival._cheer(0.5, Vector3(1, 2, 3))
	Knight._flash(hp)
	_flash(hp, true)
	if hp <= 0:
		_play_death()


#@view_call
func _play_hit(amount: int, loud := 1.0, kind := "light") -> void:
	(get_node("Hit") as AudioStreamPlayer).volume_db = loud * amount
	print(kind)


#@view_call
func _cheer(loud: float, at: Vector3) -> void:
	print(loud, at)


#@view_call
static func _flash(left: int, low: bool = false) -> void:
	print(left, low)


#@view_call @verified
func _play_death() -> void:
	(get_node("AnimationPlayer") as AnimationPlayer).play("death")
