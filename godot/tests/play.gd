## Runs the built demo's main scene through the Purr autoload (PurrRunner), as Play does, and checks the arena:
## the solo player got a body of their own, the targets sway, the crates and the arena are alive, Space fires a bullet
## the match spawns, and Restart reaches the match as a command. Nothing may fail.
extends SceneTree

var frames := 0
var start := {}
var fired_at := -1
var released := false
var saw_bullet := false
var action_at := -1
var action_fired := false
var action_released := false
var restarted := false
var listening: Player           # the player's body, its `restarted` connected as a view's code connects it
var heard_restart := 0
var last_tick := -1
var last_alpha := 0.0
var last_x := 0.0
var blended := 0                # frames of one tick whose alpha moved the target
var held := 0                   # ...and whose alpha didn't
var stick_from := {}            # where the player's body was when the stick was pushed
var probed := false
var tagged := false
var refused_short := false
var rang := 0                   # ProbeEvents.rang, heard as predicted
var rang_verified := 0          # ...and verified
var unfocused := ""             # what the runner still held after the window lost its focus with W down; "" if let go
const TURN := Quaternion(0.0, 0.6, 0.0, 0.8)


func _initialize() -> void:
	# The events autoload run.cmake adds: its signal, as this machine's code hears it (looked up by name, since this
	# script is compiled before the autoload is there)
	var events := root.get_node_or_null("ProbeEvents")
	if events:
		Simulated.local(events.rang, func(by: int) -> void: rang += by)
		Simulated.verified(events.rang, func(by: int) -> void: rang_verified += by)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _fire_action(pressed: bool) -> void:
	var event := InputEventAction.new()
	event.action = &"fire"
	event.pressed = pressed
	Input.parse_input_event(event)
	Input.flush_buffered_events()


