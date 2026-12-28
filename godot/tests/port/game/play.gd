## The game played by its keys, the same before Make Simulated changed its scripts and after: walks to the coin, takes it, and
## shoots. What it saw is its last line.
extends SceneTree

const Kit := preload("test_kit.gd")


func _initialize() -> void:
	_play()


func _play() -> void:
	await process_frame
	if root.has_node("Purr"):
		root.get_node("Purr").request(1)   # PurrRunner.Request.START, in a project that may not have the class yet
	change_scene_to_file("res://main.tscn")
	await process_frame
	await process_frame
	var player: Node = current_scene.get_node("Player")
	_key(KEY_RIGHT, true)
	var late: String = await Kit.until("the coin is taken", func() -> bool: return player.coins == 7)
	_key(KEY_RIGHT, false)
	_key(KEY_SPACE, true)
	if late == "":
		late = await Kit.until("a second shot", func() -> bool: return player.shots >= 2)
	_key(KEY_SPACE, false)
	if late == "":
		late = await Kit.until("the shots are gone", func() -> bool: return current_scene.get_children().all(func(n: Node) -> bool: return not "Shot" in n.name))
	var coin := current_scene.get_node_or_null("Coin") as Node3D
	if late == "" and coin != null and coin.is_visible_in_tree():
		late = "the coin is still there"
	print("FAIL: " + late if late != "" else "ok: %d coins, label %s, hud %s" % [player.coins, player.get_node("Label3D").text, current_scene.get_node("Hud/Coins").text])
	quit(0 if late == "" else 1)


func _key(key: Key, pressed: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.keycode = key
	event.pressed = pressed
	Input.parse_input_event(event)
