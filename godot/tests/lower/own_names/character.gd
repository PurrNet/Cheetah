# Classes, parameters and locals called what the match calls a node's own things: its body, a character, a car, the clock
class_name Character
extends SimulatedCharacterBody3D

var jumps := 0
var body := 1.0
@export var next: Character


#@simulate
func _step(_delta: float) -> void:
	var layers := body + 1.0
	velocity = Vector3.UP * layers
	var filter := 0
	for i in range(3):
		filter += i
	jumps += filter
	move_and_slide()
	push(self, Vector3.UP)
	var character := next
	if character != null:
		character.velocity = Vector3.UP
		push(character, character.velocity)
	Simulated.view(func(): print(character, filter))


func push(body: Character, character: Vector3) -> void:
	velocity += character
	body.jumps += 1
	position += character * layers_of(body)


func layers_of(body: Character) -> float:
	return body.body
