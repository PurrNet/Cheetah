class_name LocalCommandsProbe
extends SimulatedIdentity

var score := 0

func _ready() -> void:
	Simulated.command(owned).with_ownership().dev().local()
	Simulated.command(bad_arg).dev().local()
	Simulated.command(set_score).dev().local()
	Simulated.command(no_dev).local()
	Simulated.command(hushed).secret().dev().local()

func owned() -> void:
	pass

func bad_arg(_target: Node) -> void:
	pass

func set_score(value: int) -> void:
	score = value

func no_dev() -> void:
	pass

func hushed() -> void:
	pass
