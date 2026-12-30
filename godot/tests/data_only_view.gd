## Deterministic unit tests for data-only entity presentation skipping in PurrRunner and PurrWebSimulation.
## Covers pure data-only crowds, mixed scenes, unshown Godot.ScenePart (node = -1), level markers (node <= -2),
## row shifts, late binding, presentation rebinding, presentation removal, and rollback disappearance/reappearance.
extends SceneTree


class TestRunner extends PurrRunner:
	func _ready() -> void:
		pass # The test supplies the frames.


class MockViewNode extends Node3D:
	var dispatches := 0
	var last_first := false

	func _PurrDispatchViews(first: bool = true) -> void:
		dispatches += 1
		last_first = first


# The web's reader without a page: the extension has the program's part of it (_page_follow)
class MockWebSim extends PurrWebSimulation:
	var here: Object = ClassDB.instantiate(&"PurrSimulation")
	var mock_frame := PackedByteArray()
	var mock_status := {"player": 1, "quit": false, "disconnects": 0, "state": 0, "server": true}

	func _init(text: String) -> void:
		super._init()
		_running = true
		_schema_text = text
		_schema = PurrSchema.parse(text)

	func _shown_follow(reads: PackedByteArray) -> int:
		return 1 if here._page_follow(_schema_text, reads) else 0

	func _shown_let_go(slot: int) -> void:
		here._page_let_go(slot)

	func _shown_step() -> PackedByteArray:
		return here._page_step(mock_frame)

	func view() -> PackedByteArray:
		return mock_frame

	func status() -> Dictionary:
		return mock_status

	func schema() -> String:
		return ""


var _failures := PackedStringArray()


func _initialize() -> void:
	set_meta(&"purr_initial_build", true)
	_run.call_deferred()


class MockCSharpGlobals extends RefCounted:
	var slots := {}
	var active_views := {}
	var apply_calls := 0
	var last_fields: Array = []
	var dispatch_calls := 0
	var clear_leaving_calls := 0
	var cleared_slots := 0
	var drained := 0

	func _PurrRegisterSlot(slot: int, node: Node, birth: int, lineage: int, comp_map: Dictionary, comp_nodes: Array) -> bool:
		slots[slot] = {"node": node, "birth": birth, "lineage": lineage, "comps": comp_map.duplicate(), "nodes": comp_nodes.duplicate()}
		var has_views := bool(node.get_meta(&"mock_has_view", false))
		for c in comp_nodes:
			if c != null and bool((c as Node).get_meta(&"mock_has_view", false)):
				has_views = true
		if has_views:
			active_views[slot] = true
		else:
			active_views.erase(slot)
		return has_views

	func _PurrUnregisterSlot(slot: int) -> void:
		slots.erase(slot)
		active_views.erase(slot)

	func _PurrClearLeaving() -> void:
		clear_leaving_calls += 1

	func _PurrClearSlots() -> void:
		cleared_slots += 1
		slots.clear()
		active_views.clear()

	func _PurrApplyFields(changes: Array) -> void:
		apply_calls += 1
		last_fields = changes.duplicate()

	func _PurrDispatchAllViews() -> void:
		dispatch_calls += 1

	func _PurrDrainFinalizers() -> void:
		drained += 1


class MockCSharpRunner extends TestRunner:
	var fake_cs_scripts := {}

	func _is_cs_script(script: Script) -> bool:
		return script != null and fake_cs_scripts.has(script)


class MockCSharpNode extends Node3D:
	var hp := 0
	var set_calls := 0

	func _PurrSetField(fname: String, v) -> void:
		set_calls += 1
		if fname == "hp":
			hp = int(v)


class MockPlainGdNode extends Node3D:
	var score := 0


func _run() -> void:
	_test_runner_slots()
	_test_child_poses()
	_test_runner_csharp_batch()
	_test_web_data_only_and_lifecycle()
	_test_web_data_only_and_lifecycle("GodotPart")
	if _failures.is_empty():
		print("passed: data-only presentation skipping, mixed scenes, late binding, rebind, removal, row shifts, rollback")
		quit(0)
	else:
		for f in _failures:
			printerr("FAIL: " + f)
		quit(1)


func _check(cond: bool, msg: String) -> void:
	if not cond:
		_failures.append(msg)


