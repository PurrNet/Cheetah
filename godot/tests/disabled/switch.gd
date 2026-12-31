class_name RigSwitch
extends SimulatedIdentity

# Test-only: sets the `process_mode` of the rig's other nodes (rig.tscn)

@export var counter: RigCounter
@export var above: RigCounter
@export var mover: RigCounter
@export var saved: RigCounter
@export var dozer: RigDozer
@export var door: RigDoor
@export var ball: RigidBody3D
@export var trap: RigTrap         # Saved with its Monitoring off
@export var eye: RayCast3D       # Under `above`, looking at the ball on the door
@export var watch: RayCast3D     # The same look, never disabled
@export var guard: PackedScene
@export var sleeper: PackedScene
@export var pooled: PackedScene
var ticks := 0
var read_back := -1     # `process_mode` in the tick that sets it, which has it at once
var could := false      # ...and `can_process()`, which has it from the next
var could_after := true
var eye_sees := false
var trap_was := true   # Its `monitoring` as its scene has it, and once it's set
var trap_is := false
var watch_sees := false


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		trap_was = trap.monitoring
		trap.monitoring = true
		trap_is = trap.monitoring
	if ticks == 60:
		trap.set_deferred("monitoring", false)
	if ticks == 70:
		trap.set_collision_mask_value(2, true)   # Which it's deaf to while its Monitoring is off
	if ticks == 90:
		trap.monitoring = not trap.monitoring
	eye_sees = eye.is_colliding()
	watch_sees = watch.is_colliding()
	if ticks == 30:
		counter.process_mode = Node.PROCESS_MODE_DISABLED
		read_back = counter.process_mode
		could = counter.can_process()
		above.process_mode = Node.PROCESS_MODE_DISABLED
		door.process_mode = PROCESS_MODE_DISABLED
		ball.set_deferred("process_mode", Node.PROCESS_MODE_DISABLED)
	if ticks == 31:
		could_after = counter.can_process()
	if ticks == 40:
		mover.reparent(above)
	if ticks == 50:
		var under := guard.instantiate() as RigGuard
		above.add_child(under)
		var asleep := sleeper.instantiate() as RigSleeper
		get_parent().add_child(asleep)
		var waiting := pooled.instantiate() as RigPooled
		waiting.process_mode = Node.PROCESS_MODE_DISABLED
		get_parent().add_child(waiting)
	if ticks == 60:
		counter.process_mode = Node.PROCESS_MODE_INHERIT
		saved.process_mode = Node.PROCESS_MODE_INHERIT
		dozer.process_mode = Node.PROCESS_MODE_DISABLED if ticks < 10 else Node.PROCESS_MODE_INHERIT
		ball.process_mode = Node.PROCESS_MODE_INHERIT
	if ticks == 70:
		mover.reparent(self)
	if ticks == 90:
		above.process_mode = Node.PROCESS_MODE_INHERIT
		door.process_mode = Node.PROCESS_MODE_INHERIT
		for one: RigSleeper in Simulated.find_all(RigSleeper):
			one.process_mode = Node.PROCESS_MODE_INHERIT
		for one: RigPooled in Simulated.find_all(RigPooled):
			if one.process_mode == Node.PROCESS_MODE_DISABLED:
				one.process_mode = Node.PROCESS_MODE_INHERIT
