class_name Gun
extends SimulatedIdentity
## What another node spawned earlier in the same tick: it is there for an `if` once its values can be read, never
## before, when they would read 0 and what is written would be lost

const BULLET := preload("res://bullet.tscn")

var kept: Bullet
var any: SimulatedIdentity
var mine := 0


#@simulate
func _step(_delta: float) -> void:
	var made := BULLET.instantiate() as Bullet
	add_sibling(made)
	kept = made
	any = made
	if kept:   # Its own is there at once
		mine = kept.speed
