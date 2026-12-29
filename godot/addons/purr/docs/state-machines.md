<!-- Written by the framework's docs tool from its shared page state-machines.md: edit that page and write it again, not this file. -->

# State machines

A state machine runs different code depending on what an object is doing: a zombie wanders, then chases. It needs
nothing special here. Write it as you would in a single-player game: the state is an ordinary field, so it is rolled
back and replayed with the match, and a sound or an effect goes in a method that [shows something](views.md).

## An enum

```gdscript
class_name Zombie
extends SimulatedIdentity

enum Mood { WANDER, CHASE }

var mood: Mood = Mood.WANDER
var sees_player := false
var speed := 0.0


#@simulate
func _think(_delta: float) -> void:
	match mood:
		Mood.WANDER:
			if sees_player:
				change_mood(Mood.CHASE)
		Mood.CHASE:
			speed += 0.1
			if not sees_player:
				change_mood(Mood.WANDER)


func change_mood(next: Mood) -> void:
	if mood == Mood.CHASE: # leaving
		speed = 0.0
	mood = next
	if mood == Mood.CHASE: # entering
		speed = 6.0
		_play_growl()


#@view_call
func _play_growl() -> void:
	(get_node("Growl") as AudioStreamPlayer3D).play()
```

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine: the handler is told the state it was in and the one it's
in now, once for each change, though the tick is replayed
([reacting when a field changes](views.md#reacting-when-a-field-changes)).
