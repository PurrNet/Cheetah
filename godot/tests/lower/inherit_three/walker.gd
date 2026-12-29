class_name Walker
extends SimulatedIdentity

# Three scripts deep: a tick copied for Runner, for the helper it writes again, runs for a Runner and not for the
# scripts under it that have a copy (Sprinter) or a tick (Racer) of their own
var steps := 0


#@simulate
func _walk(_delta: float) -> void:
	stride()


func stride() -> void:
	steps += 1
