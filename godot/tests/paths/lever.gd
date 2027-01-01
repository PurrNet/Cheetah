class_name RigLever
extends SimulatedIdentity

# Test-only: finds nodes of its scene by their paths, each way GDScript has (rig.tscn)

@onready var door: RigDoor = $"../Door"
@onready var inferred := $"../Door"
@onready var spot: Marker3D = %Spot
@onready var latch: RigLatch = $"../Door/Latch"
@onready var both: Array[Node3D] = [$"../Door", %Spot]
var ticks := 0
var seen := Vector3.ZERO
var under := Vector3.ZERO
var second := Vector3.ZERO
var left := -1


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks != 10:
		return
	door.turn()
	inferred.turn()
	get_node("../Door").turn()
	$"../Door".turns += 1
	get_parent().get_node("Door").turn()
	var held := $"../Door" as RigDoor
	held.turn()
	latch.keys -= 1
	$"../Door/Latch".keys -= 1
	left = latch.keys
	%Spot.position += Vector3(0, 0, 2)
	seen = spot.global_position
	under = $Under/Tip.global_position
	second = both[1].global_position


func _process(_delta: float) -> void:
	$Shown.visible = true
