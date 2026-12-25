class_name Counter
extends SimulatedIdentity

# How many nodes of a class the match has, and the query kept in a local

var left := 0
var worth := 0
var none := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	left = Simulated.find_all(Coin).size()
	var coins := Simulated.find_all(Coin)
	none = coins.is_empty()
	if not Simulated.find_all(Coin).is_empty() and coins.size() > 2:
		worth = 0
	for coin: Coin in coins:
		worth += coin.value
	var all: Array[Coin] = Simulated.find_all(Coin)
	worth += all.size()
