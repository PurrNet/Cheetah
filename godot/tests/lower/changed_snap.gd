class_name ForgeNode
extends SimulatedIdentity

static var alloy_bonus := 0
var heat := 0.0
#@position
var crane_tip := Vector3.ZERO
var transitions := 0
var _last_delta := 0.0


#@simulate
func _step(_delta: float) -> void:
	heat += 5.0
	if heat > 50.0:
		position = Vector3.ZERO
		crane_tip = Vector3.ZERO
		Simulated.snap(self)
		heat = 0.0
		Simulated.snap(heat)


#@on_changed(heat)
func _on_heat_changed(old_heat: float, new_heat: float) -> void:
	if new_heat > old_heat:
		transitions += 1


#@on_changed(heat)
func _on_heat_reset(_before: float, new_heat: float) -> void:
	if new_heat == 0.0:
		alloy_bonus += 1


#@on_changed(heat) @local
func _on_heat_local(old_heat: float, new_heat: float) -> void:
	_last_delta = new_heat - old_heat


#@on_changed(heat) @local @verified
func _on_heat_verified(new_heat: float) -> void:
	_last_delta = new_heat


#@on_changed(alloy_bonus)
func _on_bonus_changed(new_bonus: int) -> void:
	if new_bonus > 0:
		transitions += 10
