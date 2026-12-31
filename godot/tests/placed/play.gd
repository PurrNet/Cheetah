## The components of .purr files on nodes of a scene, played: each node has the match's values, and what holds one, in the
## match or on this machine, has its node (a field, a list, a dictionary, a signal's and a change's value, a system's).
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/placed/play.gd -- [rows]
## `rows`: the runner's GDScript writes the fields, as it does on the web.
extends SceneTree

var runner: PurrRunner
var frames := 0
var right := 0
var seen := -1


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	if OS.get_cmdline_user_args().has("rows"):
		_rows.call_deferred()


func _rows() -> void:
	runner = root.get_node("Purr") as PurrRunner
	runner._shown_here = runner.simulation._show_here(false)


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	frames += 1
	if frames > 600:
		return _fail("only %d ticks were shown" % right)
	if runner.packet == null or runner.packet.tick < 5:
		return false
	var knight: PlacedKnight = current_scene.get_node("Knight")
	if knight.ticks == seen:
		return false
	seen = knight.ticks
	for what: String in _wrong(knight, knight.ticks):
		return _fail("tick %d: %s" % [knight.ticks, what])
	right += 1
	if right < 60:
		return false
	print("ok: .purr components on nodes, %d ticks" % right)
	quit(0)
	return true


func _wrong(knight: PlacedKnight, t: int) -> Array:
	var foe: Duel.Player = current_scene.get_node("Post/Player")
	var mate: Duel.Player = current_scene.get_node("Knight/Body")
	var tank: PlacedTank = current_scene.get_node("Yard/Tank")
	var bullets := knight.get_children().filter(func(n: Node) -> bool: return n is PlacedBullet)
	var is_fresh := func(p: Duel.Player) -> bool:
		return p.rounds.size() == 1 and p.rounds[0] is Duel.Stats and p.rounds[0].armor > 0.0 and p.rounds[0].inner.small == 6
	var hud: Label = current_scene.get_node("Hud")
	var is_worn := func(one: Variant) -> bool: return one is Duel.Stats and one.armor >= 2.0 and one.inner.small in [6, 8]
	# A field's numbers glide from one tick to the next, as every float's do
	var near := func(is_now: float, first: float, a_tick: float) -> bool:
		return absf(is_now - (first + a_tick * (t - 0.5))) <= absf(a_tick) * 0.5 + 0.001
	var checks := {
		"a component's own values": foe.health == 1000 - t and near.call(foe.stats.armor, 2.0, 0.5) and foe.stats.inner.small == 6 and foe.team == Duel.Team.Blue,
		"...set in the Inspector": mate.stats.armor == 3.5 and mate.stats.inner.small == 8,
		"...changed by a function of its file": mate.health in [399, 400] and mate.team == Duel.Team.Red and knight.healed in [400, 401],
		"a list of structs": is_fresh.call(foe) and is_fresh.call(mate) and is_fresh.call(tank),
		"a node that a component holds": mate.target == current_scene.get_node("Post") and foe.seen == [knight],
		"a component a script holds": knight.foe == foe and knight.mate == mate and knight.facing == (mate if t % 2 == 0 else foe),
		"...in a list and a dictionary": knight.all == [foe, mate] and knight.by_team == {4: mate},
		"what a script reads of one": knight.living and near.call(knight.armor, 2.0, 0.5) and knight.count == 3,
		"a signal's values": knight._heard.size() == 3 and knight._heard[0] == foe and knight._heard[1] is Duel.Stats and knight._heard[1].armor > 2.0 and knight._heard[2] == [foe, mate],
		"a change's": knight._turned in [[foe, mate], [mate, foe]],
		"a change that a system hears": PlacedFights._hurt.get(foe, [0, 0])[0] == PlacedFights._hurt.get(foe, [0, 0])[1] + 1 and PlacedFights._hurt.has(tank),
		"what a system draws": PlacedFights._drawn.has(foe) and PlacedFights._drawn.has(mate) and PlacedFights._drawn.has(tank),
		"a script that is one and more": tank.fuel == 3000 - t and tank.health == 600 - t and near.call(tank.stats.armor, 7.0, 0.5),
		"a node with no script of its own moves": current_scene.get_node("Post").position.y > 1.0 and current_scene.get_node("Knight/Arm").global_position.x == 3.0,
		"one in a scene that code made": bullets.size() == (1 if t >= 3 else 0) and bullets.all(func(b: PlacedBullet) -> bool:
			return b.shield == b.get_node("Shield") and absf(b.shield.left - 910.0 + 0.5 * b.ticks) <= 0.501),
		"a label that reads one": hud.text.to_int() - foe.health in [0, 1],
		"an event sent to one, which a label hears": hud.blow.size() == 3 and hud.blow[0] - foe.health in [0, 1] and hud.blow[1] == knight and is_worn.call(hud.blow[2]),
		"...and everyone's": hud.others.size() == 3 and hud.blow[0] in hud.others,
		"...and the whole match's, once it's confirmed": t < 30 or _same(hud.over, [[8, [1, 2]], [7, [7, 5]]]),
		"commands that it sends": hud.sent == [true, true, true] and (t < 30 or foe.patches == 42) and mate.patches == 0,
		"an event of its own component that a simulated script hears": tank.taken - tank.health in [0, 1, 2] and (t < 30 or knight.rounds == 30),
		"...and sends": t < 5 or tank._blow.size() == 3 and tank._blow[0] == -5 and tank._blow[1] == current_scene.get_node("Post") and is_worn.call(tank._blow[2]),
		"...and hears here": t < 30 or _same(knight._over, [[8, [1, 2]], [7, [7, 5]]]) and _same(PlacedFights._over, knight._over),
		"one that a system hears": foe.struck in [t - 1, t] and PlacedFights._blows.has(foe) and PlacedFights._blows.has(tank) and PlacedFights._blows[foe][1] == knight,
	}
	return checks.keys().filter(func(what: String) -> bool: return not checks[what]).map(func(what: String) -> String:
		return "%s: foe %s %s %s, mate %s %s %s, knight %s %s %s %s %s, heard %s %s, hurt %s, tank %s %s %s, hud %s, bullets %s" % [what, foe.health, foe.stats.armor, foe.seen,
			mate.health, mate.team, mate.target, knight.facing, knight.all, knight.by_team, knight.armor, knight.count, knight._heard, knight._turned, PlacedFights._hurt,
			tank.fuel, tank.health, tank.stats.armor, hud.text, bullets] + "; hud %s %s %s %s, patches %s %s, knight %s %s %s %s, system %s %s %s" % [hud.blow, hud.others, hud.over,
			hud.sent, foe.patches, mate.patches, tank.taken, knight.rounds, tank._blow, knight._over, foe.struck, PlacedFights._blows, PlacedFights._over])


# Whether each round was heard once, in whatever order
func _same(heard: Array, rounds: Array) -> bool:
	return heard.size() == rounds.size() and rounds.all(func(one: Array) -> bool: return one in heard)


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
