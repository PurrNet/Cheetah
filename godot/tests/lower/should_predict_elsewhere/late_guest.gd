class_name LateGuest
extends Kind

# Kind asks `_kind` of each, and a LateGuest's own `_kind` is its tick

var target := 0


#@simulate
func _kind(_delta: float) -> void:
	target += 1
