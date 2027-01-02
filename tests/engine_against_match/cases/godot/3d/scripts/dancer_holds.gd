class_name DancerHolds
extends SimulatedIdentity

# Has fields that its clips set

enum Stance { OPEN, GUARDED, LOW }

@export var power := 1.0
@export var combo := 1
@export var blocking := false
@export var stance := Stance.OPEN
@export var aim := Vector3(1, 2, 3)
@export var tint := Color(0.2, 0.4, 0.6)
