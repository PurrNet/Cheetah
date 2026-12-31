class_name ArmHolder
extends SimulatedIdentity

@export var held: Arm
@export var spare: BladeArm
@export var rack: Array[Arm]
var hurt := 0
var far := 0.0
var id := "x"


#@simulate
func _step(_delta: float) -> void:
	if held == null:
		return
	hurt = held.hit(2) + held.twice(1)
	far = held.reach()
	held.land(self)
	held.land(self, 3)
	if held is BladeArm:
		hurt += held.edge + held.cut() + held.damage
		spare = held
	if held is not BowArm:
		hurt += 1
	var great := held as GreatBlade
	if great:
		far += great.weight + great.length + great.reach()
	held = spare
	if spare is Arm and not spare is GreatBlade:
		hurt += spare.hit(1)
	for arm in rack:
		if arm is BowArm:
			hurt += (arm as BowArm).length
	rack.append(spare)
	var best := held if hurt > 3 else spare
	hurt += best.damage
	spare = load("res://great_blade/%s.tres" % id)
	held = load("res://great_blade/first.tres")
	held = load("res://arm/%s.tres" % id)
	spare = load("res://arm/%s.tres" % id) as GreatBlade


#@command @with_ownership
func pick(blade: BladeArm) -> void:
	spare = blade
