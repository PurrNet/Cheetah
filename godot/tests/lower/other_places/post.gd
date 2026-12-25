class_name Post
extends SimulatedIdentity

# Where another node is, asked by a function of its own: in the world, whatever it's under

@export var next: Post
var seen := 0.0
var near := 0


func _ready() -> void:
	Simulated.on(tick, _look)


func height() -> float:
	return global_position.y


func apart(from: Vector3) -> float:
	return from.distance_to(global_position) + height()


func grow(by: Vector3) -> void:
	scale = by * near


func _look(_delta: float) -> void:
	seen = height()
	if next != null:
		seen += next.height() + next.apart(global_position)
		next.grow(next.global_position) # What's passed is read before the call has its place
	for one: Post in Simulated.find_all(Post):
		if one.height() > 2.0:
			near += 1
