## No autoload or scene. The direct C# call must return pending, with its input already copied.
extends SceneTree


func _initialize() -> void:
	var runner := root.get_node_or_null("Purr")
	if runner:
		root.remove_child(runner)
		runner.free()
	var probe := Node.new()
	probe.set_script(load("res://tests/csharp/CSharpTestHelper.cs"))
	probe.call("BeginWorker")
	var pending := not bool(probe.call("WorkerDone"))
	while not probe.call("WorkerDone"):
		await process_frame
	var good := pending and bool(probe.call("WorkerGood"))
	var queue = load("res://addons/purr/runtime/simulated.gd")._worker_host()
	for list: String in ["Ramp", "Points", "Odd"]:
		var best := 1 << 30
		for i in 5:
			probe.call("Begin" + list, 65536)
			var spent := 0
			for wait in 5000:
				if queue._work_done.is_empty():
					break
				OS.delay_msec(1)
				queue.simulation.workers_frame()
				var from := Time.get_ticks_usec()
				queue._finish_work()
				spent = Time.get_ticks_usec() - from   # the last is the one that took the list
			best = mini(best, spent)
		print("C# worker list: 65536 of %s taken in %.2f ms" % [list, best / 1000.0])
		good = good and bool(probe.call(list + "Good", 65536))
	probe.free()
	if not good:
		printerr("FAIL: compiled C# worker without a runner")
	quit(0 if good else 1)
