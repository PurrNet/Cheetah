## Runs after the project build, without loading a scene or starting a match.
extends SceneTree


func _initialize() -> void:
	var runner := root.get_node_or_null("Purr")
	if runner:
		root.remove_child(runner)
		runner.free()
	var heights := PackedFloat32Array([0.25, -2.0, 3.0])
	Simulated.native(Carver.scale, heights)
	Simulated.native(Carver.scale, PackedFloat32Array())
	var cells := PackedInt32Array([0])
	var first: Variant = Simulated.native(Carver.touch, cells, cells)
	if heights != PackedFloat32Array([0.5, -4.0, 6.0]) or first != 17 or cells[0] != 17:
		printerr("FAIL: native packed arrays and result ", heights, " ", first, " ", cells)
		quit(1)
		return
	var task := Simulated.start_worker(Carver.label, "Hills", 7)
	task.priority = Simulated.URGENT
	var stopped := Simulated.start_worker(Carver.label, "Stopped", 9)
	stopped.cancel()
	if task.finished or await task.done != "Hills 7" or stopped.finished or await Simulated.worker(Carver.label, "Peak", 5) != "Peak 5":
		printerr("FAIL: compiled workers without a runner")
		quit(1)
		return
	var wrong := _lists()
	if wrong != "":
		printerr("FAIL: a worker's list: ", wrong)
		quit(1)
		return
	print("passed native calls and workers without a runner")
	quit(0)


const COUNT := 65536


# A worker's list comes back whole, as the packed array Godot has of its elements, and is made what its function says
# it returns. Prints what taking one costs the frame it is taken in.
func _lists() -> String:
	var queue = Simulated._worker_host()
	var given := []
	for worker: String in ["Carver_ramp", "Carver_points", "Carver_numbers"]:
		if queue.work_start(worker, 0, [4], func(_became: int, value: Variant) -> void: given.append(typeof(value))) == 0:
			return "%s didn't start" % worker
	_taken(queue)
	var ramp: PackedFloat32Array = _timed(queue, "ramp", func() -> SimulatedTask: return Simulated.start_worker(Carver.ramp, COUNT))
	var points: PackedVector3Array = _timed(queue, "points", func() -> SimulatedTask: return Simulated.start_worker(Carver.points, COUNT))
	var numbers: Array[int] = _timed(queue, "numbers", func() -> SimulatedTask: return Simulated.start_worker(Carver.numbers, COUNT))
	var last := COUNT - 1
	if ramp.size() != COUNT or ramp[last] != last * 0.5 or points.size() != COUNT or points[last] != Vector3(last, 2.0, -1.0) or numbers.size() != COUNT or numbers[last] != last * 3:
		return "holds other values"
	given.sort()
	if given != [TYPE_PACKED_INT32_ARRAY, TYPE_PACKED_FLOAT32_ARRAY, TYPE_PACKED_VECTOR3_ARRAY]:
		return "came back as %s" % [given.map(func(t: int) -> String: return type_string(t))]
	return ""


# What the worker `start` starts made, after printing the least of five times the frame spent taking it
func _timed(queue: Object, worker: String, start: Callable) -> Variant:
	var best := 1 << 30
	var task: SimulatedTask
	for i in 5:
		task = start.call()
		best = mini(best, _taken(queue))
	print("worker list: %d of %s taken in %.2f ms" % [COUNT, worker, best / 1000.0])
	return task._made


# Waits for all the queue's work here, and says how many microseconds the last of it took to take
func _taken(queue: Object) -> int:
	var spent := 0
	for i in 5000:
		if queue._work_done.is_empty():
			break
		OS.delay_msec(1)
		queue.simulation.workers_frame()
		var from := Time.get_ticks_usec()
		queue._finish_work()
		spent = Time.get_ticks_usec() - from
	return spent
