class_name Runner
extends SimulatedIdentity

# Purr's own words name fields, signals and their values, an enum's members, parameters, locals and what a loop goes
# through, as any other word does
enum Gait { walk, parallel, default }

signal fail(system: int, mut: String)

var component := 0
var system: Runner
var parallel := Gait.parallel
var indexed: Array[int] = []
var singleton: Dictionary[String, int] = {}


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(fail, _on_fail)


func _step(_delta: float) -> void:
	var with := component + 1
	var without: int = with
	for mut in range(3):
		without += mut
	for foreach in indexed:
		component += foreach
	if system != null:
		system.component = twice(without)
	if indexed.any(func(this): return this % 2 == 1):
		parallel = Gait.default
	singleton["b"] = without
	fail.emit(with, "%d" % without)
	Simulated.view(func(): print(without))


func twice(fail_by: int, try := 2) -> int:
	return fail_by * try


func _on_fail(system: int, mut: String) -> void:
	component += system + mut.length()
