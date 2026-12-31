class_name RepairBlaze
extends RepairBurning

# Test-only: a component that extends another, which the one that extends it goes with.

var heat := 0


#@simulate
func _heat(_delta: float) -> void:
	heat += 2
