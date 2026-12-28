extends CanvasLayer

@export var player: Player


func _process(_delta):
	$Coins.text = str(player.coins)
