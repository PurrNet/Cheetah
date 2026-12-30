class_name Spikes
extends SimulatedArea3D

# `body as Boss` is none where the body is something else, as Godot's is

@export var watched: Node3D
@export var kept: Boss
@export var near: Array[Node3D]
var seen := 0
var last: Enemy


#@on(body_entered)
func _entered(body: Node3D) -> void:
	var boss := body as Boss
	if not boss:
		seen += 1
		return
	boss.rage += 1
	last = body as Enemy
	if (watched as Enemy) != null and is_instance_valid(watched as CharacterBody3D):
		seen += 2
	elif (nearest() as Boss):
		seen += 3


# One worked out by a call is worked out once, and in a loop's test each time round
#@simulate
func _step(_delta: float) -> void:
	last = nearest() as Boss
	while seen < 10 and (nearest() as Boss) == null:
		seen += 1
	strike(get_parent() as Enemy)
	last = only_boss(watched)


# ...in its turn, and only where Godot gets to it
#@simulate
func _turns(_delta: float) -> void:
	seen += first_of(near.size(), near.pop_back() as Enemy)
	last = null if seen > 3 else (nearest() as Boss)
	var other := null if near.is_empty() else near[0] as Boss
	match seen:
		1 when (nearest() as Boss) != null:
			seen = 100
	(nearest() as Boss).global_position += Vector3.UP
	if other:
		seen = 0


# What its type says already, what's asked for a member at once and what every node is have no test
#@on(body_exited)
func _exited(body: Node3D) -> void:
	last = kept as Enemy
	kept = kept as Boss
	watched = body as Node3D
	(body as Enemy).hp -= 1
	(body as Enemy).hurt((body as Boss).rage)
	var who := body as Character3D
	if who:
		who.stamina -= 1


# (no world is asked for)
func keep(node: Node3D) -> void:
	near.append(node as Node3D)


func nearest() -> Node3D:
	seen += 1
	return watched


func first_of(count: int, enemy: Enemy) -> int:
	return count if enemy else 0


func only_boss(node: Node3D) -> Boss:
	return node as Boss


func strike(enemy: Enemy) -> void:
	if enemy:
		enemy.hurt(5)
