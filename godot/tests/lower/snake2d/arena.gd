class_name Arena
extends SimulatedIdentity2D

# Another 2D node's place, read and set as a Vector2, its angle as a float, and snapped: what it is on the node itself

var nearest := 0.0
var turned := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	for snake: Snake in Simulated.find_all(Snake):
		nearest = position.distance_to(snake.position)
		turned = snake.rotation + snake.global_rotation_degrees
		snake.position = Vector2(4, 8)
		snake.position.y = 3.0
		snake.global_position += Vector2(1, 0)
		snake.rotation = 0.5
		snake.global_rotation_degrees += 10.0
		Simulated.snap(snake)
