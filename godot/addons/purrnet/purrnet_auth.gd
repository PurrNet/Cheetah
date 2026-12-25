## Signing in to purrnet.dev from Godot, as Unity's PurrNet window does: the same accounts and the same API key. Sign In
## opens purrnet.dev/auth/unity?port=N in the browser; that page, once the account is signed in there, hands the key to
## this listener on 127.0.0.1:N and the listener stops. The key is kept for this user on this machine, outside every
## project, so a project's files never carry it.
@tool
class_name PurrNetAuth
extends Node

## Signed in or out, or a sign-in stopped
signal changed

## Seconds a sign-in waits for the browser before it stops
var wait := 300.0
## Why the last sign-in stopped without a key ("" when it didn't)
var problem := ""

var _server: TCPServer
var _peers: Array[Dictionary] = []   # [{peer, text}]
var _until := 0


## Where the key is kept: PurrNet's folder in this user's config folder, or $PURRNET_CONFIG
static func key_file() -> String:
	var dir := OS.get_environment("PURRNET_CONFIG")
	if dir == "":
		dir = OS.get_config_dir().path_join("PurrNet")
	return dir.path_join("godot-account.cfg")


## The kept API key, "" when signed out
static func api_key() -> String:
	var file := ConfigFile.new()
	if file.load(key_file()) != OK:
		return ""
	return str(file.get_value("account", "api_key", ""))


## Keeps a key. "" or why it couldn't be kept
static func keep(key: String) -> String:
	DirAccess.make_dir_recursive_absolute(key_file().get_base_dir())
	var file := ConfigFile.new()
	file.set_value("account", "api_key", key)
	var error := file.save(key_file())
	if error != OK:
		return "Couldn't save the sign-in to %s (error %d). Check that the folder can be written." % [key_file(), error]
	return ""


## Forgets the key
static func clear() -> void:
	if FileAccess.file_exists(key_file()):
		DirAccess.remove_absolute(key_file())


## purrnet.dev's sign-in page for this port: the site PurrNetCatalog.api() is on
static func login_url(port: int) -> String:
	return "%s/auth/unity?port=%d" % [_site(), port]


static func _site() -> String:
	return PurrNetCatalog.api().trim_suffix("/").trim_suffix("/api")


func _init() -> void:
	set_process(false)


## Starts a sign-in: listens on 127.0.0.1 and opens the browser (unless `open` is false). The page's URL, or "" when
## nothing could listen (`problem` says why)
func sign_in(open := true) -> String:
	cancel()
	problem = ""
	_server = TCPServer.new()
	var error := _server.listen(0, "127.0.0.1")
	if error != OK:
		_server = null
		problem = "Couldn't listen on 127.0.0.1 for the sign-in (error %d). Try again or use Paste API Key." % error
		changed.emit()
		return ""
	_until = Time.get_ticks_msec() + int(wait * 1000)
	set_process(true)
	var url := login_url(_server.get_local_port())
	if open:
		OS.shell_open(url)
	changed.emit()
	return url


## Whether a sign-in is waiting for the browser
func signing_in() -> bool:
	return _server != null


## Stops a sign-in that is waiting
func cancel() -> void:
	if _server == null:
		return
	for c in _peers:
		c.peer.disconnect_from_host()
	_peers.clear()
	_server.stop()
	_server = null
	set_process(false)


func _exit_tree() -> void:
	cancel()


func _process(_delta: float) -> void:
	if _server == null:
		return
	if Time.get_ticks_msec() > _until:
		cancel()
		problem = "The browser didn't finish the sign-in within %d seconds. Press Sign In again or use Paste API Key." % int(wait)
		changed.emit()
		return
	while _server.is_connection_available():
		_peers.append({"peer": _server.take_connection(), "text": ""})
	for c in _peers.duplicate():
		var peer: StreamPeerTCP = c.peer
		peer.poll()
		if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
			_peers.erase(c)
			continue
		var available := peer.get_available_bytes()
		if available > 0:
			c.text += peer.get_utf8_string(available)
		if not "\r\n\r\n" in c.text:
			if c.text.length() > 16384:
				_peers.erase(c)
				peer.disconnect_from_host()
			continue
		_peers.erase(c)
		var line: String = c.text.get_slice("\r\n", 0)
		var method := line.get_slice(" ", 0)
		var key := _key_of(line.get_slice(" ", 1))
		# Another page could sign this machine in to an account of its own
		if _header(c.text, "origin") != _site():
			_send(peer, 403, "")
			continue
		# The page's fetch, as Unity's listener answers it: Chrome asks first whether a public page may reach this machine
		if method == "OPTIONS":
			_send(peer, 204, "")
			continue
		if key == "":
			_send(peer, 400, "missing key")
			continue
		_send(peer, 200, "ok")
		cancel()
		var why := keep(key)
		problem = why
		changed.emit()
		return


# The key in a request target "/?key=...", decoded; "" when there's none
static func _key_of(target: String) -> String:
	var query := target.get_slice("?", 1) if "?" in target else ""
	for pair in query.split("&"):
		if pair.begins_with("key="):
			return pair.trim_prefix("key=").replace("+", " ").uri_decode().strip_edges()
	return ""


# A header's value in a request's text, "" when it has none
static func _header(text: String, name: String) -> String:
	for line in text.get_slice("\r\n\r\n", 0).split("\r\n").slice(1):
		if line.get_slice(":", 0).to_lower() == name:
			return line.substr(name.length() + 1).strip_edges()
	return ""


static func _send(peer: StreamPeerTCP, code: int, body: String) -> void:
	var reason: String = {200: "OK", 204: "No Content", 400: "Bad Request", 403: "Forbidden"}.get(code, "")
	var head := "HTTP/1.1 %d %s\r\nAccess-Control-Allow-Origin: %s\r\nAccess-Control-Allow-Methods: GET, OPTIONS\r\nAccess-Control-Allow-Private-Network: true\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n" % [code, reason, _site(), body.to_utf8_buffer().size()]
	peer.put_data((head + body).to_utf8_buffer())
	peer.disconnect_from_host()
