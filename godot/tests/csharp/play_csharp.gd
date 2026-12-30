## Runs DemoCSharp/arena.tscn live in Godot 4 .NET through PurrRunner and checks:
## - PurrRunner boots cleanly and ticks advance
## - Player spawns (IsOwner == true, Alive == true) via C# Match.FindAll<Player>()
## - 3 Targets sway and interpolate between ticks (alpha blending) with [Export] overrides
## - 2 Crates and 1 Arena are alive
## - an on-screen button (Input.action_press) fires a Bullet (PackedScene spawning + Box3D sensor collider)
## - Holding L, which move_right is bound to as the match runs, steers the Player right (+X)
## - Hud.OnRestartPressed() sends C# Arena.Restart() [Command] via Roslyn interceptor
## - [View], [On<Restarted>, Local], and inline View(() => ...) all fire on the C# nodes
## - a [ViewCall] runs on its node and a static one on none, each handed the value its call sent
extends SceneTree

const Kit := preload("res://tests/test_kit.gd")

var frames := 0
var helper: Node
var start_x := {}
var fired_at := -1
var released_fire := false
var saw_bullet := false
var moved_at := -1
var move_start_x := 0.0
var move_end_x := 0.0
var restarted := false
var praised := false
var last_tick := -1
var last_alpha := 0.0
var last_x := 0.0
var blended := 0
var held := 0


