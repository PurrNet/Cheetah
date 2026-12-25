class_name Press
extends SimulatedIdentity

# `Simulated.start_worker` and `Simulated.worker_priority` are refused where `Simulated.worker` is, each with what to
# write in its place (PGD0109 in a worker, PGD0110 at a call that can't be)

var juice := 0
var _pressed := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.worker_priority(squeeze, Simulated.URGENT)
	Simulated.worker_priority(idle, Simulated.BACKGROUND)
	Simulated.worker_priority(func(n): return n, Simulated.URGENT)


# Simulated code can't start a worker for a handle, set one's priority, nor call one
func _step(_delta: float) -> void:
	var task := Simulated.start_worker(squeeze, 3)
	Simulated.worker_priority(squeeze, Simulated.BACKGROUND)
	juice = squeeze(2)


func _process(_delta: float) -> void:
	var task := Simulated.start_worker(squeeze, 1)
	_pressed = await task.done
	Simulated.start_worker(drip, 1)
	Simulated.start_worker(func(): return 1)
	Simulated.start_worker(pour, 1)
	Simulated.start_worker(spill, 1)


# The one worker here that is one, which only `Simulated.start_worker` names
func squeeze(n: int) -> int:
	return n * 2


# Nothing starts it, and a priority is a worker's
func idle(n: int) -> int:
	return n


# It returns nothing
func drip(n: int) -> void:
	print(n)


# A worker starts no other, and sets no priority
func pour(n: int) -> int:
	var task := Simulated.start_worker(squeeze, n)
	return n


func spill(n: int) -> int:
	Simulated.worker_priority(squeeze, Simulated.URGENT)
	return n
