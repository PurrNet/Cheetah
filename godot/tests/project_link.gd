## Linking a free PurrNet project (addons/purrnet's PurrNetProjectLink), as Unity's PurrTransport inspector does,
## against a purrnet.dev of this test's own on 127.0.0.1: signed out, the link signs in first (the browser hands the
## key to a listener on 127.0.0.1) and then makes the project, POST /api/projects {name} with the key; its public key,
## id and name are kept in project.godot, where PurrRunner.project_key() reads them for the embed; Unlink forgets
## them; Use Existing... signs in and lists without making one; a project purrnet.dev refuses (400) or answers without a key says so and links nothing. The inspector row is
## on a PurrRunner alone.
extends SceneTree

const Kit := preload("test_kit.gd")

var server := TCPServer.new()
var port := 0
var connections := []           # [{peer, text}]
var asked := []                 # each POST /api/projects: {auth, body}
var answer := {}                # what the next POST /api/projects answers: {code, body}
var failures := PackedStringArray()
var done := false
var started := false
var began := 0                  # When, on the engine's clock: it was minutes in starting on a busy machine


func _initialize() -> void:
	if server.listen(0, "127.0.0.1") != OK:
		printerr("FAIL: the test's server couldn't listen on 127.0.0.1")
		quit(1)
		return
	port = server.get_local_port()
	OS.set_environment("PURRNET_API", "http://127.0.0.1:%d/api" % port)
	OS.set_environment("PURRNET_CONFIG", ProjectSettings.globalize_path("user://project-link-test/config"))


func _process(_delta: float) -> bool:
	_serve()
	if not started:
		started = true
		began = Time.get_ticks_msec()
		_run()
	if not done and Time.get_ticks_msec() - began > 45000:
		for f in failures:
			printerr("FAIL: " + f)
		printerr("FAIL: the test didn't finish in 45 s: a script error above stopped it, or an answer never came")
		done = true
		quit(1)
	return done


func _run() -> void:
	PurrNetAuth.clear()
	PurrNetProjectLink.unlink()
	var link := PurrNetProjectLink.new()
	link.open_browser = false
	root.add_child(link)
	await process_frame

	_check(not PurrNetProjectLink.linked() and PurrRunner.project_key() == "", "nothing is linked at first")
	_check(link.label() == "Sign In & Link Free Project", "signed out, the button signs in first: %s" % link.label())

	# Signed out: the sign-in first, then the project made with the key it gave
	answer = {"code": 201, "body": {"project": {"id": "proj_1", "name": "Purr Demo", "publicKey": "pk_live_abc"}, "url": null}}
	link.start()
	_check(link.busy() and link.label() == "Waiting for sign-in...", "it waits for the browser: %s" % link.label())
	var at := int(link.sign_in_url.get_slice("port=", 1))
	_check(at > 0, "the sign-in page names the listener's port: %s" % link.sign_in_url)
	var said := await Kit.ask(at, "GET /?key=pk_good HTTP/1.1\r\nHost: localhost:%d\r\nOrigin: http://127.0.0.1:%d\r\n\r\n" % [at, port])
	_check(said.begins_with("HTTP/1.1 200"), "the key's call is answered ok: %s" % said.get_slice("\r\n", 0))
	_holds(await Kit.until("the link's end", func() -> bool: return not link.busy()))
	_check(asked.size() == 1, "one project was asked for, and %d were" % asked.size())
	if asked.size() > 0:
		_check(asked[0].auth == "Bearer pk_good", "the project is asked for with the account's key: '%s'" % asked[0].auth)
		var body = JSON.parse_string(asked[0].body)
		var expected := PurrNetProjectLink.godot_project_name()
		_check(typeof(body) == TYPE_DICTIONARY and body.get("name") == expected and expected != "",
			"the project is named after this one ('%s'): %s" % [expected, asked[0].body])
	_check(link.problem == "", "linked with no problem: %s" % link.problem)
	_check(PurrRunner.project_key() == "pk_live_abc", "PurrRunner reads the project's key: '%s'" % PurrRunner.project_key())
	_check(PurrNetProjectLink.project_name() == "Purr Demo", "the link names the project: '%s'" % PurrNetProjectLink.project_name())
	_check(ProjectSettings.get_setting(PurrNetProjectLink.ID_SETTING, "") == "proj_1", "the project's id is kept")
	var saved := FileAccess.get_file_as_string("res://project.godot")
	_check("pk_live_abc" in saved and "proj_1" in saved, "project.godot carries the link, for exported games")

	# Unlink forgets it here
	_check(PurrNetProjectLink.unlink() == "", "unlinked")
	_check(not PurrNetProjectLink.linked() and PurrRunner.project_key() == "", "unlinked, nothing is read")
	_check(not "pk_live_abc" in FileAccess.get_file_as_string("res://project.godot"), "project.godot no longer carries it")

	# Signed in now: a project purrnet.dev refuses says why and links nothing
	_check(link.label() == "Link Free Project", "signed in, the button links at once: %s" % link.label())
	answer = {"code": 400, "body": {"error": "You have reached the free project limit", "code": "project_limit"}}
	link.start()
	_holds(await Kit.until("the link's end", func() -> bool: return not link.busy()))
	_check("free project limit" in link.problem and "(400)" in link.problem and not PurrNetProjectLink.linked(),
		"a refused project says purrnet.dev's reason and links nothing: %s" % link.problem)

	# ...and one made without a key links nothing either
	answer = {"code": 201, "body": {"project": {"id": "proj_2", "name": "Purr Demo", "publicKey": null}}}
	link.start()
	_holds(await Kit.until("the link's end", func() -> bool: return not link.busy()))
	_check("didn't send its key" in link.problem and not PurrNetProjectLink.linked(),
		"a project without a key links nothing and says so: %s" % link.problem)

	# Signed out with a project already: Use Existing... signs in, lists the account's and makes none
	PurrNetAuth.clear()
	var made := asked.size()
	link.list()
	_check(link.busy(), "signed out, listing waits for the browser")
	at = int(link.sign_in_url.get_slice("port=", 1))
	await Kit.ask(at, "GET /?key=pk_good HTTP/1.1\r\nHost: localhost:%d\r\nOrigin: http://127.0.0.1:%d\r\n\r\n" % [at, port])
	_holds(await Kit.until("the account's projects", func() -> bool: return not link.busy()))
	_check(link.projects.size() == 1 and link.problem == "", "the account's projects are listed: %s %s" % [link.projects, link.problem])
	_check(asked.size() == made and not PurrNetProjectLink.linked(), "signing in to pick a project makes none")
	if link.projects.size() > 0:
		link.use(link.projects[0])
	_check(PurrRunner.project_key() == "pk_live_mine", "the picked project is linked: '%s'" % PurrRunner.project_key())
	PurrNetProjectLink.unlink()

	# The inspector row: on a PurrRunner (and a script extending it), not on other nodes
	var runner := PurrRunner.new()
	var other := Node.new()
	_check(PurrNetProjectLink.shows_on(runner), "the link shows on a PurrRunner's inspector")
	_check(not PurrNetProjectLink.shows_on(other), "and not on another node's")
	runner.free()
	other.free()

	link.queue_free()
	PurrNetAuth.clear()
	PurrNetProjectLink.unlink()
	if failures.is_empty():
		print("ok: a free project linked after signing in, its key kept in project.godot for PurrRunner, unlinked, a refused project and one without a key said")
	else:
		for f in failures:
			printerr("FAIL: " + f)
	done = true
	quit(0 if failures.is_empty() else 1)


