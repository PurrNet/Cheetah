## What Godot's tests wait and ask with from inside the engine, as tools/test_program.mjs is for those outside it:
##   const Kit := preload("test_kit.gd")
##   var late: String = await Kit.until("a player", func() -> bool: return players() == 1, 20.0)   # "" once it holds
##   var said: String = await Kit.ask(port, "GET / HTTP/1.1\r\n\r\n")                               # the whole answer
@tool
extends RefCounted


## Waits, frame by frame, until `met` holds: "" once it does, and past `seconds` a sentence that says what didn't.
static func until(what: String, met: Callable, seconds := 20.0) -> String:
	var end := Time.get_ticks_msec() + int(seconds * 1000.0)
	while not met.call():
		if Time.get_ticks_msec() > end:
			return "%s: not in %s seconds" % [what, seconds]
		await (Engine.get_main_loop() as SceneTree).process_frame
	return ""


## One request, as a browser sends it, to `port` of this machine, and the whole answer as text.
static func ask(port: int, request: String, seconds := 5.0) -> String:
	var tree := Engine.get_main_loop() as SceneTree
	var peer := StreamPeerTCP.new()
	if peer.connect_to_host("127.0.0.1", port) != OK:
		return "couldn't connect"
	var end := Time.get_ticks_msec() + int(seconds * 1000.0)
	while peer.get_status() == StreamPeerTCP.STATUS_CONNECTING and Time.get_ticks_msec() < end:
		await tree.process_frame
		peer.poll()
	if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
		return "couldn't connect to 127.0.0.1:%d" % port
	peer.put_data(request.to_utf8_buffer())
	var text := ""
	while Time.get_ticks_msec() < end:
		await tree.process_frame
		peer.poll()
		if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
			break
		var available := peer.get_available_bytes()
		if available > 0:
			text += peer.get_utf8_string(available)
	return text


## A key of this machine's keyboard goes down or up, as the window says it: for Godot's own Input (and the Input Map's
## actions, which simulated code reads) and for the match's devices.
static func press(key: Key, down: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.pressed = down
	Input.parse_input_event(event)


## When each of the addon's scripts was last written, by its path
static func addon_times(folder := "res://addons/purr") -> Dictionary:
	var out := {}
	for file in DirAccess.get_files_at(folder):
		if file.ends_with(".gd"):
			out[folder.path_join(file)] = FileAccess.get_modified_time(folder.path_join(file))
	for sub in DirAccess.get_directories_at(folder):
		out.merge(addon_times(folder.path_join(sub)))
	return out


## Which of them the editor wrote since `before` (addon_times): none, or a sentence that says so. Godot writes a script
## marked as edited with the next scene that's saved, and compiles it again under a check that runs it
static func addon_written(before: Dictionary) -> String:
	var now := addon_times()
	var written := now.keys().filter(func(path: String) -> bool: return now[path] != before.get(path))
	return "" if written.is_empty() else "the editor saved the addon's own %s. A static variable of a script is set in that script alone: elsewhere, call a function of it that sets it" % ", ".join(written)
