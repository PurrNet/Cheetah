extends CanvasLayer

# The panel: match status, players, zone counts and buttons. It only runs on this machine: Restart sends the
# playground's command, and Open, Connect and Leave call Session.

@onready var _status := $Panel/Box/Status as Label
@onready var _scores := $Panel/Box/Scores as Label
@onready var _address := $Panel/Box/Row/Address as LineEdit
@onready var _purr := get_node("/root/Purr") as PurrRunner

# The UDP port Open also listens on. Connect takes the room code from the status line, or "<address>:<port>".
const PORT := 7777


func _ready() -> void:
	($Panel/Box/Buttons/Restart as Button).pressed.connect(_restart)
	($Panel/Box/Buttons/Open as Button).pressed.connect(func() -> void: Session.open(PORT))
	($Panel/Box/Buttons/Leave as Button).pressed.connect(func() -> void: Session.leave())
	($Panel/Box/Row/Connect as Button).pressed.connect(_connect)


func _connect() -> void:
	var where := _address.text.strip_edges()
	# An address connects over UDP. Anything else is a room code.
	if ":" in where and not _purr.godot_network:
		var parts := where.rsplit(":", true, 1)
		Session.connect_to(parts[0], int(parts[1]))
	else:
		Session.join(where)


## The player, room, ping and tick, as one line
static func status_line(status: Dictionary) -> String:
	var where := "server" if status.get("server", false) else "client"
	var room: String = status.get("room", "")
	# The room code can take a few seconds
	var open := "" if not status.get("open", false) else ", open to others at %s" % room if room != "" else ", opening to others..."
	return "player %d, %s%s, ping %d ms, tick %d" % [status.get("player", 0), where, open, status.get("ping_ms", 0), status.get("verified_tick", 0)]


## Why this machine is in no match. "" while it's in one
static func why_ended(status: Dictionary) -> String:
	if int(status.get("state", 0)) != 0:
		return ""
	var said: String = status.get("message", "")
	match int(status.get("reason", 0)):
		1: return "The host stopped answering. Open or Connect to play again."
		2, 8, 9, 10: return said # Wrong build, full, closed or denied. The message says what to do.
		3: return "The host left. Open or Connect to play again."
		4: return said if said != "" else "The match couldn't start."
		5: return "The match ended."
		6: return "Kicked: " + said if said != "" else "The host kicked you."
		7: return "Banned: " + said if said != "" else "The host banned you."
	return "Not in a match. Open one, or enter a code and Connect."


func _restart() -> void:
	var playground := get_tree().current_scene.get_node_or_null("Playground") as Playground
	if playground:
		Simulated.send_command(playground.restart)


func _process(_delta: float) -> void:
	if _purr.error != "":
		_status.text = _purr.error
		return
	var status: Dictionary = _purr.status
	var ended := why_ended(status)
	_status.text = ended if ended != "" else status_line(status)
	var lines: Array[String] = []
	for body: Player in Simulated.find_all(Player):
		lines.append("%s%s" % [Colors.name_of(body.number), " (you)" if body.is_owner else ""])
	if lines.is_empty():
		lines.append("no players yet")
	var zone := get_tree().current_scene.get_node_or_null("Zone") as Zone
	if zone:
		lines.append("zone: %d in, %d came, %d left" % [zone.inside, zone.entered, zone.exited])
	_scores.text = "\n".join(lines)
