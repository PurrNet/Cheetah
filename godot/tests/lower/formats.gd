class_name Scoreboard
extends SimulatedIdentity

# GDScript's `%` formats, written as the match writes text

enum Rank { LOW, HIGH }

var seconds := 67.25
var laps := 3
var points := 12
var name := "Ada"
var ready := true
var rank := Rank.HIGH
var at := Vector3(1.0, 2.5, 3.0)
var cell := Vector2i(4, -2)
var time := ""
var board := ""
var line := ""
var hex := ""
var padded := ""


func _ready() -> void:
	Simulated.on(tick, _write)


func _write(delta: float) -> void:
	seconds += delta
	time = "%.2f s" % seconds
	board = "%d / %d" % [laps, points * 1000]
	line = "%s is %s, rank %d, {%f} 100%%" % [name, ready, rank, seconds]
	line = "%s" % name
	line = "%s" % seconds
	line = "%.0f" % (seconds / 60.0)
	line = "%d" % seconds
	line = "at %v, %.1v, cell %v" % [at, at, cell]
	hex = "#%02x%02X%x" % [laps, points, -255]
	padded = "%05d|%5d|%-5d|%+d|%+05d" % [-12, laps, laps, points, points]
	padded = "%8.3f|%-8.3f|%08.3f" % [seconds, seconds, -seconds]
	padded = "[%5s][%-5s][%05s]" % [name, name, name]
	padded = "no places"
