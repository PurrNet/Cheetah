extends SimulatedEvents

# Test-only: run.cmake makes it the autoload MarkedEvents of purr_godot_attributes

@warning_ignore("unused_signal")   # emitted by the track, so Godot sees no use of it here
signal rang(times: int)
