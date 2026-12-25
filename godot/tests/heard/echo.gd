class_name Echo
extends SimulatedComponent

# Test-only: a part of a caller (caller.gd) with a field of the same name, which echoes.gd changes by other steps

var beat := 0


func _ready() -> void:
	Simulated.changed_local("beat", _beat_changed)


func _beat_changed(was: int, now: int) -> void:
	HeardLog.lines.append("echo %d to %d" % [was, now])
