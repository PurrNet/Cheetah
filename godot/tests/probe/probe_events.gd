extends SimulatedEvents

# Test-only: run.cmake makes it the autoload ProbeEvents in purr_godot_demo's copy of the arena. The Probe's `add`
# emits `rang` to the whole match, every Probe handles it, and play.gd hears it as this machine's code does.

@warning_ignore("unused_signal")   # emitted by the Probe, so Godot sees no use of it here
signal rang(by: int)