func _initialize() -> void:
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	frames += 1
	var scene := current_scene
	if scene == null:
		return false
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0

	if frames == 2:
		for tname in ["Target1", "Target2", "Target3"]:
			var tn := scene.get_node_or_null(tname) as Node3D
			if tn != null:
				start_x[tname] = tn.global_position.x

	# Frame interpolation between ticks (alpha blending on swaying Target1)
	var t1 := scene.get_node_or_null("Target1") as Node3D
	if t1 != null and runner != null and runner.packet != null:
		if tick == last_tick and tick > 0 and runner.packet.alpha != last_alpha:
			if t1.global_position.x != last_x:
				blended += 1
			else:
				held += 1
		last_tick = tick
		last_alpha = runner.packet.alpha
		last_x = t1.global_position.x

	# An on-screen button held from tick 30..50 fires bullets
	if runner != null and runner.simulation != null and tick >= 30 and fired_at < 0:
		Input.action_press("fire")
		fired_at = tick
	if fired_at >= 0 and tick >= fired_at + 20 and not released_fire:
		Input.action_release("fire")
		released_fire = true
	if helper != null and int(helper.call("BulletCount")) > 0:
		saw_bullet = true

	# The player binds move_right to L, and holds it from tick 55..85 to steer right (+X)
	if runner != null and runner.simulation != null and tick >= 55 and moved_at < 0:
		var p := _find_player(scene)
		if p != null:
			move_start_x = p.global_position.x
			var bound := InputEventKey.new()
			bound.physical_keycode = KEY_L
			InputMap.action_erase_events("move_right")
			InputMap.action_add_event("move_right", bound)
			Kit.press(KEY_L, true)
			moved_at = tick
	if moved_at >= 0 and tick >= moved_at + 25 and move_end_x == 0.0:
		var p := _find_player(scene)
		if p != null:
			move_end_x = p.global_position.x
		Kit.press(KEY_L, false)

	# Trigger C# Hud.OnRestartPressed() -> Arena.Restart() [Command] at tick 95
	if tick >= 95 and not restarted:
		var toggle := InputEventKey.new()
		toggle.pressed = true
		toggle.physical_keycode = KEY_QUOTELEFT
		runner._input(toggle)
		var console: Variant = runner._console
		assert(console._line("SetFov 5*12", 6) == "+local 60")
		assert(console._line("Describe To", 2) == "Describe Tower ")
		assert(console._line("Describe mill", 6) == "+Mill")
		console._field.text = "GivePoints 37"
		console._submit(console._field.text)
		assert(console._field.text.is_empty() and console._entries.get_child_count() == 1)
		runner._input(toggle)
		var hud := scene.get_node_or_null("Hud")
		if hud != null:
			hud.call("OnRestartPressed")
			restarted = true

	if tick >= 110 and not praised and helper != null and scene.has_node("Arena"):
		helper.call("Praise", scene.get_node("Arena"))
		praised = true

	# Advance the command sequence as ownership and the submitted orders reach the view.
	if tick >= 60 and helper != null and scene.has_node("Arena"):
		helper.call("SendTally", scene.get_node("Arena"), false)

	var ticking := runner != null and runner.error == "" and tick < 130
	if ticking and Time.get_ticks_msec() < 30000:
		return false

	var failures := PackedStringArray()
	_local_find_all(load("res://Arena.cs"), scene.get_node_or_null("Arena"), failures)
	_first_shield_frame(failures)
	_local_contacts(failures)
	_destroyed_contact(failures)
	if runner == null:
		failures.append("missing Purr autoload")
	elif runner.error != "":
		failures.append("PurrRunner failed: " + runner.error)
	elif tick < 130:
		failures.append("match did not reach tick 130 (tick=%d, frames=%d, ms=%d)" % [tick, frames, Time.get_ticks_msec()])

	if helper == null:
		failures.append("CSharpTestHelper.cs failed to load")
	else:
		if not helper.call("NativeCheck"):
			failures.append("a direct [Native] call did not execute the compiled function")
		if int(helper.call("ArenaCount")) != 1:
			failures.append("expected 1 Arena via Match.FindAll<Arena>(), got %d" % int(helper.call("ArenaCount")))
		if int(helper.call("PlayerCount")) != 1 or int(helper.call("OwnerPlayerCount")) != 1:
			failures.append("expected 1 owned Player via Match.FindAll<Player>(), got count=%d owner=%d" % [
				int(helper.call("PlayerCount")), int(helper.call("OwnerPlayerCount"))])
		if int(helper.call("TargetCount")) != 3:
			failures.append("expected 3 Targets via Match.FindAll<Target>(), got %d" % int(helper.call("TargetCount")))
		if int(helper.call("ViewedCrates")) != 2:
			failures.append("static [View] did not receive both Crates")
		if int(helper.call("CrateCount")) != 2:
			failures.append("expected 2 Crates via Match.FindAll<Crate>(), got %d" % int(helper.call("CrateCount")))
		if int(helper.call("MatchTick")) < 100:
			failures.append("expected C# Match.Tick >= 100, got %d" % int(helper.call("MatchTick")))

	for tname in ["Target1", "Target2", "Target3"]:
		var tn := scene.get_node_or_null(tname) as Node3D
		if tn == null:
			failures.append("missing %s in scene" % tname)
		else:
			if (tn as AnimatableBody3D).sync_to_physics:
				failures.append("%s still waits for Godot's physics step before showing the match's pose" % tname)
			var sx: float = float(start_x.get(tname, tn.global_position.x))
			if is_equal_approx(sx, tn.global_position.x):
				failures.append("%s did not sway (x stayed %.3f)" % [tname, sx])
			if int(tn.call("GetViewCount")) < 1:
				failures.append("%s [View] RenderVisuals() never fired (ViewCount=%d)" % [tname, int(tn.call("GetViewCount"))])

	var t2 := scene.get_node_or_null("Target2")
	if t2 != null:
		if not is_equal_approx(float(t2.get("Sway")), 3.0) or not is_equal_approx(float(t2.get("Pace")), 0.7):
			failures.append("Target2 [Export] overrides not preserved (Sway=%s, Pace=%s)" % [str(t2.get("Sway")), str(t2.get("Pace"))])

	if not saw_bullet:
		failures.append("the on-screen button held from tick %d but no Bullet spawned" % fired_at)

	if move_end_x - move_start_x < 0.5:
		failures.append("holding L, which move_right was bound to as the match ran, did not move Player right (start=%.3f, end=%.3f)" % [move_start_x, move_end_x])

	var arena := scene.get_node_or_null("Arena")
	if arena == null:
		failures.append("missing Arena node")
	elif int(arena.call("GetRestartViewCount")) < 1:
		failures.append("Arena.Restart() View(() => ...) never fired (RestartViewCount=%d)" % int(arena.call("GetRestartViewCount")))
	elif int(arena.call("GetAnnounced")) != 1:
		failures.append("Arena.Restart() [ViewCall] Announce(Joined) did not run on its node with the value sent (Announced=%d)" % int(arena.call("GetAnnounced")))
	if helper != null and arena != null and runner != null:
		var player_failure := str(helper.call("PlayerFailure", arena))
		if not player_failure.is_empty():
			failures.append(player_failure)
		if int(arena.call("GetConsolePoints")) != 37:
			failures.append("GivePoints 37 did not reach the simulated C# method")
		var failure := str(helper.call("TallyFailure", arena, int(runner.status.get("player", 0)), true))
		if not failure.is_empty():
			failures.append(failure)
		if runner.simulation != null:
			var order := {"Kind": 1, "Quantity": 3}
			if runner.simulation.send_command("Arena_QueueOrders", 0, 0, [order, [order, {"Kind": 2}]]) \
					or not str(runner.simulation.last_error()).contains("rest[1].Quantity"):
				failures.append("Malformed order should be refused at rest[1].Quantity, got " + str(runner.simulation.last_error()))
	if helper != null and (int(helper.call("ScoreboardRestarts")) < 1 or int(helper.call("ScoreboardPlayers")) != 1):
		failures.append("static [ViewCall] Scoreboard.CountRestart(Joined) did not run with the value sent (Restarts=%d, Players=%d)" % [
			int(helper.call("ScoreboardRestarts")), int(helper.call("ScoreboardPlayers"))])

	var player := _find_player(scene)
	if player == null:
		failures.append("missing spawned Player node in scene")
	else:
		var rigid := player as RigidBody3D
		if rigid == null or not rigid.freeze or rigid.freeze_mode != RigidBody3D.FREEZE_MODE_STATIC:
			failures.append("the spawned Player should stay frozen in static mode after entering the tree")
		if player.get("IsOwner") != true or player.get("OwnerId") != null:
			failures.append("expected IsOwner to cross the Variant boundary and PlayerID to stay in C#")
		if helper != null and runner != null and helper.call("OwnerNumber", player) != runner.status.get("player", -1):
			failures.append("C# OwnerId.Id did not match the local player")
		if not bool(player.call("GetIsOwner")) or not bool(player.call("GetAlive")):
			failures.append("Player IsOwner=%s Alive=%s" % [str(player.call("GetIsOwner")), str(player.call("GetAlive"))])
		if int(player.call("GetViewCount")) < 1:
			failures.append("Player [View] RenderVisuals() never fired")
		if int(player.call("GetRestartLocalCount")) < 1:
			failures.append("Player [On<Restarted>, Local] never fired (RestartLocalCount=%d)" % int(player.call("GetRestartLocalCount")))
		if absf(player.global_position.x - (-9.0)) > 0.5:
			failures.append("Player did not return near Home (-9, 1, -5) after Restart (at %s)" % str(player.global_position))

	if blended < 5:
		failures.append("Target1 only blended on %d inter-tick frames (%d held)" % [blended, held])

	if failures.is_empty():
		print("ok: C# play tick %d, 1 owned player, 3 swaying targets (blended %d frames), 2 crates, bullet fired, L moved +%.2f, Arena.Restart() [Command] + [View] + [On<Restarted>, Local] + View(() => ...) + [ViewCall] verified" % [
			tick, blended, move_end_x - move_start_x])
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true


