class_name Member
extends SimulatedIdentity

# Test-only: one of a crowd (crowd.gd), a simulated class with a few fields, as a unit of a game has. It stands still
# unless told to walk, and then moves a little every tick. Unity's Member (unity/Identities) is the same.

signal shouted(steps: int)
var number := 0
var walking := false
var shouting := false
var beating := false
var beats := 0
var steps := 0
var health := 100.0
var _heard := 0                    # this machine's: how many of its own shouts it heard, and how many beats
var _felt := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.local(shouted, _hear)
	Simulated.changed_local("beats", _feel)


func _step(_delta: float) -> void:
	if shouting:
		shouted.emit(steps)
	if beating:
		beats += 1
	if not walking:
		return
	steps += 1
	position += Vector3(0.0, 0.0, 0.01)


func _hear(_steps: int) -> void:
	_heard += 1


func _feel(old_beats: int, new_beats: int) -> void:
	_felt += new_beats - old_beats
