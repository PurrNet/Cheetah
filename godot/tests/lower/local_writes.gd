class_name Scoreboard
extends SimulatedIdentity

signal points(amount: int)
var hp := 10
var rival: Scoreboard
var history: Array[int] = []
static var high := 0
var _smooth := 0
var _display: Node3D
var _peer: Scoreboard

func _ready() -> void:
	Simulated.local(points, _show)
	Simulated.verified(points, _confirmed)
	Simulated.view_call(_flash)
	Simulated.command(reset).with_sender()

func reset(_sender: int) -> void:
	hp = 10

func _process(_delta: float) -> void:
	_smooth = hp
	_display.position = position
	Simulated.send_command(reset, [])
	if hp > 0:
		var hp := 0
		hp += 1
		self.hp -= 1
	hp = 0
	position.x += 1.0
	self.global_transform.origin.y = 3.0
	history[0] = 2
	rival.hp = 0
	rival._smooth = 3
	_peer.hp += 1
	var other: Scoreboard = rival
	other.rotation.y = 0.1
	var ui: Label = null
	ui.position = Vector2.ZERO
	var options := {hp = 4}
	options.hp += 1
	print("hp += 1", options)

func _show(hp: int) -> void:
	hp += 1
	self.hp += hp

func _confirmed(_amount: int) -> void:
	Scoreboard.high = hp

func _flash(target: Scoreboard) -> void:
	target.hp -= 1
	target._smooth += 1

func _helper() -> void:
	for peer: Scoreboard in [rival]:
		peer.position = Vector3.ZERO
	Match.time_scale = 0.0

var _shown: Array[int] = []

# What a call changes where it is, a line's value too. A node's own method of that name, and a list of this machine's, are not
func _exit_tree() -> void:
	history.append(3)
	var last: int = rival.history.pop_back()
	_shown.append(last)
	rival.clear()
	var history: Array[int] = []
	history.append(4)

func clear() -> void:
	pass
