class_name Sensor
extends SimulatedArea2D

# Counts what comes into it and what goes

@export var way := Vector2.ZERO
var came := 0
var went := 0


#@simulate
func _step(delta: float) -> void:
	position += way * delta


#@on(body_entered)
func _body_came(_body: Node2D) -> void:
	came += 1


#@on(body_exited)
func _body_went(_body: Node2D) -> void:
	went += 1
