# A game whose lines the lowering loses once it's broken on purpose (tests/lost_lines.gd), which the comments name
class_name Gate
extends SimulatedIdentity

var open := 0
var shots := 0
var speed := 0.0


#@simulate
func play(_delta: float) -> void:
	var left := 3
	while left > 0: # lost: early
		left -= 1 # lost: early
	if open > 2:
		open = 0
		shots = 1 # lost: skips
	else:
		open += 1 # lost: half
	fire(2) # lost: refused
	shots = int(speed) # lost: gives_up
	speed = absf(speed) # wrong: misnames
	if open > 3 and bump(1) or open > 4 and bump(2): # lost: one_side:18, one_side:42
		shots = 0
	var other := preload("res://gate.tscn").instantiate() as Gate
	other.open = shots
	add_child(other) # lost: unspawned


func fire(by: int) -> void:
	shots += by


func bump(by: int) -> bool:
	open += by
	return open > 5
