## What a player does, set by a plain script and read by the match each tick. Extend it with a field for each thing the
## match needs: numbers, bools, vectors, enums and nodes of the match. A game may have several (`Move`, `Aim`), each set
## on its own, and a function takes those it wants.
##
##   class_name Aim
##   extends SimulatedInput
##
##   var yaw := 0.0
##   var fire := false
##
## Set it in a plain script's `_process`, where the mouse and the camera are:
##
##   aim.yaw -= mouse.x * 0.003
##   aim.fire = Input.is_action_pressed("fire")
##   Purr.set_input(aim)
##
## Take it as a parameter in simulated code. It is the input of the player who owns the node, on every machine:
##
##   func _step(_delta: float, aim: Aim) -> void:
##       quaternion = Quaternion(Vector3.UP, aim.yaw)
##
## A field that says what happened, like how many steps the mouse wheel turned or that a button was pressed, adds up between
## two ticks and is in one of them alone. Say which in `_init`:
##
##   var steps := 0
##
##   func _init() -> void:
##       Simulated.accumulate(steps)
##
## A field whose name starts with `_` stays on this machine.
class_name SimulatedInput
extends RefCounted
