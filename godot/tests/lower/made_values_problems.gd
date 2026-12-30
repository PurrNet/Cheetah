class_name Mixed
extends SimulatedIdentity
# Text the match can't make a color of

var shade := "ff8800"
var tint: Color


#@simulate
func _step(_delta: float) -> void:
	tint = Color(shade)
	tint = Color("oringe")