func _test_runner_slots() -> void:
	var runner := TestRunner.new()
	root.add_child(runner)
	var scene := Node3D.new()
	var gd_node := Node3D.new()
	var cs_node := MockViewNode.new()
	var other := MockViewNode.new()
	scene.add_child(gd_node)
	scene.add_child(cs_node)
	scene.add_child(other)
	runner._scene_root = scene
	runner._nodes = [gd_node, cs_node, other]
	runner._classes = ["Plain", "MockView", "MockView"]
	runner._parents = [-1, -1, -1]
	runner._index = {0: 0, 1: 1, 2: 2}

	# Level marker (slot -1, source_node -2) must not allocate slots or touch _slot_node.
	var step := []
	step.resize(25)
	step[6] = 1
	step[9] = PackedInt64Array([-1, 10, 1, -2, -1, -1, -1, 0])
	runner._apply_step(step)
	_check(runner._slot_node.is_empty(), "level marker with slot -1 must not grow _slot_node")
	_check(runner._view_slots.is_empty(), "level marker must not populate _view_slots")

	# Bind one GDScript-style node (slot 0) and one C#-style view node (slot 1).
	step = []
	step.resize(25)
	step[6] = 1
	step[9] = PackedInt64Array([
		0, 100, 1, 0, -1, -1, -1, 0,
		1, 101, 1, 1, -1, -1, -1, 0,
	])
	runner._apply_step(step)
	_check(runner._slot_node.size() == 2, "expected 2 slots for 2 shown nodes, got %d" % runner._slot_node.size())
	_check(runner._view_slots.size() == 1 and runner._view_slots.has(1), "only C# view node slot should be tracked in _view_slots")
	_check(cs_node.dispatches == 1 and cs_node.last_first, "C# view node should dispatch once with first=true")

	# Steady frame still dispatches only the tracked view slot.
	step = []
	step.resize(25)
	step[6] = 1
	runner._apply_step(step)
	_check(cs_node.dispatches == 2 and cs_node.last_first, "steady frame should dispatch tracked C# view node")

	# A lower slot reused for a view must run first, independently of dictionary insertion order.
	step[8] = PackedInt32Array([0])
	runner._apply_step(step)
	step[8] = null
	step[9] = PackedInt64Array([0, 102, 1, 2, -1, -1, -1, 0])
	runner._apply_step(step)
	_check(other.last_first and not cs_node.last_first, "dispatch order changed after slot reuse")

	# Subsequent frames must stop dispatching both views.
	step = []
	step.resize(25)
	step[6] = 1
	step[8] = PackedInt32Array([1, 0])
	runner._apply_step(step)
	_check(runner._view_slots.is_empty(), "gone C# node must be removed from _view_slots")
	_check(cs_node.dispatches == 4 and other.dispatches == 1, "removed C# nodes still dispatched")

	runner.free()
	scene.free()


func _test_child_poses() -> void:
	var runner := TestRunner.new()
	root.add_child(runner)
	var scene := Node3D.new()
	root.add_child(scene)
	var base := Node3D.new()
	var arm := Node3D.new()
	var tip := Node3D.new()
	scene.add_child(base)
	base.add_child(arm)
	arm.add_child(tip)
	# Force global placement even though the bake names the parent.
	tip.top_level = true
	runner._scene_root = scene
	runner._nodes = [base, arm, tip]
	runner._classes = ["Base", "Arm", "Tip"]
	runner._parents = [-1, 0, 1]
	runner._index = {0: 0, 1: 1, 2: 2}
	var step := []
	step.resize(25)
	step[6] = 1
	step[9] = PackedInt64Array([0, 1, 1, 0, -1, -1, -1, 0, 1, 2, 1, 1, -1, -1, -1, 0, 2, 3, 1, 2, -1, -1, -1, 0])
	step[14] = PackedInt32Array([2, 1, 0])
	step[15] = PackedFloat32Array([1,0,0,0,0,0,1,1,1,1, 2,0,0,0,0,0,1,1,1,1, 3,0,0,0,0,0,1,1,1,1])
	runner._apply_step(step)
	_check(tip.global_position.x == 6, "out-of-order children must be placed parent first")
	step[9] = null
	step[14] = PackedInt32Array([0])
	step[15] = PackedFloat32Array([10,0,0,0,0,0,1,1,1,1])
	arm.position = Vector3.ZERO
	runner._apply_step(step)
	_check(tip.global_position.x == 13, "moving a parent must restore its children's simulated poses")
	step[14] = PackedInt32Array([2])
	step[15] = PackedFloat32Array([4,0,0,0,0,0,1,1,1,1])
	runner._apply_step(step)
	_check(tip.global_position.x == 16, "a cached pose must take a new local transform")
	step[22] = PackedInt32Array([2, 0])
	runner._apply_step(step)
	_check(tip.get_parent() == base and runner._nested_local.size() == 1, "reparent left a stale pose")
	step[22] = PackedInt32Array([2, 1])
	runner._apply_step(step)
	_check(tip.global_position.x == 16 and tip.get_parent() == arm, "returning home must restore the baked placement")
	step[22] = null
	step[14] = null
	step[15] = null
	step[8] = PackedInt32Array([2])
	runner._apply_step(step)
	_check(runner._nested_order.is_empty() and runner._nested_local.size() == 1, "a gone node must leave the order cache")
	scene.free()
	runner.free()


