class_name Course
extends SimulatedIdentity

# A field a find_all loop changes on another node reads back what it set, in the same pass

var total := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	for ball: Ball in Simulated.find_all(Ball):
		ball.strokes += 1
		ball.speed.x = 2.0
		if ball.strokes > ball.best:
			ball.best = ball.strokes
		total += ball.strokes + int(ball.speed.x)
