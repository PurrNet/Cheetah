class_name Attributes
extends SimulatedCharacterBody3D
# What is written above functions and fields: several on a line or on lines of their own, with commas between them, comments
# after them and beside them, and Godot's own annotations under them

signal damaged(amount: int)
signal healed
signal moved

#@position
var aim := Vector3.ZERO
#@rotation   # the short way round
@export var turn := 0.0
var hp := 3
var _flash := 0.0

# Not one: it's in a text, in a comment, and after a `#`
const SAID := """
#@simulate
"""
# #@simulate


#@simulate
#@after(_look)
func _move(delta: float) -> void:
	position += aim * delta


#@simulate, @before(Stages.PHYSICS)
@warning_ignore("unused_parameter")
func _look(delta: float) -> void:
	turn += 0.1


## Both signals
#@on(healed) @on(moved)
# and as it's made
#@on(spawned)
#@on(self.destroyed)
func _any() -> void:
	hp = 3


#@on(damaged)   # in the match
func _hurt(amount: int) -> void:
	hp -= amount


#@on(damaged) @local
#@on(damaged) @local @verified
func _show(_amount: int) -> void:
	_flash = 1.0


#@on_changed(hp) @after(_count_two)
func _count() -> void:
	turn = 1.0


#@on_changed(hp)
func _count_two() -> void:
	turn = 2.0


#@command @with_ownership @sender @secret @dev
func rename(_sender: int, to: int) -> void:
	hp = to
