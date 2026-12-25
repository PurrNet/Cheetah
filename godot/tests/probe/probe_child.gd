class_name ProbeChild
extends Probe

# Test-only, beside the probe in purr_godot_demo's arena: a simulated script that extends another. Its `_tick` runs in
# place of Probe's (whose would set `rank` to 0), and reads and writes Probe's fields, its const and its helper.

var doubled := 0


func _step(_delta: float) -> void:
	doubled = rank * 2 + TOP
	total += 1
	nudge()
