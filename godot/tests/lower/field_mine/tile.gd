class_name Tile
extends SimulatedIdentity

# A field of the script's own named `mine`, read of itself and of other nodes

@export var other: Tile
var mine := 7


#@simulate
func _t(_delta: float) -> void:
	var a := mine
	var b := other.mine
	for one: Tile in Simulated.find_all(Tile):
		b += one.mine
	mine = a + b
