class_name Pickup extends Area3D

signal picked(by)
@export var spin := 2.0
var taken := false

func _ready():
	body_entered.connect(_on_body_entered)

func _process(delta):
	rotate_y(delta * spin)
	$Glow.light_energy = 1.0 + sin(Time.get_ticks_msec() * 0.01)

func _on_body_entered(body):
	if taken:
		return
	taken = true
	picked.emit(body)
	_give(body)
	$Sound.play()
	hide()

func _give(body):
	body.score += 1
