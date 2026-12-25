extends Node

# A plain script starts a simulated script's `static func` by its class's name. Its own functions aren't the game's,
# and a function that isn't `static` is started in its own script.

func _ready() -> void:
	var read: int = await Simulated.worker(measure, 1)
	var made: int = await Simulated.worker(Mill.weigh, read)
	print(made)
	# `Simulated.start_worker` and `Simulated.worker_priority` name a function as `Simulated.worker` does
	var task := Simulated.start_worker(measure, 1)
	Simulated.worker_priority(Mill.weigh, Simulated.URGENT)
	Simulated.worker_priority(Gauge.measure, Simulated.URGENT)
	print(await task.done)
	print(await Simulated.worker(Sifter.sift, 1))   # a system's `static func`, which is one


func measure(n: int) -> int:
	return n
