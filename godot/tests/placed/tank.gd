## A simulated script that is a .purr component and more
class_name PlacedTank extends DuelPlayer

@export var fuel := 10
var taken := 0     # its last blow
var _blow := []    # ...and the knight's, which this machine heard


#@simulate
func _tick(_delta: float) -> void:
	fuel -= 1
	stats.armor += 0.5


#@on(hit)
func _on_hit(damage: int, _by: Node, _worn: Duel.Stats) -> void:
	taken = damage if damage > 0 else taken


#@on(hit) @local
func _on_blow(damage: int, by: Node, worn: Duel.Stats) -> void:
	if damage < 0:
		_blow = [damage, by, worn]
