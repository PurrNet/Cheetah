class_name Sign
extends SimulatedIdentity
# Text as Godot writes it: the sides strip_edges takes, a color and rects, each answer added to `said`. written.answers
# has them, and is held to both sides as data.gd's are

const PAINT := Color(0.25, 0.5, 0.75, 0.5)
const PLACE := Rect2(1.5, 2.5, 3.5, 4.5)

var said: Array[int] = []
var words := "  hi  "
var left := false


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	said.append(words.strip_edges().length())
	said.append(1 if words.strip_edges(false, true) == "  hi" else 0)
	said.append(1 if words.strip_edges(true, false) == "hi  " else 0)
	said.append(1 if words.strip_edges(false) == "  hi" else 0)
	said.append(words.strip_edges(false, false).length())
	said.append(1 if words.strip_edges(left, not left) == "  hi" else 0)
	said.append(1 if str(PAINT) == "(0.25, 0.5, 0.75, 0.5)" else 0)
	said.append(1 if str(PLACE) == "[P: (1.5, 2.5), S: (3.5, 4.5)]" else 0)
	said.append(1 if str(Rect2i(1, 2, 3, 4)) == "[P: (1, 2), S: (3, 4)]" else 0)
	said.append(1 if str(AABB(Vector3(0.5, 1.5, 2.5), Vector3(3.5, 4.5, 5.5))) == "[P: (0.5, 1.5, 2.5), S: (3.5, 4.5, 5.5)]" else 0)
	said.append(1 if "%s at %s" % [PAINT, PLACE] == "(0.25, 0.5, 0.75, 0.5) at [P: (1.5, 2.5), S: (3.5, 4.5)]" else 0)
