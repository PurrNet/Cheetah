extends Node3D
func _step(animator: PurrAnimator) -> void:
	animator.set_float("Sped", 1.0)
	animator.set_float("Hit", 1.0)
	animator.play("Idel")
