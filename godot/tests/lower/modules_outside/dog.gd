class_name Dog
extends SimulatedIdentity

# Classes and functions of scripts the match has nothing of: each error says how the script becomes one it has
var bark := Cooldown.new()
var sit: Cooldown = null
var tricks: Array[Cooldown] = []
var nap := Modules.Cooldown.new()
var hp := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	hp += Rules.hurt(3)