func _test_runner_csharp_batch() -> void:
	var runner := MockCSharpRunner.new()
	var globals := MockCSharpGlobals.new()
	runner._csharp_globals = globals
	runner._csharp_globals_found = true
	runner._csharp_batch = true
	root.add_child(runner)

	var scene := Node3D.new()
	var noop_cs := MockCSharpNode.new()
	var view_cs := MockCSharpNode.new()
	view_cs.set_meta(&"mock_has_view", true)
	var plain_carrier := Node3D.new()
	var comp_cs := MockCSharpNode.new()
	comp_cs.set_meta(&"mock_has_view", true)
	plain_carrier.add_child(comp_cs)
	var gd_node := MockPlainGdNode.new()
	scene.add_child(noop_cs)
	scene.add_child(view_cs)
	scene.add_child(plain_carrier)
	scene.add_child(gd_node)

	runner.fake_cs_scripts[noop_cs.get_script()] = true
	runner._scene_root = scene
	runner._nodes = [noop_cs, view_cs, plain_carrier, gd_node]
	runner._classes = ["NoopCs", "ViewCs", "PlainCarrier", "PlainGd"]
	runner._parents = [-1, -1, -1, -1]
	runner._index = {0: 0, 1: 1, 2: 2, 3: 3}
	runner._node_components = {2: [{"node": comp_cs, "class": "CompCs"}]}

	# Spawn 2 C# nodes (1 no-op, 1 with view) + 1 plain carrier with C# component child.
	var step := []
	step.resize(25)
	step[6] = 1
	step[9] = PackedInt64Array([
		0, 500, 1, 0, -1, -1, -1, 0,
		1, 501, 1, 1, -1, -1, -1, 0,
		2, 502, 1, 2, -1, -1, -1, 0,
	])
	step[17] = [0, &"NoopCs", &"hp", 11, 2, &"CompCs", &"hp", 22]
	runner._apply_step(step)
	_check(runner._view_slots.size() == 2 and not runner._view_slots.has(0) and runner._view_slots.has(1) and runner._view_slots.has(2),
		"no-op C# node must be excluded from _view_slots while active C# node and carrier component are tracked")
	_check(runner._non_cs_slot.is_empty(), "C# nodes and plain Node3D carrier must stay on batched path")
	_check(globals.apply_calls == 1 and globals.last_fields.size() == 8,
		"batched C# field sync must send all changes in one _PurrApplyFields call")
	_check(noop_cs.set_calls == 0 and comp_cs.set_calls == 0,
		"batched C# field sync must bypass per-node _PurrSetField calls")
	_check(globals.dispatch_calls == 1, "active C# views must dispatch in one _PurrDispatchAllViews call")
	_check(globals.clear_leaving_calls == 0, "steady spawn frame must not call _PurrClearLeaving")

	# Remove both active view slots; only no-op C# slot remains, so _PurrDispatchAllViews is skipped.
	step = []
	step.resize(25)
	step[6] = 1
	step[8] = PackedInt32Array([1, 2])
	runner._apply_step(step)
	_check(runner._view_slots.is_empty(), "removing active C# view slots must empty _view_slots")
	_check(globals.dispatch_calls == 1, "no-op-only C# frame must skip _PurrDispatchAllViews")
	_check(globals.clear_leaving_calls == 0, "leaving entities stay live through their departure frame")

	# Next frame clears leaving once; following steady frame does not call _PurrClearLeaving again.
	step = []
	step.resize(25)
	step[6] = 1
	runner._apply_step(step)
	_check(globals.clear_leaving_calls == 1, "next frame after departure must call _PurrClearLeaving once")
	runner._apply_step(step)
	_check(globals.clear_leaving_calls == 1, "steady frame with no prior departures must not call _PurrClearLeaving")

	# Same-frame rebind on slot 0 (no-op -> active view) updates _view_slots and dispatches.
	step = []
	step.resize(25)
	step[6] = 1
	step[8] = PackedInt32Array([0])
	step[9] = PackedInt64Array([0, 503, 1, 1, -1, -1, -1, 0])
	runner._apply_step(step)
	_check(runner._view_slots.size() == 1 and runner._view_slots.has(0), "rebind to active C# node must add slot to _view_slots")
	_check(globals.dispatch_calls == 2, "rebound active C# view must dispatch")

	# Adding a non-C# scripted node forces fallback to per-field _write_field so GDScript fields still sync.
	step = []
	step.resize(25)
	step[6] = 1
	step[9] = PackedInt64Array([3, 504, 1, 3, -1, -1, -1, 0])
	step[17] = [0, &"ViewCs", &"hp", 77, 3, &"PlainGd", &"score", 99]
	runner._apply_step(step)
	_check(runner._non_cs_slot.has(3), "non-C# scripted node must mark _non_cs_slot")
	_check(globals.apply_calls == 1, "mixed C# + GDScript scene must fall back from _PurrApplyFields")
	_check(view_cs.hp == 77 and gd_node.score == 99, "fallback field sync must write both C# and GDScript nodes")

	runner.free()
	_check(globals.cleared_slots == 1 and globals.drained == 1,
		"NOTIFICATION_PREDELETE must clear C# slots before draining finalizers")
	scene.free()


