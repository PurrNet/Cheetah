## A missing compiled worker reports an error, never runs the source function and still
## delivers a failed handle on a later frame. Run on the copy with no compiled game.
extends SceneTree

var ran := false


func plain(value: int) -> int:
	ran = true
	return value


func _initialize() -> void:
	var runner := root.get_node_or_null("Purr")
	if runner:
		root.remove_child(runner)
		runner.free()
	var result: Variant = await Simulated.worker(plain, 1)
	var task := Simulated.start_worker(plain, 2)
	var cancelled := Simulated.start_worker(plain, 3)
	cancelled.cancel()
	if result != null or task.finished or await task.done != null or ran or cancelled.finished:
		printerr("FAIL: a missing worker must never execute GDScript")
		quit(1)
		return
	print("ok: missing workers refused, cancelled handle silent")
	quit(0)
