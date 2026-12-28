class_name Coin
extends Pickup

@export var worth := 3


func _take(player: Player):
	player.collect(worth)
	super(player)
