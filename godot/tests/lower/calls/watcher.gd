class_name Watcher
extends SimulatedIdentity

# Another node's helpers called: a typed field's, an inherited one on a child's, a find_all row's

var guard: Guard
var elite: Elite
var alive := false
var power := 0.0
var standing := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if guard != null:
		alive = guard.is_alive()
		power = guard.strength(2.0) + guard.height()
	if elite != null and elite.is_alive():
		power += elite.strength(1.0)
	standing = 0
	for g: Guard in Simulated.find_all(Guard):
		if g.is_alive():
			standing += 1
	# Changed from here: a Guard's helpers that change it (an Elite runs its own `wound`), and its place set
	if guard != null:
		guard.wound(1)
		guard.shove()
		guard.global_position = Vector3(0.0, 5.0, 0.0)
		guard.quaternion *= Quaternion.IDENTITY
