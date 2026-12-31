class_name Roller
extends SimulatedIdentity

# Moves and turns nodes that a call finds, whose angles are kept: each is found once, however often the line's Purr names it

var arm: Arm
var leg: Arm
var all: Array[Arm] = []
var trace := 0
var turns := 0


#@on(spawned)
func _begin() -> void:
	for one: Arm in Simulated.find_all(Arm):
		arm = one
		leg = one
		all.append(one)


func pick(k: int) -> Arm:
	trace = trace * 10 + k
	return arm


func at(k: int) -> Vector3:
	trace = trace * 10 + k
	return Vector3(k, 0, 0)


func amount(k: int) -> float:
	trace = trace * 10 + k
	return k * 0.5


func is_so(k: int) -> bool:
	trace = trace * 10 + k
	return k > 1


#@simulate
func _spin(delta: float) -> void:
	arm.rotation.y += delta
	if arm.rotation.y > 7.0:
		arm.rotation.y -= 7.0
		turns += 1


#@simulate
func _move(_delta: float) -> void:
	pick(1).global_position = at(2)
	if is_so(3):
		pick(4).global_position += at(5)
	(pick(1) if is_so(2) else pick(3)).global_position = at(4)
	pick(5).global_position.y = amount(6)
	all[pick(7).shots].global_position = at(8)
	pick(1).rotate_y(amount(2))
	pick(3).look_at(at(4))
	pick(5).translate(at(6))
	pick(7).quaternion = Quaternion.IDENTITY


#@simulate
func _hang(_delta: float) -> void:
	pick(1).reparent(leg)
	if is_so(2):
		pick(3).reparent(pick(4))
	all[trace % 2].reparent(leg)
	pick(5).reparent(leg, false)
	arm.reparent(leg)
