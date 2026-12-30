class_name RigNode
extends SimulatedIdentity

@export var crate: CrateBody
@export var sibling: RigNode
@export var kept: Array[RigNode]


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if crate != null:
		reparent(crate)
		crate.reparent(self)
	if sibling != null:
		reparent(sibling)
		position = Vector3(1.0, 0.0, 0.0)
		quaternion = Quaternion.IDENTITY
		scale = Vector3.ONE
		sibling.reparent(self, true)
		sibling.position = Vector3.ZERO
	if not kept.is_empty():   # (one a call finds, too)
		kept[mini(1, 0)].reparent(self)
		kept[mini(1, 0)].position = Vector3.ZERO
		kept[mini(1, 0)].position.x += 1.0
