class_name MarkedWatch
extends SimulatedSystem

# Test-only: a beacon is predicted by who has their camera on its side of the track


#@should_predict
static func _is_on_their_side(beacon: MarkedBeacon, player: int) -> bool:
	return PlayerCamera.of(player).position.x * beacon.side > 0.0
