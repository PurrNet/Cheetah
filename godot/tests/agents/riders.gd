class_name RigRiders
extends SimulatedSystem

# Test-only: what sends the riders, each with its node's agent


#@simulate
static func _ride(rider: RigRider, agent: PurrNavigationAgent3D, delta: float) -> void:
	agent.target_position = rider.ahead()
	if agent.is_navigation_finished():
		return
	rider.position = rider.position.move_toward(agent.get_next_path_position(), 3.0 * delta)
	rider.off = maxf(rider.off, absf(rider.position.y - rider.raft.position.y - 0.5))


#@on(PurrNavigationAgent3D.target_reached)
static func _landed(rider: RigRider) -> void:
	rider.arrivals += 1


#@simulate
static func _fly(flyer: RigFlyer, agent: PurrNavigationAgent3D) -> void:
	agent.velocity = (flyer.to - flyer.position).limit_length(4.0)


#@on(PurrNavigationAgent3D.velocity_computed)
static func _flown(safe_velocity: Vector3, flyer: RigFlyer, delta: float) -> void:
	flyer.flown += 1
	flyer.position += safe_velocity * delta
	flyer.trail.append(flyer.position)
