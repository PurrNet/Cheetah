class_name Seeker
extends SimulatedIdentity

# Another node used with no test of it, each a function, and tested in each way GDScript has. untested.untested is what
# purrc says of them: the first untested use of each in a function

@export var target: Health
@export var spare: Health
@export var plain: Marker
@export var all: Array[Health]
var read := 0.0
var at := Vector3.ZERO
var turn := Quaternion.IDENTITY
var sees := false


func _ready() -> void:
	Simulated.rotation(turn)
	Simulated.on(tick, _reads)
	Simulated.on(tick, _changes)
	Simulated.on(tick, _calls)
	Simulated.on(tick, _asks)
	Simulated.on(tick, _chain)
	Simulated.on(tick, _elements)
	Simulated.on(tick, _places)
	Simulated.on(tick, _turns)
	Simulated.on(tick, _axes)
	Simulated.on(tick, _moves)
	Simulated.on(tick, _bodies)
	Simulated.on(tick, _owners)
	Simulated.on(tick, _frees)
	Simulated.on(tick, _hangs)
	Simulated.on(tick, _hangs_there)
	Simulated.on(tick, _counts)
	Simulated.on(tick, _hides)
	Simulated.on(tick, _shows)
	Simulated.on(tick, _if)
	Simulated.on(tick, _valid)
	Simulated.on(tick, _returns)
	Simulated.on(tick, _returns_not)
	Simulated.on(tick, _both)
	Simulated.on(tick, _either)
	Simulated.on(tick, _kept)
	Simulated.on(tick, _loops)
	Simulated.on(tick, _walks)
	Simulated.on(tick, _finds)
	Simulated.on(tick, _helped)
	Simulated.on(tick, _tested_places)
	Simulated.on(tick, _tested_changes)
	Simulated.on(tick, _looks)
	Simulated.on(tick, _acts)
	Simulated.on(tick, _filters)


func _reads(_delta: float) -> void:
	read = target.hp


func _changes(_delta: float) -> void:
	target.hp -= 1.0
	spare.hp = 3.0


func _calls(_delta: float) -> void:
	target.hurt(1.0)


func _asks(_delta: float) -> void:
	if target.lives():
		read = 1.0


func _chain(_delta: float) -> void:
	read = target.next.hp


func _elements(_delta: float) -> void:
	for each in all:
		read += each.hp
	for i in all.size():
		read += all[i].hp


func _places(_delta: float) -> void:
	at = target.global_position
	at += plain.position


func _turns(_delta: float) -> void:
	turn = plain.quaternion
	turn = target.global_basis.get_rotation_quaternion()


func _axes(_delta: float) -> void:
	at = plain.to_local(Vector3.ZERO)
	at += target.global_basis.x


func _moves(_delta: float) -> void:
	target.global_position = Vector3.UP
	plain.rotate_y(1.0)


func _bodies(_delta: float) -> void:
	target.apply_central_impulse(Vector3.UP)
	spare.linear_velocity = Vector3.ZERO


func _owners(_delta: float) -> void:
	if plain.owner_id == 1:
		read = 1.0


func _frees(_delta: float) -> void:
	target.queue_free()


func _hangs(_delta: float) -> void:
	plain.reparent(self)


func _hangs_there(_delta: float) -> void:
	reparent(plain)


func _counts(_delta: float) -> void:
	read = plain.get_child_count()


func _hides(_delta: float) -> void:
	Visibility.set_group(plain, Visibility.create_group(Audience.none))
	Visibility.set_component(target, Health, Audience.none)


func _shows(_delta: float) -> void:
	Visibility.reset_component(target, Health)


# ---- Tested ----

func _if(_delta: float) -> void:
	if target:
		read = target.hp
	if spare != null:
		spare.hp -= 1.0


func _valid(_delta: float) -> void:
	if is_instance_valid(target):
		target.hurt(1.0)
	if not is_instance_valid(spare):
		return
	spare.hurt(1.0)


func _returns(_delta: float) -> void:
	if not target:
		return
	read = target.hp
	if target.lives():
		target.hurt(1.0)


func _returns_not(_delta: float) -> void:
	if target == null or not is_instance_valid(spare):
		return
	read = target.hp + spare.hp


func _both(_delta: float) -> void:
	if target and target.hp > 0.0:
		target.hp -= 1.0
	if is_instance_valid(target) and is_instance_valid(target.next):
		read = target.next.hp


func _either(_delta: float) -> void:
	read = target.hp if target else 0.0


func _kept(_delta: float) -> void:
	var now := target
	if now == null:
		return
	now.hp -= 1.0
	var has := is_instance_valid(spare)
	if has:
		read = spare.hp


func _loops(_delta: float) -> void:
	for each in all:
		if not is_instance_valid(each):
			continue
		read += each.hp


func _walks(_delta: float) -> void:
	var now := target
	while is_instance_valid(now):
		read += now.hp
		now = now.next


func _finds(_delta: float) -> void:
	var best: Health = null
	for each: Health in Simulated.find_all(Health):
		if best == null or each.hp < best.hp:
			best = each
	if best != null:
		best.hurt(1.0)


func _helped(_delta: float) -> void:
	if has_target():
		read = target.hp


func _tested_places(_delta: float) -> void:
	if not is_instance_valid(target) or not plain:
		return
	target.global_position = plain.global_position + target.global_basis.x
	turn = plain.quaternion
	at = plain.to_local(target.global_position)
	target.apply_central_impulse(Vector3.UP)


func _tested_changes(_delta: float) -> void:
	if not is_instance_valid(plain) or not is_instance_valid(target):
		return
	read = plain.get_child_count()
	reparent(plain)
	Visibility.set_group(plain, Visibility.create_group(Audience.none))
	Visibility.set_component(target, Health, Audience.none)
	Visibility.reset_component(target, Health)
	target.queue_free()


func _looks(_delta: float) -> void:
	sees = is_instance_valid(target)


func _acts(_delta: float) -> void:
	if sees:
		read = target.hp


func _filters(_delta: float) -> void:
	for each in all.filter(func(one: Health) -> bool: return is_instance_valid(one) and one.hp > 0.0):
		read += each.hp


func has_target() -> bool:
	return target != null