func _holds(late: String) -> void:
	_check(late == "", late)


func _check(ok: bool, what: String) -> void:
	if not ok:
		failures.append(what)


# --- The test's purrnet.dev: POST /api/projects, and /api/me for whoever asks

func _serve() -> void:
	while server.is_connection_available():
		connections.append({"peer": server.take_connection(), "text": ""})
	for c in connections.duplicate():
		var peer: StreamPeerTCP = c.peer
		peer.poll()
		if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
			connections.erase(c)
			continue
		var available := peer.get_available_bytes()
		if available > 0:
			c.text += peer.get_utf8_string(available)
		if not "\r\n\r\n" in c.text:
			continue
		var head: String = c.text.get_slice("\r\n\r\n", 0)
		var body: String = c.text.substr(head.length() + 4)
		var auth := ""
		var length := 0
		for line in head.split("\r\n"):
			if line.to_lower().begins_with("authorization:"):
				auth = line.substr(14).strip_edges()
			if line.to_lower().begins_with("content-length:"):
				length = int(line.substr(15).strip_edges())
		if body.to_utf8_buffer().size() < length:
			continue
		connections.erase(c)
		var method := head.get_slice(" ", 0)
		var path := head.get_slice(" ", 1).get_slice("?", 0)
		if method == "POST" and path == "/api/projects":
			asked.append({"auth": auth, "body": body})
			if auth != "Bearer pk_good":
				_send(peer, 401, {"error": "Authentication required"})
			else:
				_send(peer, answer.code, answer.body)
		elif method == "GET" and path == "/api/projects" and auth == "Bearer pk_good":
			_send(peer, 200, {"projects": [{"id": "proj_9", "name": "Mine", "publicKey": "pk_live_mine", "role": "owner"}]})
		elif path == "/api/me" and auth == "Bearer pk_good":
			_send(peer, 200, {"id": "u1", "username": "Tester", "is_admin": false})
		else:
			_send(peer, 404, {"error": "Not found"})


func _send(peer: StreamPeerTCP, code: int, body: Dictionary) -> void:
	var bytes := JSON.stringify(body).to_utf8_buffer()
	var head := "HTTP/1.1 %d X\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n" % [code, bytes.size()]
	peer.put_data(head.to_utf8_buffer())
	peer.put_data(bytes)
	peer.disconnect_from_host()
