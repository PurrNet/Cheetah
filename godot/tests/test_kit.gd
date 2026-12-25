## What Godot's tests wait and ask with from inside the engine, as tools/test_program.mjs is for those outside it:
##   const Kit := preload("test_kit.gd")
##   var late: String = await Kit.until("a player", func() -> bool: return players() == 1, 20.0)   # "" once it holds
##   var said: String = await Kit.ask(port, "GET / HTTP/1.1\r\n\r\n")                               # the whole answer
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
