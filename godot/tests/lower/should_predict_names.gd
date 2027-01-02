class_name Keeper
extends SimulatedIdentity

# What the match has is the match's by any name: a local, one of a list of its own, what a function gives. `#@should_predict`
# says it where that is changed, as the script has it

class Note:
	var who := 0
	var at := Vector2.ZERO

class Page:
	var players: Array[int] = []
	var first: Note = null

var seen: Array[int] = []
var notes: Array[Note] = []
var pages: Dictionary[int, Page] = {}


#@simulate
func _write(_delta: float) -> void:
	seen.append(owner_id)
	var note := Note.new()
	note.who = owner_id
	notes.append(note)
	pages[1] = Page.new()
	pages[1].players.append(owner_id)


#@should_predict
func one_of_a_list(player: int) -> bool:
	notes.back().who = player
	return true


#@should_predict
func the_best(player: int) -> bool:
	var best: Note = null
	for note in notes:
		if best == null or note.at.x > best.at.x:
			best = note
	best.who = player
	return true


#@should_predict
func from_a_function(player: int) -> bool:
	var ids := ids_of()
	ids.append(player)
	return true


#@should_predict
func from_a_function_at_once(player: int) -> bool:
	first_note().who = player
	return true


#@should_predict
func in_a_list_of_its_own(player: int) -> bool:
	var mine: Array[Note] = []
	for note in notes:
		mine.append(note)
	mine.reverse()
	mine[0].who = player
	return true


#@should_predict
func in_an_object_of_its_own(player: int) -> bool:
	var page := Page.new()
	page.players = seen
	page.players.append(player)
	return true


#@should_predict
func in_a_dictionary_of_its_own(player: int) -> bool:
	var rows := {1: seen}
	rows[1].append(player)
	return true


#@should_predict
func of_those_it_picked(player: int) -> bool:
	notes.filter(func(note: Note) -> bool: return note.who == player).front().at.x = 3.0
	return true


#@should_predict
func hands_it_on(player: int) -> bool:
	var ids := seen
	collect(ids, player)
	return true


#@should_predict
func hands_one_on(player: int) -> bool:
	sign_it(notes[0], player)
	return true


#@should_predict
func in_what_it_calls(player: int) -> bool:
	return added(player) > 3


# ...and these are its own
#@should_predict
func copies(player: int) -> bool:
	var ids := seen.duplicate()
	ids.append(player)
	collect(ids, player)
	var page := Page.new()
	page.players = seen.duplicate()
	page.players.append(player)
	page.first = note_of(player)
	var at := notes[0].at
	at.x = 3.0
	note_of(player).at.x = 2.0
	return seen.duplicate().pop_back() == player


func ids_of() -> Array[int]:
	return seen


func first_note() -> Note:
	return notes[0]


func note_of(player: int) -> Note:
	var note := Note.new()
	note.who = player
	return note


func added(player: int) -> int:
	var ids := ids_of()
	ids.append(player)
	return ids.size()


func collect(into: Array[int], who: int) -> void:
	into.append(who)


func sign_it(note: Note, who: int) -> void:
	note.who = who
