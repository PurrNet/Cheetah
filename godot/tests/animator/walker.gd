class_name RootWalker
extends SimulatedCharacterBody3D

# Test-only: a character its animation walks, 4 m in rig.tscn's clip, the way it faces

@onready var anim: PurrAnimator = $PurrAnimator
@export var muzzle: SimulatedIdentity   # half a meter in front of the bone Tip
@export var point: Marker3D   # with no script, where the muzzle is
@export var deep: Marker3D   # under it, and moved there by code
@export var hand: Node3D   # the BoneAttachment3D over the actor's Grip
@export var mast: Node3D   # the BoneAttachment3D of a bone, which _raise turns
var walking := false
var aimed := Vector3.ZERO
var pointed := Vector3.ZERO
var deepest := Vector3.ZERO
var handed := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(tick, _raise).after(Stages.ANIMATION)


func _step(_delta: float) -> void:
	walking = anim.get_current_state_info(0).is_name("Walk")
	if muzzle != null:
		aimed = muzzle.global_position
	if point != null and deep != null and hand != null:
		deep.position = Vector3(0, 0.25, 0)
		pointed = point.global_position
		deepest = deep.global_position
		handed = hand.global_position


# From where the animation has the bone, each tick anew: it never adds up
func _raise(_delta: float) -> void:
	if mast != null:
		mast.quaternion = mast.quaternion * Quaternion(Vector3(0, 0, 1), 0.5)