# A 2D packed scene with Godot's default Sync to Physics, as in a C# game. The first
# packet places it before another Godot physics step can run, even if it never moves again.
func _first_shield_frame(failures: PackedStringArray) -> void:
	var template := AnimatableBody2D.new()
	var packed := PackedScene.new()
	var result := packed.pack(template)
	template.free()
	if result != OK:
		failures.append("could not pack the shield scene")
		return
	var view := PurrRunner.new()
	var stage := Node2D.new()
	root.add_child(stage)
	view._scene_root = stage
	view._scenes.append({"class": "", "packed": packed, "parts": []})
	var step := []
	step.resize(24)
	step[6] = 0
	step[9] = PackedInt64Array([0, 1, 1, -1, 0, -1, -1, 0])
	step[12] = PackedInt32Array([0])
	step[13] = PackedFloat32Array([270.0, 350.0, 0.5])
	view._apply_step(step)
	var shield := stage.get_child(0) as AnimatableBody2D
	if shield == null or shield.sync_to_physics or shield.global_position != Vector2(270, 350) or not is_equal_approx(shield.global_rotation, 0.5):
		failures.append("a spawned 2D shield did not show its first position and rotation immediately")
	stage.free()
	view.free()


class ContactRunner extends PurrRunner:
	var broadcasts := []

	func _dispatch_csharp_global(ename: String, _fields: Dictionary, _predicted: bool, _verified: bool) -> void:
		broadcasts.append(ename)