# `part`: what says which node of a made scene an entity is (GodotPart in a match's code from before Godot.ScenePart)
func _make_schema(part := "Godot.ScenePart") -> String:
	# Type IDs:
	# 0: GodotSource { int node } (4 bytes)
	# 1: GodotScene { int scene } (4 bytes)
	# 2: Godot.ScenePart { Entity root @0, int node @16 } (24 bytes)
	# 3: Transform { float3 localPosition @0, quaternion localRotation @12, float3 localScale @28 } (40 bytes)
	# 4: Owner { PlayerID player @0 } (4 bytes)
	# 5: Shot { int kind @0, float3 position @4 } (16 bytes)
	# 6: Time.Scale { float value @0 } (4 bytes, singleton)
	# 7: Destroyed {} (0 bytes, event)
	# 8: PlayerJoined { int player @0 } (4 bytes, event)
	var types := [
		{"name": "GodotSource", "kind": "component", "size": 4, "fields": [
			{"name": "node", "type": "int", "kind": "int", "dim": 1, "offset": 0, "size": 4, "shape": 0},
		]},
		{"name": "GodotScene", "kind": "component", "size": 4, "fields": [
			{"name": "scene", "type": "int", "kind": "int", "dim": 1, "offset": 0, "size": 4, "shape": 0},
		]},
		{"name": part, "kind": "component", "size": 24, "fields": [
			{"name": "root", "type": "Entity", "kind": "entity", "dim": 1, "offset": 0, "size": 16, "shape": 1},
			{"name": "node", "type": "int", "kind": "int", "dim": 1, "offset": 16, "size": 4, "shape": 0},
		]},
		{"name": "Transform", "kind": "component", "size": 40, "fields": [
			{"name": "localPosition", "type": "float3", "kind": "float", "dim": 3, "offset": 0, "size": 12, "shape": 2},
			{"name": "localRotation", "type": "quaternion", "kind": "float", "dim": 4, "offset": 12, "size": 16, "shape": 3},
			{"name": "localScale", "type": "float3", "kind": "float", "dim": 3, "offset": 28, "size": 12, "shape": 2},
		]},
		{"name": "Owner", "kind": "component", "size": 4, "fields": [
			{"name": "player", "type": "PlayerID", "kind": "plain", "dim": 1, "offset": 0, "size": 4, "shape": 4},
		]},
		{"name": "Shot", "kind": "component", "size": 16, "fields": [
			{"name": "kind", "type": "int", "kind": "int", "dim": 1, "offset": 0, "size": 4, "shape": 0},
			{"name": "position", "type": "float3", "kind": "float", "dim": 3, "offset": 4, "size": 12, "shape": 2},
		]},
		{"name": "Time.Scale", "kind": "singleton", "size": 4, "fields": [
			{"name": "value", "type": "float", "kind": "float", "dim": 1, "offset": 0, "size": 4, "shape": 5},
		]},
		{"name": "Destroyed", "kind": "event", "size": 0, "fields": []},
		{"name": "PlayerJoined", "kind": "event", "size": 4, "fields": [
			{"name": "player", "type": "int", "kind": "int", "dim": 1, "offset": 0, "size": 4, "shape": 0},
		]},
	]
	var shapes := [
		{"type": "int", "kind": "int", "dim": 1, "size": 4}, {"type": "Entity", "kind": "entity", "size": 16},
		{"type": "float3", "kind": "float", "dim": 3, "size": 12}, {"type": "quaternion", "kind": "quaternion", "size": 16},
		{"type": "PlayerID", "kind": "player", "size": 4}, {"type": "float", "kind": "float", "dim": 1, "size": 4},
	]
	return JSON.stringify({"abi": 2, "hash": "0000000000000000", "types": types, "shapes": shapes})


