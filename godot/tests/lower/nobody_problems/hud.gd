extends Node

# A script that's no node of the match reads it as this machine's code does

@export var rules: NobodyRules


func _process(_delta: float) -> void:
	if rules.holder == -1 or NobodyRules.last != -1 or rules.seeker == 0:
		print("nobody")
	if rules.holder == 0 and rules.seeker == -1:
		print("as each has it")
	var other := get_node("Rules") as NobodyRules
	if (get_node("Rules") as NobodyRules).holder == -1 or other.seats[1] == 0:
		print("nobody")


# Nothing says what these nodes are: the names are a simulated class's alone
func _untyped(node: Node, any, seats) -> void:
	if $Rules.holder == -1 or $Level/Rules.seeker == 0:
		print("nobody")
	if get_node("Rules").seeker != 0 or any.rules[0].holder == -1 or node.owner_id == -1:
		print("nobody")
	if %Rules.seats[0] == 0:
		print("nobody")
	if $Rules.holder == 0 or $Rules.seeker == -1 or any.seeker > 0 or node.other == -1 or seats[0] == 0:
		print("as each has it")
