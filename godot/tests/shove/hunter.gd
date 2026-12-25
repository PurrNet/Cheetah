## The bot: goes after whoever has the most coins, and throws them into the air
class_name Hunter
extends SimulatedRigidBody3D

@export var speed := 3.0
@export var game: Round
var hits := 0


func _ready() -> void:
	Simulated.on(tick, _chase)
	Simulated.on(body_entered, _on_body_entered)


func _chase(_delta: float) -> void:
	if game.state != Round.State.PLAYING:
		return
	var target: Shover = null
	for one in Simulated.find_all(Shover):
		if target == null or one.coins > target.coins:
			target = one
	if target == null:
		return
	var way := target.position - position
	way.y = 0.0
	linear_velocity = way.normalized() * speed


func _on_body_entered(body: Node3D) -> void:
	if game.state == Round.State.PLAYING and body is Shover:
		hits += 1
		var who := body as Shover
		who.apply_central_impulse(Vector3.UP * 6.0 * who.mass)