# The slot each shown entity has, by "birth:lineage", as the steps have said
func _follow_slots(slots: Dictionary, step: Array) -> void:
	for slot: int in step[8] if step[8] != null else PackedInt32Array():
		slots.erase(slots.find_key(slot))
	var spawned: PackedInt64Array = step[9] if step[9] != null else PackedInt64Array()
	for i in range(0, spawned.size(), 8):
		if spawned[i] >= 0:
			_check(slots.find_key(spawned[i]) == null, "slot %d was given while another entity had it" % spawned[i])
			slots["%d:%d" % [spawned[i + 1], spawned[i + 2]]] = spawned[i]


func _test_web_data_only_and_lifecycle(part := "Godot.ScenePart") -> void:
	var sim := MockWebSim.new(_make_schema(part))
	sim._watched_names = PackedStringArray(["Shot"])
	var slots := {}

	# 1. Pure data-only crowd: 64 entities with Transform, Owner, watched Shot, parent chain,
	#    plus a targeted Destroyed event on a data-only entity, a world PlayerJoined event, and the Time.Scale singleton.
	var ents := []
	var tr_rows := []
	var own_rows := []
	var shot_rows := []
	for i in 64:
		ents.append({"birth": 1000 + i, "lineage": 1, "parent": (i - 1) if i > 0 else PurrPacket.NONE})
		tr_rows.append([i, _pack_tr(Vector3(i, 0, 0))])
		own_rows.append([i, _pack_i32(1)])
		shot_rows.append([i, _pack_shot(100 + i, Vector3(i, 1, 2))])
	var events := [
		{"type": 7, "flags": 1, "tick": 1, "birth": 1000, "lineage": 1, "bytes": PackedByteArray()},
		{"type": 8, "flags": 1, "tick": 1, "birth": 0, "lineage": 0, "bytes": _pack_i32(1)},
	]
	sim.mock_frame = _build_packet(1, ents, [
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
		{"kind": PurrPacket.SINGLETON, "type": 6, "stride": 4, "bytes": _pack_f32(0.5)},
	], events)
	var step := sim.view_step()
	_check(bool(step[0]) and bool(step[1]), "data-only view_step must succeed")
	_check(step[8] == null and step[9] == null, "pure data-only entities must emit no gone/spawned slots")
	_check(step[14] == null and step[16] == null and step[17] == null and step[22] == null,
		"pure data-only entities must emit no transform/owner/field/parent changes")
	_check(step[20] != null and step[20].size() == 3, "watched singletons must still update with 0 shown nodes")
	_check(step[18] != null and step[18].size() == 7 and step[18][0] == "PlayerJoined",
		"world event must arrive while data-only targeted Destroyed is skipped")

	# 2. Mixed scene: 10 data-only entities BEFORE shown entities, 1 level marker (node = -2),
	#    1 GodotSource (node = 0), 1 GodotScene (scene = 0), 1 Godot.ScenePart (node = 0), 1 unshown Godot.ScenePart (node = -1),
	#    plus 10 more data-only entities AFTER.
	ents = []
	var src_rows := []
	var scn_rows := []
	var part_rows := []
	tr_rows = []
	own_rows = []
	shot_rows = []
	for i in 10:
		ents.append({"birth": 2000 + i, "lineage": 1, "parent": PurrPacket.NONE})
		tr_rows.append([i, _pack_tr(Vector3(i, 0, 0))])
		shot_rows.append([i, _pack_shot(i, Vector3(i, 0, 0))])
	# Row 10: level marker (GodotSource.node = -2)
	ents.append({"birth": 3000, "lineage": 1, "parent": PurrPacket.NONE})
	src_rows.append([10, _pack_i32(-2)])
	# Row 11: GodotSource (node = 0)
	ents.append({"birth": 3001, "lineage": 1, "parent": PurrPacket.NONE})
	src_rows.append([11, _pack_i32(0)])
	tr_rows.append([11, _pack_tr(Vector3(1, 2, 3))])
	# Row 12: GodotScene (scene = 0)
	ents.append({"birth": 3002, "lineage": 1, "parent": PurrPacket.NONE})
	scn_rows.append([12, _pack_i32(0)])
	own_rows.append([12, _pack_i32(2)])
	# Row 13: Godot.ScenePart (root = 3002:1, node = 0)
	ents.append({"birth": 3003, "lineage": 1, "parent": 12})
	part_rows.append([13, _pack_part(3002, 1, 0)])
	# Row 14: Unshown Godot.ScenePart (root = 3002:1, node = -1)
	ents.append({"birth": 3004, "lineage": 1, "parent": 12})
	part_rows.append([14, _pack_part(3002, 1, -1)])
	# Rows 15..24: 10 trailing data-only entities (row 15 will later late-bind!)
	for i in 10:
		var r := 15 + i
		ents.append({"birth": 4000 + i, "lineage": 1, "parent": 11 if i == 0 else PurrPacket.NONE})
		tr_rows.append([r, _pack_tr(Vector3(50 + i, 60, 70))])
		own_rows.append([r, _pack_i32(3)])
		shot_rows.append([r, _pack_shot(500 + i, Vector3(9, 8, 7))])

	sim.mock_frame = _build_packet(2, ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(slots.size() == 3, "mixed scene must allocate exactly 3 shown slots, got %d" % slots.size())
	_check(step[9] != null and step[9].size() == 32, "expected 4 spawn records (level marker + 3 shown), got %s" % str(step[9]))
	if step[9] != null and step[9].size() == 32:
		# Level marker has slot -1, source_node -2; Godot.ScenePart (last pass) has part_root_slot == scene slot.
		_check(step[9][0] == -1 and step[9][3] == -2, "level marker must emit slot -1 and source_node -2")
		var scene_slot := int(slots["3002:1"])
		_check(step[9][24 + 5] == 0 and step[9][24 + 6] == scene_slot, "Godot.ScenePart must resolve part_root_slot on same frame")
	_check(step[17] == null, "data-only Shot rows must not emit watched field changes")

	# 3. Row shift: remove the 10 leading data-only entities (rows 0..9), shifting all shown rows by -10.
	#    No shown entity spawned or went away; moving data-only rows after must emit nothing.
	var shifted_ents := []
	src_rows = [[0, _pack_i32(-2)], [1, _pack_i32(0)]]
	scn_rows = [[2, _pack_i32(0)]]
	part_rows = [[3, _pack_part(3002, 1, 0)], [4, _pack_part(3002, 1, -1)]]
	tr_rows = [[1, _pack_tr(Vector3(1, 2, 3))]]
	own_rows = [[2, _pack_i32(2)]]
	shot_rows = []
	shifted_ents.append({"birth": 3000, "lineage": 1, "parent": PurrPacket.NONE})
	shifted_ents.append({"birth": 3001, "lineage": 1, "parent": PurrPacket.NONE})
	shifted_ents.append({"birth": 3002, "lineage": 1, "parent": PurrPacket.NONE})
	shifted_ents.append({"birth": 3003, "lineage": 1, "parent": 2})
	shifted_ents.append({"birth": 3004, "lineage": 1, "parent": 2})
	for i in 10:
		var r := 5 + i
		shifted_ents.append({"birth": 4000 + i, "lineage": 1, "parent": 1 if i == 0 else PurrPacket.NONE})
		tr_rows.append([r, _pack_tr(Vector3(100 + i, 60, 70))])
		own_rows.append([r, _pack_i32(3)])
		shot_rows.append([r, _pack_shot(500 + i, Vector3(99, 8, 7))])
	sim.mock_frame = _build_packet(3, shifted_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(step[8] == null and step[9] == null, "removing leading data-only entities must emit no gone/spawned slots")
	_check(step[22] == null, "row shift alone must not emit spurious parent changes")
	_check(step[17] == null, "moving data-only Shot entities must not emit watched field changes")

	# 4. Late binding: existing data-only entity 4000:1 (row 5) gains GodotScene { scene = 0 }
	#    with its Transform, Owner, parent (3001:1), and watched Shot unchanged from frame 3.
	scn_rows.append([5, _pack_i32(0)])
	sim.mock_frame = _build_packet(4, shifted_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(slots.size() == 4 and slots.has("4000:1"), "late-bound entity must allocate a slot")
	var late_slot := int(slots.get("4000:1", -1))
	_check(step[8] == null and step[9] != null and step[9].size() == 8 and step[9][0] == late_slot and step[9][4] == 0 and step[9][7] == 3,
		"late-bound entity must spawn with its existing Owner")
	_check(step[14] != null and (step[14] as PackedInt32Array) == PackedInt32Array([late_slot]),
		"only the entity shown from now on must emit its transform, not one that stands or a data-only one")
	_check(step[17] != null and step[17].size() == 8 and step[17][0] == late_slot,
		"late-bound entity must sync its existing watched Shot fields")
	_check(step[22] != null and step[22].size() == 2 and step[22][0] == late_slot and step[22][1] == int(slots["3001:1"]),
		"late-bound entity must sync its existing parent")

	# 5. Presentation rebind: entity 4000:1 changes GodotScene.scene 0 -> 1.
	scn_rows[1] = [5, _pack_i32(1)]
	sim.mock_frame = _build_packet(5, shifted_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(step[8] != null and step[8].size() == 1 and step[8][0] == late_slot, "presentation rebind must retire old node first")
	_check(step[9] != null and step[9].size() == 8 and step[9][0] != late_slot and step[9][4] == 1,
		"presentation rebind must emit new scene_id=1 under a slot of its own")
	late_slot = int(slots.get("4000:1", -1))
	_check(step[17] != null and step[17].size() == 8, "presentation rebind must re-sync watched fields onto new node")

	# 6. Presentation removal: entity 4000:1 loses GodotScene while remaining alive as data-only.
	scn_rows.pop_back()
	sim.mock_frame = _build_packet(6, shifted_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
		{"kind": PurrPacket.COMPONENT, "type": 4, "stride": 4, "rows": own_rows},
		{"kind": PurrPacket.COMPONENT, "type": 5, "stride": 16, "rows": shot_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(step[8] != null and step[8].size() == 1 and step[8][0] == late_slot, "presentation removal must emit gone slot")
	_check(step[9] == null and slots.size() == 3 and not slots.has("4000:1"),
		"presentation removal must retire slot while entity stays data-only")

	# 7. Rollback disappearance & reappearance of a shown entity (3001:1 disappears on frame 7 with a Destroyed event,
	#    then reappears on frame 8).
	var src_slot := int(slots["3001:1"])
	var rb_ents := []
	rb_ents.append({"birth": 3000, "lineage": 1, "parent": PurrPacket.NONE})
	rb_ents.append({"birth": 3002, "lineage": 1, "parent": PurrPacket.NONE})
	rb_ents.append({"birth": 3003, "lineage": 1, "parent": 1})
	rb_ents.append({"birth": 3004, "lineage": 1, "parent": 1})
	for i in 10:
		rb_ents.append({"birth": 4000 + i, "lineage": 1, "parent": PurrPacket.NONE})
	sim.mock_frame = _build_packet(7, rb_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": [[0, _pack_i32(-2)]]},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": [[1, _pack_i32(0)]]},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": [[2, _pack_part(3002, 1, 0)], [3, _pack_part(3002, 1, -1)]]},
	], [{"type": 7, "flags": 1, "tick": 7, "birth": 3001, "lineage": 1, "bytes": PackedByteArray()}])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(step[8] != null and step[8].size() == 1 and step[8][0] == src_slot, "disappeared shown entity must emit gone slot")
	_check(step[18] != null and step[18].size() == 7 and step[18][5] == src_slot,
		"Destroyed event on leaving shown entity must resolve its leaving slot before retirement")
	_check(slots.size() == 2, "only the disappeared entity's slot must go")

	# Frame 8: rollback brings 3001:1 back.
	sim.mock_frame = _build_packet(8, shifted_ents, [
		{"kind": PurrPacket.COMPONENT, "type": 0, "stride": 4, "rows": src_rows},
		{"kind": PurrPacket.COMPONENT, "type": 1, "stride": 4, "rows": scn_rows},
		{"kind": PurrPacket.COMPONENT, "type": 2, "stride": 24, "rows": part_rows},
		{"kind": PurrPacket.COMPONENT, "type": 3, "stride": 40, "rows": tr_rows},
	], [])
	step = sim.view_step()
	_follow_slots(slots, step)
	_check(step[9] != null and step[9].size() == 8 and step[9][1] == 3001, "rolled-back shown entity must re-spawn cleanly")
	_check(slots.size() == 3 and slots.has("3001:1"), "rolled-back shown entity must have a slot again")
	sim.free()


static func _pack_i32(v: int) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(4)
	b.encode_s32(0, v)
	return b


static func _pack_f32(v: float) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(4)
	b.encode_float(0, v)
	return b


static func _pack_tr(pos: Vector3) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(40)
	b.encode_float(0, pos.x); b.encode_float(4, pos.y); b.encode_float(8, pos.z)
	b.encode_float(12, 0.0); b.encode_float(16, 0.0); b.encode_float(20, 0.0); b.encode_float(24, 1.0)
	b.encode_float(28, 1.0); b.encode_float(32, 1.0); b.encode_float(36, 1.0)
	return b


static func _pack_part(root_birth: int, root_lineage: int, node: int) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(24)
	b.encode_u64(0, root_birth)
	b.encode_u64(8, root_lineage)
	b.encode_s32(16, node)
	return b


static func _pack_shot(kind: int, pos: Vector3) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(16)
	b.encode_s32(0, kind)
	b.encode_float(4, pos.x); b.encode_float(8, pos.y); b.encode_float(12, pos.z)
	return b


static func _align8(n: int) -> int:
	return (n + 7) & ~7


static func _build_packet(tick: int, ents: Array, sections: Array, events: Array) -> PackedByteArray:
	var bytes := PackedByteArray()
	var n_secs := sections.size() + (1 if not events.is_empty() else 0)
	var ent_end := _align8(PurrPacket.HEADER + ents.size() * PurrPacket.ENTITY)
	bytes.resize(ent_end)
	bytes.encode_u32(0, PurrPacket.MAGIC)
	bytes.encode_u32(4, PurrPacket.VERSION)
	bytes.encode_u32(20, 1) # in_match
	bytes.encode_u32(24, tick)
	bytes.encode_u32(28, tick)
	bytes.encode_float(32, 0.0)
	bytes.encode_u32(36, ents.size())
	bytes.encode_u32(40, n_secs)
	for i in ents.size():
		var e: Dictionary = ents[i]
		var at := PurrPacket.HEADER + i * PurrPacket.ENTITY
		bytes.encode_u64(at, int(e.birth))
		bytes.encode_u64(at + 8, int(e.lineage))
		bytes.encode_u32(at + 16, 0)
		bytes.encode_u32(at + 20, PurrPacket.NONE)
		bytes.encode_u32(at + 24, int(e.parent))
		bytes.encode_u32(at + 28, 0)
	for sec in sections:
		var start := bytes.size()
		var kind: int = sec.kind
		var stride: int = sec.stride
		if kind == PurrPacket.COMPONENT:
			var rows: Array = sec.rows
			var row_bytes := _align8(rows.size() * 4)
			var body_size := row_bytes + rows.size() * stride
			var sec_end := _align8(start + PurrPacket.SECTION + body_size)
			bytes.resize(sec_end)
			bytes.encode_u32(start, kind)
			bytes.encode_u32(start + 4, int(sec.type))
			bytes.encode_u32(start + 8, rows.size())
			bytes.encode_u32(start + 12, stride)
			bytes.encode_u32(start + 16, body_size)
			var body := start + PurrPacket.SECTION
			for r in rows.size():
				bytes.encode_u32(body + r * 4, int(rows[r][0]))
				var val: PackedByteArray = rows[r][1]
				for b_i in val.size():
					bytes[body + row_bytes + r * stride + b_i] = val[b_i]
		elif kind == PurrPacket.SINGLETON:
			var val: PackedByteArray = sec.bytes
			var sec_end := _align8(start + PurrPacket.SECTION + val.size())
			bytes.resize(sec_end)
			bytes.encode_u32(start, kind)
			bytes.encode_u32(start + 4, int(sec.type))
			bytes.encode_u32(start + 8, 1)
			bytes.encode_u32(start + 12, stride)
			bytes.encode_u32(start + 16, val.size())
			var body := start + PurrPacket.SECTION
			for b_i in val.size():
				bytes[body + b_i] = val[b_i]
	if not events.is_empty():
		var start := bytes.size()
		var body_size := 0
		for ev in events:
			body_size += _align8(PurrPacket.EVENT + (ev.bytes as PackedByteArray).size())
		var sec_end := _align8(start + PurrPacket.SECTION + body_size)
		bytes.resize(sec_end)
		bytes.encode_u32(start, PurrPacket.EVENTS)
		bytes.encode_u32(start + 4, 0)
		bytes.encode_u32(start + 8, events.size())
		bytes.encode_u32(start + 12, 0)
		bytes.encode_u32(start + 16, body_size)
		var r := start + PurrPacket.SECTION
		for ev in events:
			var payload: PackedByteArray = ev.bytes
			var rec := _align8(PurrPacket.EVENT + payload.size())
			bytes.encode_u32(r, rec)
			bytes.encode_u32(r + 4, int(ev.type))
			bytes.encode_u32(r + 8, int(ev.flags))
			bytes.encode_u32(r + 12, int(ev.tick))
			bytes.encode_u64(r + 16, int(ev.birth))
			bytes.encode_u64(r + 24, int(ev.lineage))
			bytes.encode_u32(r + 32, PurrPacket.NONE)
			for b_i in payload.size():
				bytes[r + PurrPacket.EVENT + b_i] = payload[b_i]
			r += rec
	bytes.encode_u32(16, bytes.size())
	return bytes
