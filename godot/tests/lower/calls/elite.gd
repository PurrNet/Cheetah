class_name Elite
extends Guard

# A Guard's helpers are an Elite's: called on an Elite, they read the Guard it is; `wound` it writes again

var rank := 2


func wound(n: int) -> void:
	hp -= n - rank