class ContactListener extends Node:
	var exits := []

	func _PurrDispatchEvent(ename: String, fields: Dictionary, predicted: bool, verified: bool) -> void:
		exits.append([ename, fields, predicted, verified])


func _destroyed_contact(failures: PackedStringArray) -> void:
	var view := ContactRunner.new()
	var wall := ContactListener.new()
	view._slot_node.append(wall)
	var gone := {"birth": 0, "lineage": 0}
	var live := {"birth": 1, "lineage": 1}
	for flags in [PurrPacket.HEARD_PREDICTED, PurrPacket.HEARD_VERIFIED]:
		view._raise_step([
			"Box3D.Parted", flags, 0, 1, 1, 0, {"other": gone, "sensor": true},
			"Box3D.Parted", flags, 0, 0, 0, -1, {"other": live, "sensor": true},
		])
	view._raise_step(["Tallied", PurrPacket.HEARD_PREDICTED, 0, 0, 0, -1, {}])
	if view.broadcasts != ["Tallied"]:
		failures.append("a destroyed body's Parted reached global listeners: %s" % [view.broadcasts])
	var payload := {"Other": null, "Trigger": true}
	if wall.exits != [["Parted", payload, true, false], ["Parted", payload, false, true]]:
		failures.append("the survivor should hear Parted with null Other on prediction and confirmation")
	view._slot_node.clear()
	wall.free()
	view.free()


func _local_find_all(script: Script, live: Node, failures: PackedStringArray) -> void:
	var extra: Node = script.new()
	current_scene.add_child(extra)
	if Simulated.find_all(script) != [live]:
		failures.append("local find_all should return only the live C# node")
	extra.reparent(root)
	extra.set(&"Alive", true)
	if Simulated.find_all(script) != [live, extra]:
		failures.append("local find_all missed a kept C# node")
	extra.set(&"Alive", false)
	if Simulated.find_all(script) != [live]:
		failures.append("local find_all included a dead kept C# node")
	extra.free()


func _local_contacts(failures: PackedStringArray) -> void:
	var view := PurrRunner.new()
	var listener: Node = load("res://Arena.cs").new()
	var body2 := Node2D.new()
	var body3 := Node3D.new()
	view._slot_node.append(listener)
	view._by_entity["2:1"] = body2
	view._leaving_by_entity["3:1"] = body3
	var other2 := {"birth": 2, "lineage": 1}
	var other3 := {"birth": 3, "lineage": 1}
	view._raise_step([
		"Box2D.Touched", PurrPacket.HEARD_PREDICTED, 0, 1, 1, 0, {"other": other2, "sensor": true},
		"Box2D.Touched", PurrPacket.HEARD_VERIFIED, 0, 1, 1, 0, {"other": other2, "sensor": true},
		"Box2D.Parted", PurrPacket.HEARD_PREDICTED, 0, 1, 1, 0, {"other": other2, "sensor": false},
		"Box3D.Touched", PurrPacket.HEARD_PREDICTED, 0, 1, 1, 0, {"other": other3, "sensor": true},
		"Box3D.Parted", PurrPacket.HEARD_VERIFIED, 0, 1, 1, 0, {"other": other3, "sensor": false},
	])
	var trace := int(listener.call("GetContactTrace"))
	if trace != 12345:
		failures.append("C# local contact order and payloads expected 12345, got %d" % trace)
	view._slot_node.clear()
	listener.free()
	body2.free()
	body3.free()
	view.free()


func _find_player(scene: Node) -> Node3D:
	for c in scene.get_children():
		if c is Node3D and c.has_method(&"GetIsOwner"):
			return c as Node3D
	return null