func _space(pressed: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = KEY_SPACE
	event.pressed = pressed
	Input.parse_input_event(event)
	Input.flush_buffered_events()


func _process(_delta: float) -> bool:
	frames += 1
	var scene := current_scene
	if scene == null:
		return false
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if frames == 2:
		for n in _simulated(scene):
			if n is Node3D:
				start[n] = (n as Node3D).global_transform
	# Between two ticks a node shows the match blended by the frame's alpha: a swaying target moves on frames that
	# show the same tick
	var swaying := scene.get_node_or_null("Target1") as Node3D
	if swaying and runner and runner.packet:
		if tick == last_tick and tick > 0 and runner.packet.alpha != last_alpha:
			if swaying.global_position.x != last_x:
				blended += 1
			else:
				held += 1
		last_tick = tick
		last_alpha = runner.packet.alpha
		last_x = swaying.global_position.x
	# An action pressed with no key, as a TouchScreenButton does, fires. So does the Space event, once those bullets are gone
	if runner and runner.simulation and tick >= 10 and action_at < 0:
		_fire_action(true)
		action_at = tick
	if action_at >= 0 and tick >= action_at + 10 and not action_released:
		action_fired = saw_bullet
		action_released = true
		_fire_action(false)
	if action_released and fired_at < 0 and tick >= 40 and Simulated.find_all(Bullet).is_empty():
		saw_bullet = false
		_space(true)
		fired_at = tick
	if fired_at >= 0 and tick >= fired_at + 20 and not released:
		_space(false)
		released = true
	# W, the right mouse button and a pad's Y pressed as Godot hands them to the runner, then the window loses its focus
	# (alt-tab): Godot sends no release for what is let go in another window, so the runner lets go of what it held
	if runner and runner.simulation and tick >= 30 and unfocused == "":
		unfocused = _loses_focus(runner, Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
		if unfocused == "let go":
			unfocused = _loses_focus(runner, Node.NOTIFICATION_WM_WINDOW_FOCUS_OUT) # What a web export has of it
	if not Simulated.find_all(Bullet).is_empty():
		saw_bullet = true
	if listening == null and not Simulated.find_all(Player).is_empty():
		listening = Simulated.find_all(Player)[0]
		Simulated.local(listening.restarted, func() -> void: heard_restart += 1)
	# The probe's command with a value of each kind; one with too few values is refused here, and sends nothing
	var probe := scene.get_node_or_null("Probe")
	if probe and tick >= 70 and not probed and not Simulated.find_all(Target).is_empty():
		var pick: Node = scene.get_node("Target2")
		var toggle := InputEventKey.new()
		toggle.pressed = true
		toggle.physical_keycode = KEY_QUOTELEFT
		runner._input(toggle)
		var console: Variant = runner._console
		console._path = "res://.godot/console-test.txt"
		assert("[local]" in console._line("Probe.set_fov ", 1))
		assert(console._line("Probe.set_fov 1/0", 6).begins_with("!"))
		assert(console._line("Probe.set_fov 4*15", 6).begins_with("+60"))
		assert(probe.get_meta("test_fov") == 60.0)
		assert(console._line("bind F9 Probe.set_fov 5*15", 6).begins_with("="))
		assert(probe.get_meta("test_fov") == 60.0)
		assert(console._line("F9", 8).begins_with("75"))
		assert(probe.get_meta("test_fov") == 75.0)
		console._line("unbind F9", 6)
		console._field.text = "give_b"
		console._field.caret_column = 6
		var tab := InputEventKey.new()
		tab.pressed = true
		tab.keycode = KEY_TAB
		runner._input(tab)
		assert(console._field.text == "give_bonus ")
		console._field.text = "give_bonus 1/0"
		console._submit(console._field.text)
		assert(console._field.text == "give_bonus 1/0")
		# Both Probe and ProbeChild match. Select by the stable token the console itself printed.
		var choices: String = runner.simulation.dev_console("give_bonus 37", 0)
		var lineage: int = probe.entity.lineage
		var token := "@%x:%s" % [probe.entity.birth, ("%x%08x" % [(lineage >> 32) & 0xffffffff, lineage & 0xffffffff]).lstrip("0")]
		var one: String = runner.simulation.dev_console("give_bonus 37 ", 2)
		var two: String = runner.simulation.dev_console(one, 2)
		assert(one != two and (token in one or token in two))
		if token in choices.split("\n"):
			console._submit("bind F6 give_bonus (40 - 3) " + token)
			runner.simulation.dev_console("", 10)
			console.setup(runner.simulation)
		runner._input(toggle)
		var shortcut := InputEventKey.new()
		shortcut.pressed = true
		shortcut.physical_keycode = KEY_F6
		runner._input(shortcut)
		_other_console_key(runner)
		refused_short = not Simulated.send_command(probe.add, [5])
		probed = Simulated.send_command(probe.add, [5, Vector3(1, 2, 3), 2.0, true, TURN, pick])
		tagged = Simulated.send_command(probe.tag, ["elite", [10, 20, 30]])
	# A gamepad, as Godot's Input has one: its left stick pushed right and a little up from tick 100, past the
	# deadzone; unevenly, so that get_vector's one round deadzone and a deadzone for each action steer apart
	if tick >= 100 and stick_from.is_empty() and not Simulated.find_all(Player).is_empty():
		var body: Node3D = Simulated.find_all(Player)[0]
		stick_from = {"at": body.global_position, "tick": tick}
		for axis in [[JOY_AXIS_LEFT_X, 0.9], [JOY_AXIS_LEFT_Y, -0.3]]:
			var m := InputEventJoypadMotion.new()
			m.device = 0
			m.axis = axis[0]
			m.axis_value = axis[1]
			Input.parse_input_event(m)
	if tick >= 90 and not restarted:
		restarted = Simulated.send_command((scene.get_node("Arena") as Arena).restart)
	# Headless Godot runs frames as fast as it can: the test waits for the match's ticks, to a limit
	var ticking := runner != null and runner.error == "" and tick < 120
	if ticking and Time.get_ticks_msec() < 30000:
		return false
	var failures := PackedStringArray()
	# The HUD says why a match ended: a host that left, a kick's own words; nothing while one runs
	var hud = load("res://hud.gd")
	var host_left: String = hud.why_ended({"state": 0, "reason": 3, "message": "", "verified_tick": 0})
	var kicked: String = hud.why_ended({"state": 0, "reason": 6, "message": "be nice", "verified_tick": 0})
	var playing: String = hud.why_ended({"state": 2, "reason": 3, "message": "", "verified_tick": 900})
	var left: String = hud.why_ended({"state": 0, "reason": 0, "message": "", "verified_tick": 0})
	var opening: String = hud.status_line({"state": 2, "player": 1, "server": true, "open": true, "room": ""})
	var opened: String = hud.status_line({"state": 2, "player": 1, "server": true, "open": true, "room": "ABC123"})
	if not "opening to others" in opening or "at ," in opening or not "open to others at ABC123" in opened:
		failures.append("the HUD should say the match is opening until its room has a code, then the code: '%s', '%s'" % [opening, opened])
	if not "host left" in host_left or not "be nice" in kicked or playing != "" or not "Not in a match" in left:
		failures.append("the HUD should say a match ended because its host left, a kick's message, nothing while playing, and how to play after leaving: '%s', '%s', '%s', '%s'" % [host_left, kicked, playing, left])
	if runner == null:
		failures.append("there's no Purr autoload: the plugin adds it, and project.godot lists it")
	elif runner.error != "":
		failures.append("the runner failed: " + runner.error)
	elif tick < 120:
		failures.append("the match didn't run: tick %d after %d frames and %d ms" % [tick, frames, Time.get_ticks_msec()])
	var players := Simulated.find_all(Player)
	if players.size() != 1:
		failures.append("the solo player should have one body, and %d were found" % players.size())
	elif not (players[0] as Player).is_owner:
		failures.append("the solo player's body isn't theirs (is_owner is false)")
	var targets := Simulated.find_all(Target)
	if targets.size() != 3:
		failures.append("the arena has 3 targets, and %d are alive" % targets.size())
	for t: Target in targets:
		var was: Transform3D = start.get(t, Transform3D())
		if is_equal_approx(was.origin.x, t.global_position.x):
			failures.append("%s didn't sway: x %s then %s" % [t.name, was.origin.x, t.global_position.x])
	if Simulated.find_all(Crate).size() != 2:
		failures.append("the arena has 2 crates, and %d are alive" % Simulated.find_all(Crate).size())
	if Simulated.find_all(Arena).size() != 1:
		failures.append("the Arena node isn't alive in the match")
	if unfocused != "let go":
		failures.append("W, the right mouse button and the pad's Y were down as the window lost its focus, and the runner still held %s: what is let go in another window stays down in the match" % ("nothing it was told of" if unfocused == "" else unfocused))
	if not action_fired:
		failures.append("an InputEventAction held `fire` from tick %d and no bullet was spawned" % action_at)
	if not saw_bullet:
		failures.append("Space was held from tick %d and no bullet was spawned" % fired_at)
	if not restarted:
		failures.append("Simulated.send_command(arena.restart) was refused: the errors above say why")
	elif heard_restart != 1:
		failures.append("the match sent the player's body `restarted` once, and its node emitted it %d times on this machine" % heard_restart)
	if probe == null:
		failures.append("the test's Probe isn't in the arena: run.cmake adds it")
	elif not probed:
		failures.append("Simulated.send_command(probe.add, [...]) was refused: the errors above say why")
	else:
		if not refused_short:
			failures.append("the probe's `add` was sent with 1 value of its 6")
		if probe.dev_bonus != 37:
			failures.append("the built-in console didn't send give_bonus 37")
		var got := [probe.total, probe.aim, probe.flagged, probe.turned, probe.picked]
		var want := [5, Vector3(2, 4, 6), true, TURN, current_scene.get_node("Target2")]
		if got != want:
			failures.append("the probe's `add` kept %s, and was sent what makes %s" % [str(got), str(want)])
		# Its _tick reads the picked target's hp and sets its sway, through the match
		var picked: Node = current_scene.get_node("Target2")
		if probe.seen_hp != picked.hp or picked.sway != 3.0:
			failures.append("the probe read Target2's hp as %d (it's %d) and set its sway to 3.0 (it's %s)" % [probe.seen_hp, picked.hp, picked.sway])
		var rank := 2 if probe.seen_hp >= 2 and probe.seen_hp <= 3 else (1 if probe.seen_hp == 1 else 0)
		if probe.rank != rank:
			failures.append("the probe's `match` on hp %d made rank %d, and GDScript's makes %d" % [probe.seen_hp, probe.rank, rank])
		# `add` sent the probe `poked`: heard once as this machine ran the tick, once more as the server confirmed it
		if probe._poked != 5 or probe._poked_verified != 5:
			failures.append("`poked` (5) was sent once: `poked.connect` heard %d and `Simulated.verified(poked).connect` heard %d" % [probe._poked, probe._poked_verified])
		# ProbeSystems ordered step_one -> step_two -> step_post across Stages.TICK and Stages.PHYSICS
		# Load after the scene's autoloads are ready. Probe references ProbeEvents.
		var systems = load("res://tests/probe/probe_systems.gd")
		if probe.system_poked != 5 or systems._predicted != 5 or systems._confirmed != 5:
			failures.append("static poked(5) expected 5 for each handler. Got %d, %d, %d" % [probe.system_poked, systems._predicted, systems._confirmed])
		if systems._lost != 5:
			failures.append("static component signal expected 5 health lost, got %d" % systems._lost)
		if systems._observed_hp != 45:
			failures.append("static changed_local saw hp %d" % systems._observed_hp)
		if systems._static_hp != 45 or systems._static_joins != 1:
			failures.append("static view and event expected hp 45, joins 1. Got %d, %d" % [systems._static_hp, systems._static_joins])
		if probe.order_trace != 123:
			failures.append("ProbeSystems should produce order_trace 123 across Stages.TICK and Stages.PHYSICS, and kept %d" % probe.order_trace)
		# ProbeHealth child SimulatedComponent synced onto its Godot Node
		var ph := probe.get_node_or_null("ProbeHealth")
		if ph == null:
			failures.append("the test's ProbeHealth isn't under Probe: run.cmake adds it")
		elif not ph.alive or ph.hp != 45 or ph.ticks_seen < 100:
			failures.append("ProbeHealth should be alive with hp 45 and ticks_seen >= 100, and has alive=%s, hp=%d, ticks_seen=%d" % [str(ph.alive), ph.hp, ph.ticks_seen])
		# Command with String + Array[int] payload, plus inline Simulated.view / Simulated.view_verified
		if not tagged:
			failures.append("Simulated.send_command(probe.tag, [\"elite\", [10, 20, 30]]) was refused: the errors above say why")
		elif probe.tag_len != 5 or not probe.tag_matched or probe.score_sum != 60:
			failures.append("probe.tag(\"elite\", [10, 20, 30]) should keep tag_len=5, tag_matched=true, score_sum=60, and kept (%d, %s, %d)" % [probe.tag_len, str(probe.tag_matched), probe.score_sum])
		elif probe._viewed != 5 or probe._viewed_verified != 60:
			failures.append("probe.tag's Simulated.view lambdas should set _viewed=5 and _viewed_verified=60, and kept (%d, %d)" % [probe._viewed, probe._viewed_verified])
		elif probe._called != 105 or probe._called_static != 60 or probe._called_verified != 65:
			failures.append("probe.tag's view calls should play once each: _show_tag(5) with its default 100 (105), the static _show_sum(60) and the verified _show_confirmed(60, \"elite\") (65), and kept (%d, %d, %d)" % [probe._called, probe._called_static, probe._called_verified])
	# The Blip the Probe spawned, freed 10 ticks on: its view heard each as predicted and as verified, once
	var heard: Array = root.get_meta(&"blip_heard", [])
	for what in ["spawned", "spawned verified", "destroyed", "destroyed verified", "shown"]:
		if heard.count(what) != 1:
			failures.append("the Blip the Probe spawned and freed should have heard `%s` once, and heard %s" % [what, str(heard)])
			break
	# ...and no `hidden`: a destroyed entity is heard `destroyed`, which `hidden` doesn't say again
	if heard.has("hidden"):
		failures.append("the Blip was destroyed, which `destroyed` says, and heard `hidden` too: %s" % str(heard))
	# ProbeEvents.rang (5), sent to the whole match by `add`: every Probe's _on_rang ran, ProbeChild's too, and this
	# machine heard it once as predicted and once as verified
	var rang_child := scene.get_node_or_null("ProbeChild")
	if probe != null and (probe.rung != 5 or rang_child == null or rang_child.rung != 5 or rang != 5 or rang_verified != 5):
		failures.append("ProbeEvents.rang(5) was sent to the whole match once: Probe kept %d, ProbeChild %s, and this machine heard %d and verified %d" % [
			probe.rung, str(rang_child.rung) if rang_child else "none", rang, rang_verified])
	# Simulated.player_joined: this machine's player, once
	var me: int = runner.status.get("player", -1) if runner else -1
	if probe != null and (probe._joined != [me] or probe._rejoined != [false]):
		failures.append("Simulated.player_joined should have named this machine's player %d once, new to the match, and named %s, rejoined %s" % [
			me, str(probe._joined), str(probe._rejoined)])
	# A script that extends Probe: its own _tick in place of Probe's (which would make rank 0), Probe's fields,
	# const and helper reached from it
	var child := scene.get_node_or_null("ProbeChild")
	if child == null:
		failures.append("the test's ProbeChild isn't in the arena: run.cmake adds it")
	elif child.rank != 7 or child.doubled != 16 or child.total < 60 or absf(child.total - child.aim.y) > 1.0:
		failures.append("ProbeChild should keep Probe's rank 7 (Probe's _tick not run on it), make doubled 16 and count total and aim.y up each tick, and has rank %d, doubled %d, total %d, aim.y %s" % [child.rank, child.doubled, child.total, child.aim.y])
	# Probe loaded here, not named: it reaches the ProbeEvents autoload, which isn't there yet as this script compiles
	if child != null and not child in Simulated.find_all(load("res://tests/probe/probe.gd")):
		failures.append("Simulated.find_all(Probe) in this machine's code should find ProbeChild, which extends Probe, as simulated code's does")
	# A simulated node nested under another rides along, on screen and in the match
	var mover := scene.get_node_or_null("Mover") as Node3D
	var rider := scene.get_node_or_null("Mover/Rider") as Node3D
	if mover == null or rider == null:
		failures.append("the test's Mover and Rider aren't in the arena: run.cmake adds them")
	elif mover.global_position.x < 1.0 or absf(rider.global_position.x - mover.global_position.x - 2.0) > 0.01 \
			or absf(rider.seen_x - mover.global_position.x - 2.0) > 0.1:
		failures.append("the Rider nested 2 m right of the Mover should ride along: the Mover is at x %.3f, the Rider shown at %.3f, and its code saw %.3f" % [mover.global_position.x, rider.global_position.x, rider.seen_x])
	# Nested under a body that moves: the Passenger, 2 m above Target2, sways with it, on screen and in its own code
	var carrier := scene.get_node_or_null("Target2") as Node3D
	var passenger := scene.get_node_or_null("Target2/Passenger") as Node3D
	if carrier == null or passenger == null:
		failures.append("the test's Passenger isn't under Target2: run.cmake adds it")
	elif passenger.global_position.distance_to(carrier.global_position + Vector3(0, 2, 0)) > 0.01 \
			or absf(passenger.seen_x - carrier.global_position.x) > 0.1 \
			or absf(carrier.global_position.x - (start[carrier] as Transform3D).origin.x) < 0.1:
		failures.append("the Passenger nested 2 m above Target2 should sway with it: Target2 is at %s (it began at %s), the Passenger shown at %s, and its code saw x %.3f" % [carrier.global_position, (start[carrier] as Transform3D).origin, passenger.global_position, passenger.seen_x])
	# `super(delta)` in FastMover's _tick runs Mover's, then FastMover's own step: twice as far as the Mover
	var fast := scene.get_node_or_null("FastMover") as Node3D
	if fast == null:
		failures.append("the test's FastMover isn't in the arena: run.cmake adds it")
	elif mover != null and (fast.steps < 60 or absf(fast.global_position.x - 2.0 * mover.global_position.x) > 0.05):
		failures.append("FastMover's _tick calls super(delta) and steps as much again, so it should be at x %.3f (twice the Mover's), and is at %.3f after %d ticks" % [2.0 * mover.global_position.x, fast.global_position.x, fast.steps])
	# A helper a child writes again: Strider's _tick, run for the Sprinter, calls the Sprinter's stride (3, not 1)
	var strider := scene.get_node_or_null("Strider") as Node3D
	var sprinter := scene.get_node_or_null("Sprinter") as Node3D
	if strider == null or sprinter == null:
		failures.append("the test's Strider and Sprinter aren't in the arena: run.cmake adds them")
	elif strider.position.x < 1.0 or absf(sprinter.position.x - 3.0 * strider.position.x) > 0.05:
		failures.append("the Sprinter writes stride() again (3), which Strider's _tick calls, so it should be at x %.3f (three times the Strider's), and is at %.3f" % [3.0 * strider.position.x, sprinter.position.x])
	# Another node's place read from simulated code: the Mover's (a find_all row), the picked target's (a typed field)
	if mover != null and rider != null and absf(rider.mover_x - mover.global_position.x) > 0.1:
		failures.append("the Rider read the Mover's global_position.x as %.3f, and it's at %.3f" % [rider.mover_x, mover.global_position.x])
	var target2 := scene.get_node_or_null("Target2") as Node3D
	if probe != null and target2 != null and probe.picked_at.distance_to(target2.global_position) > 0.5:
		failures.append("the Probe read Target2's global_position as %s, and it's at %s" % [probe.picked_at, target2.global_position])
	# Another node's helper called from simulated code: Target2's swayed(), its place less its home
	if probe != null and target2 != null and (absf(probe.picked_swayed - (target2.position.x - target2.home.x)) > 0.1):
		failures.append("the Probe's call of Target2.swayed() gave %.3f, and Target2 has swayed %.3f" % [probe.picked_swayed, target2.position.x - target2.home.x])
	if stick_from.is_empty():
		failures.append("the gamepad's stick was never pushed: no body at tick 100")
	elif players.size() == 1:
		var moved: Vector3 = (players[0] as Node3D).global_position - stick_from.at
		# The way Godot's own get_vector reads the stick: the body went that way
		var godot_way := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
		var went := Vector2(moved.x, moved.z)
		if moved.x < 0.5 or moved.z > -0.2:
			failures.append("the left stick was held right and up from tick %d, and the body moved %s (right is +x, up the stick -z)" % [stick_from.tick, moved])
		elif absf(rad_to_deg(went.angle_to(godot_way))) > 4.0:
			failures.append("the left stick steered the body toward %s, and Godot's Input.get_vector reads it as %s: %.1f degrees apart" % [went.normalized(), godot_way.normalized(), rad_to_deg(went.angle_to(godot_way))])
	# Workers (tests/probe/carver.gd): the Carver awaited two of the built game's from its _process, and they made what
	# the same functions make as plain GDScript, on a later frame than the one that started them. Then more by their
	# handles (Simulated.start_worker), including two terrain samples, one cancelled and one allowed to finish
	var carver := scene.get_node_or_null("Carver")
	if carver == null:
		failures.append("the test's Carver isn't in the arena: run.cmake adds it")
	elif runner != null and not (runner.has_worker("Carver_build_heights") and runner.has_worker("Carver_label") and runner.has_worker("Carver_peak")):
		failures.append("the built game should have the workers Carver_build_heights, Carver_label and Carver_peak, which `Simulated.worker(build_heights, ...)`, `Simulated.worker(Carver.label, ...)` and `Simulated.start_worker(peak, ...)` in carver.gd make of those functions")
	elif carver._heights != carver.build_heights(7, 8) or carver._heights.size() != 64:
		failures.append("`await Simulated.worker(build_heights, 7, 8)` should return the 64 heights build_heights(7, 8) makes, and returned %s (asked on frame %d)" % [str(carver._heights), carver._asked_frame])
	elif carver._label != "Hills 7":
		failures.append("`await Simulated.worker(Carver.label, \"Hills\", 7)` should return \"Hills 7\", and returned \"%s\"" % carver._label)
	elif carver._heights_frame <= carver._asked_frame:
		failures.append("the Carver's worker was started on frame %d and its heights were there on frame %d: a worker's result comes on a later frame, so the function ran at the call" % [carver._asked_frame, carver._heights_frame])
	elif carver._urgent == null or not carver._urgent.finished or carver._peak != carver.peak(7, 8) or carver._urgent.value != carver._peak:
		failures.append("`await task.done` of `Simulated.start_worker(peak, 7, 8)` should give %s, the task's `finished` and `value` saying the same, and gave %s (started on frame %d)" % [carver.peak(7, 8), carver._peak, carver._started_frame])
	elif carver._peak_frame <= carver._started_frame:
		failures.append("the Carver's task was started on frame %d and its `done` was emitted on frame %d: it comes on a later frame" % [carver._started_frame, carver._peak_frame])
	elif carver._own_priority != Simulated.BACKGROUND or carver._urgent.priority != Simulated.URGENT:
		failures.append("a start of `peak` should have the priority `Simulated.worker_priority(peak, Simulated.BACKGROUND)` gave the worker in _ready (2), then the `task.priority = Simulated.URGENT` of its own (1): %d, then %d" % [carver._own_priority, carver._urgent.priority])
	elif not carver._sample_started or not carver._sample.finished or carver._sample.value != PackedFloat32Array([29.5, 3.5, 7.5]):
		failures.append("the terrain worker must sample the original packed heights, cell order and offsets from the typed containers")
	elif carver._stopped_heard or carver._stopped.finished or not carver._stopped.cancelled:
		failures.append("the Carver's task cancelled as it was started should never emit `done` nor finish (heard %s, finished %s, cancelled %s)" % [carver._stopped_heard, carver._stopped.finished, carver._stopped.cancelled])
	elif not carver._unawaited.finished or carver._unawaited.value != "Peaks 9":
		failures.append("the Carver's task nothing awaited, `Simulated.start_worker(Carver.label, \"Peaks\", 9)`, should say `finished` and the `value` \"Peaks 9\": finished %s, value %s" % [carver._unawaited.finished, str(carver._unawaited.value)])
	if blended < 5:
		failures.append("Target1 moved on %d frames that showed one tick at another alpha, and stood still on %d: nodes aren't blended between ticks" % [blended, held])
	var ok := failures.is_empty()
	for sc in ["C01_lifecycle", "C02_commands_ownership", "C03_events_local_verified", "C04_refs_queries_inheritance", "C07_arena_multiplayer"]:
		var rec := {"scenario": sc, "frontend": "godot", "pass": ok, "ticks": tick}
		if not ok:
			rec["reason"] = failures[0]
		print("PURR_CONFORMANCE " + JSON.stringify(rec))
	if ok:
		print("ok: tick %d, a player, 3 targets swaying, 2 crates, a bullet fired, restart sent, a command's 6 values kept, the stick steered, Target1 blended on %d frames between ticks (%d held)" % [tick, blended, held])
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return false


func _simulated(node: Node) -> Array:
	var out := []
	if node.get("alive") != null:
		out.append(node)
	for c in node.get_children():
		out.append_array(_simulated(c))
	return out


# Project Settings > Cheetah > Debug > Console Key: backquote is the game's then, F10 opens and closes the console, and a
# letter only opens it, as commands are typed with it
func _other_console_key(runner: Node) -> void:
	var console: Variant = runner._console
	var press := func(key: Key, echo := false, down := true) -> void:
		var stroke := InputEventKey.new()
		stroke.physical_keycode = key
		stroke.echo = echo
		stroke.pressed = down
		runner._input(stroke)
	assert(runner._console_key == KEY_QUOTELEFT and not console.opened)
	runner._console_key = KEY_F10
	console.setup(runner.simulation, KEY_F10)
	assert(console._line("bind F10 network", 6) == "!F10 opens the console. Choose another key.")
	press.call(KEY_QUOTELEFT)
	press.call(KEY_QUOTELEFT, false, false)
	assert(not console.opened)
	press.call(KEY_F10)
	press.call(KEY_F10, true)
	assert(console.opened)
	press.call(KEY_F10, false, false)
	press.call(KEY_F10)
	assert(not console.opened)
	press.call(KEY_F10, false, false)
	runner._console_key = KEY_C
	press.call(KEY_C)
	assert(console.opened and runner._console_opening)
	press.call(KEY_C, false, false)
	press.call(KEY_C)
	assert(console.opened and not runner._console_opening)
	console.toggle()
	runner._console_key = KEY_NONE
	press.call(KEY_NONE)
	assert(not console.opened)
	runner._console_key = KEY_QUOTELEFT
	console.setup(runner.simulation, KEY_QUOTELEFT)


func _loses_focus(runner: PurrRunner, by: int) -> String:
	_three(true)
	var buttons := "mouse %d, pad %d" % [runner._mouse_let_go, runner._pad_buttons]
	runner.notification(by)
	var after := "keys %s, mouse %d, pad %d" % [runner.held_keys(), runner._mouse_let_go, runner._pad_buttons]
	# ...and Godot's own Input lets go of it as the window has the focus again, or its actions still read W
	_three(false)
	if buttons == "mouse 0, pad 8" and after == "keys [], mouse 2, pad 0":
		return "let go"
	return "%s, then %s" % [buttons, after]


func _three(pressed: bool) -> void:
	var w := InputEventKey.new()
	w.physical_keycode = KEY_W
	w.pressed = pressed
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_RIGHT
	click.pressed = pressed
	var pad := InputEventJoypadButton.new()
	pad.button_index = JOY_BUTTON_Y
	pad.pressed = pressed
	for event: InputEvent in [w, click, pad]:
		Input.parse_input_event(event)
	Input.flush_buffered_events()
