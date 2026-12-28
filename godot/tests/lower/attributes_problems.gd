class_name AttributesProblems
extends SimulatedIdentity

signal damaged(amount: int)

#@simulate
var hp := 3
#@position
#@position
var aim := Vector3.ZERO
var _flash := 0.0   #@position

#@simulated
func _a(_delta: float) -> void:
	hp += 1

# @simulate
func _b(_delta: float) -> void:
	_flash = 1.0

##@on(damaged)
func _c(_delta: float) -> void:
	_flash = 1.0

#@on
func _d() -> void:
	hp += 1

#@simulate()
func _e() -> void:
	hp += 1

#@on("damaged")
func _f() -> void:
	hp += 1

#@on_changed("hp")
func _g() -> void:
	hp += 1

#@on(tick)
func _h() -> void:
	hp += 1

#@after(_b)
func _i() -> void:
	hp += 1

#@on(damaged) @with_ownership
func _j() -> void:
	hp += 1

#@on(damaged) @verified
func _k() -> void:
	hp += 1

#@command @simulate
func _l() -> void:
	hp += 1

#@simulate @local
func _m() -> void:
	hp += 1

#@on(damaged) @local @after(_b)
func _n() -> void:
	hp += 1

#@on(damaged) @on(damaged)
func _o() -> void:
	hp += 1

#@simulate
func _process(_delta: float) -> void:
	pass

#@simulate after(_b)
func _p() -> void:
	hp += 1

#@on(damaged
func _q() -> void:
	hp += 1

#@simulate
#@simulate
func _r() -> void:
	hp += 1

class Part:
	#@simulate
	func _s() -> void:
		pass

func plain() -> void:
	#@simulate
	hp += 1

#@match_result
func _t() -> void:
	hp += 1

#@absolute
