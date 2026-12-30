class_name Chest
extends SimulatedIdentity

# What only this machine uses, its name starting with _: scenes and scripts to show, a UI class and a signal

const _SPARKS := preload("res://sparks.tscn")
const _ICON: Texture2D = preload("res://icon.svg")
const _Bar := preload("res://bar.gd")
const _MIXED := [1, "two"]
const _SPEED := 5.0

signal _lid_moved
signal _picked(item: Control)
signal _opened(by: int)

var opened := 0.0


class _Popup extends Label:
	@onready var _box := $Box

	func _ready() -> void:
		text = "Open!"

	func _process(_delta: float) -> void:
		if _box != null:
			_box.hide()


class _Row:
	extends HBoxContainer

	signal chosen


#@simulate
func _t(delta: float) -> void:
	opened += _SPEED * delta
	if opened > 10.0:
		_opened.emit(1)


func _process(_delta: float) -> void:
	_lid_moved.emit()
	add_child(_Popup.new())


# A view shows what only this machine has
#@simulate
func _shown(_delta: float) -> void:
	Simulated.view(func(): add_child(_SPARKS.instantiate()))
	Simulated.view(func(): add_child(Chest._SPARKS.instantiate()))
	Simulated.view(func(): add_child(self._SPARKS.instantiate()))
	Simulated.view(func():
		var spark := _SPARKS.instantiate()
		var bar: _Bar = _Bar.new() if opened > _SPEED else null
		spark.add_child(bar)
		add_child(spark))
