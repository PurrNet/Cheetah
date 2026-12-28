class_name Racer
extends SimulatedIdentity

# What a script under it writes again runs where its own would: in the order `@after` says, whichever of the two an entity
# has, and once, marked again or not

signal hit(amount: int)

var steps := 0
var turns := 0


#@simulate @after(_turn)
func _shoot(_delta: float) -> void:
	steps = turns


#@simulate
func _turn(_delta: float) -> void:
	turns += 1


#@simulate @after(_shoot)
func _aim(_delta: float) -> void:
	steps += 1


#@on(hit) @after(_hurt)
func _limp(_amount: int) -> void:
	steps -= 1


#@on(hit)
func _hurt(amount: int) -> void:
	turns -= amount
