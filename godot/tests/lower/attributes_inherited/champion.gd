class_name Champion
extends Racer

# With no mark, marked again as the racer's, and with an order of its own


func _turn(_delta: float) -> void:
	turns += 2


#@simulate
func _shoot(_delta: float) -> void:
	steps = turns * 2


#@simulate @before(_turn)
func _aim(_delta: float) -> void:
	steps += 2


#@on(hit)
func _hurt(amount: int) -> void:
	turns -= amount * 2
