extends CanvasLayer

@export var game: Round
@onready var line: Label = $Box/Line
@onready var scores: Label = $Box/Scores
@onready var ready_button: Button = $Box/Ready
@onready var code: LineEdit = $Box/Code


func _ready() -> void:
	ready_button.pressed.connect(_press_ready)
	$Box/Host.pressed.connect(func() -> void: Session.open())
	$Box/Join.pressed.connect(func() -> void: Session.join(code.text.strip_edges()))


func _press_ready() -> void:
	for p in Simulated.find_all(Shover):
		if p.is_owner:
			Simulated.send_command(p.get_ready, [])


func _process(_delta: float) -> void:
	var text := ""
	for p in Simulated.find_all(Shover):
		text += "Player %d: %d%s\n" % [p.owner_id, p.coins, " ready" if p.ready_to_play else ""]
	scores.text = text
	ready_button.visible = game.state != Round.State.PLAYING
	match game.state:
		Round.State.PLAYING:
			line.text = str(game.seconds_left)
		Round.State.OVER:
			line.text = "Player %d won with %d" % [game.winner.owner_id if game.winner else 0, game.winners_coins]
		_:
			line.text = "Press Ready"
