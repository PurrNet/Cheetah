class_name Helpers
extends SimulatedIdentity

@onready var _label: Label = $Label
@onready var _button: Button = $Button

var gold := 0
var hp := 100.0
var _flashes := 0


func _ready() -> void:
	_button.pressed.connect(flash)
	_button.pressed.connect(func(): Simulated.send_command(buy, [half(8)]))


#@simulate
func _step(_delta: float) -> void:
	gain(half(gold))
	Simulated.view(func(): flash())
	Simulated.view(func(): shout(half(gold)))
	burn()


#@command @with_ownership
func buy(price: int) -> void:
	gold -= price


# Neither side's: both call it
func half(n: int) -> int:
	return n / 2


# The match's, called from it
func gain(n: int) -> void:
	gold += n


# The match's, though it shows something: a view's lines are this machine's
func burn() -> void:
	hp -= 1.0
	Simulated.view(func(): _label.text = str(hp))


# This machine's, called from its code and from views
func flash() -> void:
	_label.modulate = Color.RED
	_flashes += 1


func shout(n: int) -> void:
	_label.text = "%d of %d" % [n, gold]
	flash()


# Nothing calls these yet: nothing is said of either side's
func refill() -> void:
	gold = 100
	gain(5)


func refill_twice() -> void:
	refill()
	refill()


func hide_label() -> void:
	_label.hide()
	$Panel/Name.visible = false
	var tween := create_tween()
	tween.tween_property(_label, "modulate:a", 0.0, 0.3)


func hide_all() -> void:
	hide_label()
	visible = false


func label_of(at: int) -> Label:
	return get_child(at) as Label


func _process(_delta: float) -> void:
	_label.text = str(half(gold))
	if _flashes > 3:
		flash()
