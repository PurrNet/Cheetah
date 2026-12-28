class_name Wolf
extends SimulatedIdentity

var x := 0.0


#@simulate
func _prep(_delta: float) -> void:
	x += 1.0


#@simulate @after(_prep) @after(Player)
func _chase(delta: float) -> void:
	x += delta * 2.0


#@on(spawned)
func _howl() -> void:
	x = 2.0
