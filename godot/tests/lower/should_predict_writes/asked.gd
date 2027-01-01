class_name Asked
extends SimulatedIdentity

# What one may not do: change the match, show something, or ask for what isn't the match's. Each says so at its own line, and
# one that calls a function of the game's that does, where it calls it

signal heard(n: int)

@export var bag: Bag
var target := 0
var items: Array[int] = []
var healed := 0
var other: Asked
static var total := 0
var _shown := 0


#@should_predict
func sets_field(player: int) -> bool:
	target = player
	return true


#@should_predict
func sets_another(player: int) -> bool:
	if other != null:
		other.target = player
	return true


#@should_predict
func sets_component(player: int) -> bool:
	bag.owner_was = player
	return true


#@should_predict
func sets_static(_player: int) -> bool:
	total += 1
	return true


#@should_predict
func moves(_player: int) -> bool:
	position.x = 3.0
	return true


#@should_predict
func adds(_player: int) -> bool:
	items.append(3)
	return true


#@should_predict
func adds_by_a_name(_player: int) -> bool:
	var mine := items
	mine.append(3)
	return true


#@should_predict
func sets_by_a_name(_player: int) -> bool:
	var mine := items if target == 1 else other.items
	mine[0] = 3
	return true


#@should_predict
func takes(_player: int) -> bool:
	return items.pop_back() == 3


#@should_predict
func rolls(_player: int) -> bool:
	return randf() > 0.5


#@should_predict
func logs_what_it_takes(_player: int) -> bool:
	print("asked ", items.pop_back())
	return true


#@should_predict
func emits(_player: int) -> bool:
	heard.emit(3)
	return true


#@should_predict
func removes(_player: int) -> bool:
	queue_free()
	return true


#@should_predict
func makes(_player: int) -> bool:
	add_child(preload("res://asked.tscn").instantiate() as Asked)
	return true


#@should_predict
func gives(player: int) -> bool:
	give_ownership(player)
	return true


#@should_predict
func loads(_player: int) -> bool:
	get_tree().reload_current_scene()
	return true


#@should_predict
func finishes(_player: int) -> bool:
	Match.finish()
	return true


#@should_predict
func shows(_player: int) -> bool:
	Simulated.view(func(): _flash())
	return true


#@should_predict
func calls_one_that_sets(_player: int) -> bool:
	heal(2)
	return true


#@should_predict
func calls_one_that_calls(_player: int) -> bool:
	return deeper()


#@should_predict
func calls_another_file(_player: int) -> bool:
	return bag.take() > 1


#@should_predict
func asks_a_key(_player: int) -> bool:
	return Input.is_action_pressed("fire")


#@should_predict
func asks_the_mouse(_player: int) -> bool:
	return get_viewport().get_mouse_position().x > 3.0


#@should_predict
func reads_this_machines(_player: int) -> bool:
	return _shown == 3


#@should_predict
func shows_on_a_label(_player: int) -> bool:
	$Label.text = "hi"
	return true


# Its own variables are its own
#@should_predict
func counts(player: int) -> bool:
	var found := 0
	var at := position
	at.x = 3.0
	for one in items:
		found += one
	return found > 3 and at.x > 1.0 and player != 0


func deeper() -> bool:
	heal(3)
	return true


func heal(by: int) -> void:
	healed += by


func _flash() -> void:
	pass
