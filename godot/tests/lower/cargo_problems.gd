class_name CargoPod
extends SimulatedRigidBody2D

const COLORS := [Color.RED]
const CELLS: Array[Vector2i] = [Vector2i(1, 0)]

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	var weight := mass
	var other := self.mass
