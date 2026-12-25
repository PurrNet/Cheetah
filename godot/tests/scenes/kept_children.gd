extends SceneTree


func _initialize() -> void:
	# Wait for the autoload to enter the tree without starting a match.
	set_meta(&"purr_initial_build", true)
	process_frame.connect(_check, CONNECT_ONE_SHOT)


func _check() -> void:
	if not _snapshot_cleanup():
		printerr("FAIL: snapshot cleanup must preserve the active scene root and free the former level's keeper")
		quit(1)
		return
	for child_first in [true, false]:
		if not _kept_together(child_first):
			printerr("FAIL: scene change split a kept branch (child first: %s)" % child_first)
			quit(1)
			return
	quit(0)


func _snapshot_cleanup() -> bool:
	var runner := root.get_node("Purr") as PurrRunner
	var level := Node2D.new()
	var keeper := Node2D.new()
	root.add_child(level)
	root.add_child(keeper)
	current_scene = level
	runner._scene_root = level
	runner._ensure_slot(1)
	runner._slot_node = [level, keeper]
	runner._slot_home_parent = [root, root]
	runner._slot_is_scene_node = PackedByteArray([1, 1])
	# Checkpoint and join snapshots retire the previous bindings before rebinding the level.
	var step := []
	step.resize(25)
	step[6] = 1
	step[8] = PackedInt32Array([0, 1])
	runner._apply_step(step)
	return not level.is_queued_for_deletion() and keeper.is_queued_for_deletion()


func _kept_together(child_first: bool) -> bool:
	var runner := PurrRunner.new()
	var top := Node.new()
	var level := Node.new()
	var keeper := Node.new()
	var parcel := Node.new()
	var socket := Node.new()
	var nested := Node.new()
	top.add_child(level)
	level.add_child(keeper)
	keeper.add_child(parcel)
	keeper.add_child(socket)
	socket.add_child(nested)
	# Snapshot slots need not follow tree order. The socket has no entity of its own.
	runner._ensure_slot(2)
	runner._slot_node = [parcel, nested, keeper] if child_first else [keeper, nested, parcel]
	runner._slot_home_parent = [level, socket, level]
	runner._move_survivors(level, top)
	var ok := keeper.get_parent() == top and parcel.get_parent() == keeper and nested.get_parent() == socket \
		and runner._slot_home_parent == ([level, socket, top] if child_first else [top, socket, level])
	runner.free()
	top.free()
	return ok
