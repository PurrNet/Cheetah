# ...and after the class itself, one that extends it, or what the match hands for another class
class_name Enemy
extends SimulatedIdentity

signal hurt(time: float, enemy: Enemy)

static var total := 0
@export var next: Enemy
var health := 5.0
var body := 1.0
var seen: Array[Enemy]


#@simulate
func _step(time: float) -> void:
	health -= time
	var enemy := next
	if enemy != null:
		enemy.health += health
		push(enemy, 2.0, self)
	for world in seen:
		world.health += 1.0
	var every_enemy := 0
	for boss in Simulated.find_all(Enemy):
		every_enemy += 1
		boss.body += time
	var physics := {"a": 1}
	for layers in physics:
		total += physics[layers] + layers.length()
	var my_enemy := 3
	total += my_enemy + every_enemy
	hurt.emit(time, self)
	print("body %d" % total)
	match total:
		1:
			pass
		var filter when filter > 3:
			total = filter - 1
	global_position = Vector3.UP * time + global_position


func push(transform: Enemy, time: float, me: Enemy) -> void:
	transform.health -= time * Match.time_scale
	me.health += health
	position = transform.position * time + Vector3.ONE


#@on(hurt)
func _hurt(time: float, enemy: Enemy) -> void:
	enemy.health -= time
	time += 1.0
	health += time


#@command @sender
func ask(sender: int, body: float, enemy: Enemy) -> void:
	health = body
	if enemy != null:
		enemy.health = body


#@command @with_ownership
func tell(sender: float) -> void:
	health = sender
