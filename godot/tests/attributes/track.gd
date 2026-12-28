class_name MarkedTrack
extends SimulatedIdentity

# Test-only: purr_godot_attributes' rig. It gives each player who joins a racer, and once two are in and named rings a
# bell that a bystander hears, removes the bystander, and rings again.

@export var racer: PackedScene
@export var bystander: MarkedBystander
var players := 0
var bell := 0
var heard := 0   # rings, in the match

var _joined := []
var _back := []
var _sure := []
var _rung := []


#@on(Simulated.player_joined)
func join(player: int) -> void:
	var made := racer.instantiate() as MarkedChampion
	made.give_ownership(player)
	add_sibling(made)
	players += 1


#@simulate
func _ring(_delta: float) -> void:
	if players < 2 or bell > 80:
		return
	for r: MarkedRacer in Simulated.find_all(MarkedRacer):
		if r.called == "":   # its player isn't here to hear a ring yet
			return
	bell += 1
	if bell == 10:
		MarkedEvents.rang.emit(1)
	elif bell == 50:
		bystander.queue_free()
	elif bell == 80:
		MarkedEvents.rang.emit(2)


#@on(MarkedEvents.rang)
func _count(_times: int) -> void:
	heard += 1


#@on(Simulated.player_joined) @local
func _show_join(player: int) -> void:
	_joined.append(player)


#@on(Simulated.player_joined) @local
func _show_back(player: int, rejoined: bool) -> void:
	_back.append([player, rejoined])


#@on(Simulated.player_joined) @local @verified
func _show_sure(player: int) -> void:
	_sure.append(player)


#@on(MarkedEvents.rang) @local @verified
func _show_ring(times: int) -> void:
	_rung.append(times)
