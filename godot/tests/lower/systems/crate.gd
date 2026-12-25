class_name Crate
extends SimulatedRigidBody3D

var tag_len := 0
var is_elite := false
var score_sum := 0
var _flash := 0.0


func _ready() -> void:
	Simulated.command(tag).with_sender()


func tag(_sender: int, label: String, scores: Array[int], weights: PackedFloat32Array) -> void:
	tag_len = label.length() + weights.size()
	is_elite = label == "elite"
	for s in scores:
		score_sum += s
	Simulated.view(func(): _flash = 0.25)
	Simulated.view_verified(func(): _flash = 1.0)
