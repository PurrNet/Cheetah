class_name AttributesMeant
extends SimulatedIdentity
# Attributes that read well and mean nothing here

signal damaged(amount: int)

var hp := 3
#@absolute
var yaw := 0.0
#@position
var _mine := 0.0
#@match_result
var score := 0


func _ready() -> void:
	Simulated.on(tick, _twice)
	Simulated.local(damaged, _seen)


#@simulate
func _twice(_delta: float) -> void:
	hp += 1


#@on(damaged) @local
func _seen(_amount: int) -> void:
	pass


#@on(shot)
func _a() -> void:
	hp += 1


#@on_changed(health)
func _b() -> void:
	hp += 1


#@simulate @after(_nothing)
func _c() -> void:
	hp += 1


#@on(shown)
func _d() -> void:
	hp += 1


#@on(early_spawned) @local
func _e() -> void:
	pass


#@command
func open() -> void:
	hp += 1


#@command @sender
func shut() -> void:
	hp += 1


#@on(Nowhere.gone)
func _f() -> void:
	hp += 1


#@on(damaged)
#@on(damaged) @local
func _g(_amount: int) -> void:
	hp += 1


func _tick(_delta: float) -> void:
	hp += 1


func _on_damaged(_amount: int) -> void:
	hp += 1
