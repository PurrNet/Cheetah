extends SceneTree
# Plays Shove by its own buttons and keys (godot/tests/shove.mjs): `alone`, `fall`, `host`, or `friend <the room's code>`

const Kit := preload("res://test_kit.gd")
const KEYS := {"a": KEY_A, "d": KEY_D, "w": KEY_W, "s": KEY_S, "space": KEY_SPACE}
var _held := []
var _failed := false
var game: Round
var hud: CanvasLayer


func _initialize() -> void:
	_run.call_deferred()


func _hold(keys: Array) -> void:
	for key in KEYS:
		if (key in keys) == (key in _held):
			continue
		var event := InputEventKey.new()
		event.physical_keycode = KEYS[key]
		event.keycode = KEYS[key]
		event.pressed = key in keys
		Input.parse_input_event(event)
	_held = keys


func _players() -> Array:
	return Simulated.find_all(Shover) if current_scene else []


func _me() -> Shover:
	for p in _players():
		if p.is_owner:
			return p
	return null


func _state() -> String:
	var text := "round %s, %s s left" % [game.state, game.seconds_left] if is_instance_valid(game) else "no round"
	for p in _players():
		text += "; %d at %s with %d, fell %d" % [p.owner_id, p.position, p.coins, p.falls]
	return text + "; " + str(root.get_node("Purr").status) + " " + str(root.get_node("Purr").error)


func _fail(what: String) -> void:
	if not _failed:
		printerr("FAIL: ", what, ". ", _state())
		quit(1)
	_failed = true


func _until(met: Callable, seconds: float, what: String) -> bool:
	var late: String = await Kit.until(what, met, seconds)
	if late != "":
		_fail(late)
	return late == ""


func _toward(to: Vector3) -> Array:
	var way := to - _me().position
	var keys := []
	if absf(way.x) > 0.2:
		keys.append("d" if way.x > 0.0 else "a")
	if absf(way.z) > 0.2:
		keys.append("s" if way.z > 0.0 else "w")
	return keys


func _run() -> void:
	var args := OS.get_cmdline_user_args()
	change_scene_to_file("res://main.tscn")
	Session.start()
	if not await _until(func() -> bool: return _me() != null, 30.0, "my player"):
		return
	game = current_scene.get_node("Round")
	hud = current_scene.get_node("Hud")
	await {"alone": _alone, "fall": _fall, "host": _host, "friend": _friend}[args[0]].call()
	_hold([])
	if not _failed:
		print("ok: ", args[0])
		quit()


func _alone() -> void:
	var most := 0
	for n in [1, 2]:
		hud.ready_button.pressed.emit()
		if not await _until(func() -> bool: return game.state == Round.State.PLAYING, 10.0, "the round to start"):
			return
		if game.rounds != n:
			return _fail("round %d is said to be %d" % [n, game.rounds])
		while game.state == Round.State.PLAYING:
			var nearest: Coin = null
			for coin in Simulated.find_all(Coin):
				if nearest == null or coin.position.distance_to(_me().position) < nearest.position.distance_to(_me().position):
					nearest = coin
			# The second round is played standing still from half on, for the bot to come
			_hold(_toward(nearest.position) if nearest and (n == 1 or game.seconds_left > 8) else [])
			most = maxi(most, _me().coins)
			await process_frame
		_hold([])
		if not await _until(func() -> bool: return "won with" in hud.line.text, 5.0, "the winner on the screen"):
			return
		if not Simulated.find_all(Coin).is_empty():
			return _fail("the round's coins are still there")
	if most == 0: # How many, and in which round, is the luck of who is pushed off first
		return _fail("no coin was taken")
	var bot: Hunter = current_scene.get_node("Hunter")
	print("[measured] Shove alone: ", hud.line.text, ", the hunter hit ", bot.hits, " times")
	if bot.hits == 0:
		_fail("the bot never reached the player; it is at %s" % bot.position)


func _fall() -> void:
	_hold(["a"])
	if not await _until(func() -> bool: return _me().falls == 1, 20.0, "the player to fall"):
		return
	_hold([])
	await _until(func() -> bool: return _me().position.y > 0.5, 5.0, "the player to be back")


func _host() -> void:
	hud.get_node("Box/Host").pressed.emit()
	if not await _until(func() -> bool: return Session.room != "" and not Session.room.contains(":"), 60.0, "a room's code"):
		return
	print("ok: room ", Session.room, ".")
	if not await _until(func() -> bool: return _players().size() == 2, 60.0, "the friend"):
		return
	hud.ready_button.pressed.emit()
	if not await _until(func() -> bool: return game.state == Round.State.PLAYING, 30.0, "both to be ready"):
		return
	# Stands still to be shoved
	var from := _me().position
	if not await _until(func() -> bool: return game.state == Round.State.OVER, 60.0, "the round to end"):
		return
	if _me().falls == 0 and _me().position.distance_to(from) < 0.5:
		return _fail("the friend didn't shove the host")
	await create_timer(0.5).timeout
	print("ok: won ", hud.line.text, ".")
	await _until(func() -> bool: return _players().size() == 1, 60.0, "the friend to leave")


func _friend() -> void:
	hud.code.text = OS.get_cmdline_user_args()[1]
	hud.get_node("Box/Join").pressed.emit()
	if not await _until(func() -> bool: return _players().size() == 2 and _me() != null, 60.0, "both players"):
		return
	await create_timer(0.5).timeout
	hud.ready_button.pressed.emit()
	if not await _until(func() -> bool: return game.state == Round.State.PLAYING, 30.0, "both to be ready"):
		return
	while game.state == Round.State.PLAYING:
		for p in _players():
			if _me() != null and p != _me():
				var keys := _toward(p.position)
				if p.position.distance_to(_me().position) < 3.0 and Engine.get_process_frames() % 10 < 5:
					keys.append("space")
				_hold(keys)
		await process_frame
	_hold([])
	await create_timer(0.5).timeout
	print("ok: won ", hud.line.text, ".")
	await create_timer(2.0).timeout
	Session.leave()
	await create_timer(1.0).timeout
