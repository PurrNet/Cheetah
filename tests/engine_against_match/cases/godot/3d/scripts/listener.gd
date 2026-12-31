class_name Listener
extends SimulatedArea3D

# An area that turns its own Monitoring on after so many ticks, and off again

@export var on_at := 0
@export var off_at := 0
var ticks := 0
var came := 0
var went := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == on_at:
		monitoring = true
	if ticks == off_at:
		set_deferred("monitoring", false)


#@on(body_entered)
func _body_came(_body: Node3D) -> void:
	came += 1


#@on(body_exited)
func _body_went(_body: Node3D) -> void:
	went += 1
