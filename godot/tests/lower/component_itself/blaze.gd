class_name Blaze
extends Burning

var heat := 0


#@simulate
func _heat(_delta: float) -> void:
	heat += 1
	if heat == 5:
		queue_free()
