class_name ZoneTracker
extends SimulatedIdentity

enum ZoneKind { SAFE, REPAIR = 2, HAZARD }
enum { FLAG_OFF = 0, FLAG_ON = 1 }

var state: ZoneKind = ZoneKind.SAFE
var last_state := ZoneKind.REPAIR
var counts: Dictionary[ZoneKind, int] = {}
var transitions: int = 0
var flags: int = FLAG_OFF


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.changed(state, _on_state_changed)
	Simulated.changed_local("state", _on_state_local)


func _step(_delta: float) -> void:
	match state:
		ZoneKind.SAFE:
			state = ZoneKind.REPAIR
		ZoneKind.REPAIR:
			state = ZoneKind.HAZARD
		_:
			state = ZoneKind.SAFE
	counts[state] = counts.get(state, 0) + 1
	if ZoneKind.HAZARD in counts:
		flags = FLAG_ON
	var code: int = int(state)
	var rebuilt: ZoneKind = ZoneKind(code)
	if rebuilt == ZoneKind.REPAIR:
		last_state = rebuilt


func _on_state_changed(old_val: ZoneKind, new_val: ZoneKind) -> void:
	if old_val != new_val:
		transitions += 1


func _on_state_local(_new_val: ZoneKind) -> void:
	pass
