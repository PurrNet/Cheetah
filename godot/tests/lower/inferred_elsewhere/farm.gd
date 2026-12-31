class_name Farm
extends SimulatedIdentity

# Fields whose types are inferred from what a script read after this one declares

class Weather:
	var during := Modules.Season.SUMMER
	var lasts := Modules.DAY

var season := Modules.Season.SPRING
var length := Modules.DAY * 2
var plot := Modules.Plot.new(3)
var weather := Weather.new()
static var worst := Modules.Season.WINTER


#@simulate
func _turn(_delta: float) -> void:
	length -= 1
	if length == 0 and season != worst:
		length = Modules.DAY
		season = ((season + 1) % Modules.Season.size()) as Modules.Season
		plot.age += 1
		weather.during = season
		weather.lasts -= length
