class_name Bender
extends SimulatedIdentity2D
# A 2D game with no body in it: a node named by the addon's own type is a 2D one, whose turn is an angle

@export var limb: SimulatedIdentity2D
var seen := Vector2.ZERO
var turned := 0.0


func _ready() -> void:
	Simulated.on(tick, _bend)


func _bend(_delta: float) -> void:
	if limb != null:
		limb.rotation += 0.5
		limb.position = Vector2(1, 2)
		seen = limb.global_position
		turned = limb.global_rotation
