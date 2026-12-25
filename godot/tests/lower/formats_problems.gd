class_name FormatProblems
extends SimulatedIdentity

var seconds := 1.0
var hp := 3
var text := ""
var shape := "%d"
var marks: Array[int] = []


func _ready() -> void:
	Simulated.on(tick, _write)


func _write(_delta: float) -> void:
	text = "%c" % hp
	text = "%o" % hp
	text = "%*d" % [5, hp]
	text = "%.12f" % seconds
	text = "%d %d" % hp
	text = "%d" % [hp, hp]
	text = "%d" % "hp"
	text = "%v" % seconds
	text = "%8v" % Vector3.ZERO
	text = shape % hp
	text %= hp
	text = "%q" % hp
	text = "100%" % hp
	text = "%s" % marks
