class_name Mixer
extends SimulatedIdentity
# Colors made from text or from another color, the turn from one direction to another, and vectors by their order, each
# answer added to `said`. made_values.answers has them, and is held to both sides as data.gd's are

var said: Array[int] = []
var tint := Color.RED
var slope := Vector3(3, -1, 2.5)
var cell := Vector2i(1, 5)
var sack := Sack.new()


# An `owner` of the game's own, which is no node's: read where the line reads it
class Sack:
	var owner: int = 1


func add_color(c: Color) -> void:
	said.append(int(round(c.r * 1000.0)))
	said.append(int(round(c.g * 1000.0)))
	said.append(int(round(c.b * 1000.0)))
	said.append(int(round(c.a * 1000.0)))


func add_turn(q: Quaternion) -> void:
	said.append(int(round(q.x * 1000.0)))
	said.append(int(round(q.y * 1000.0)))
	said.append(int(round(q.z * 1000.0)))
	said.append(int(round(q.w * 1000.0)))


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	add_color(Color("ff8800"))
	add_color(Color("#f808"))
	add_color(Color("light blue"))
	add_color(Color("orange", 0.25))
	add_color(Color(tint, 0.5))
	add_color(Color(tint if tint.r < 0.5 else Color.GRAY, 0.75))
	add_color(Color(tint))
	add_turn(Quaternion(Vector3(2, 3, 6), slope))
	add_turn(Quaternion(Vector3.UP, Vector3.DOWN))
	add_turn(Quaternion(Vector3.RIGHT, Vector3.LEFT))
	add_turn(Quaternion(Vector3.UP * 2.0, Vector3.UP * 5.0))
	said.append(1 if cell < Vector2i(2, 0) else 0)
	said.append(1 if cell < Vector2i(1, 5) else 0)
	said.append(1 if cell <= Vector2i(1, 5) else 0)
	said.append(1 if slope > Vector3(3, -2, 9) else 0)
	said.append(1 if slope >= slope + Vector3.BACK else 0)
	var was := sack.owner
	sack.owner = 3
	said.append(was)
