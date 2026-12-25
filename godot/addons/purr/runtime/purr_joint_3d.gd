@icon("res://addons/purr/icons/PurrJoint3D.svg")
## Makes a Godot [Joint3D] breakable, or rigid with [member fixed].
## Add a [PurrJoint3D] as a child of the joint, or set the metadata [code]purr_break_force[/code] and
## [code]purr_break_torque[/code] on it. When it breaks, both bodies get
## [signal SimulatedRigidBody3D.joint_broke] (GDScript) or [code][On&lt;Events.JointBroke&gt;][/code] (C#).
class_name PurrJoint3D
extends Node

## Force in newtons that breaks the joint. 0 never breaks.
@export var break_force: float = 0.0

## Torque in newton-meters that breaks the joint. 0 never breaks.
@export var break_torque: float = 0.0

## Makes the parent joint fully rigid.
@export var fixed: bool = false
