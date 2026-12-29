class_name Lobby
extends SimulatedIdentity

# A player kept in an `int` field, as the pages type `player_joined`'s player:
# the field holds a player, which a view reads as the same int

var seeker := 0
var last_left: int = -1
var holder := 0
var rounds := 0
var partner: Lobby


#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	if seeker == 0:
		seeker = player
	var newest: int = player
	if newest != seeker:
		rounds += 1


#@on(Simulated.player_left)
func _on_left(player: int) -> void:
	if player == seeker:
		seeker = 0
	last_left = player


#@command @sender
func claim(sender: int) -> void:
	holder = sender
	if partner != null:
		partner.holder = sender
