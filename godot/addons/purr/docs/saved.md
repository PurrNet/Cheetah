<!-- Written by the framework's docs tool from its shared page saved.md: edit that page and write it again, not this file. -->

# What this machine saved

What a machine saved (a best score, a volume, the last name typed) is that machine's: each player's machine has its
own, and the match is the same on every machine, so the match can't read it. Keep such a value in a field whose name starts with `_`,
which is this machine's: the match doesn't keep it, send it or check it. Read and write it in this machine's code,
which reads the match's values too.

```gdscript
class_name GameManager
extends SimulatedIdentity

const SAVED := "user://saved.cfg"

var score := 0
var _high_score := 0                                    # starts with _: this machine's


func _ready() -> void:
	var saved := ConfigFile.new()                       # this machine's code
	if saved.load(SAVED) == OK:
		_high_score = saved.get_value("best", "high_score", 0)


#@simulate
func _play(_delta: float) -> void:
	score += 1


func _process(_delta: float) -> void:                   # this machine's, every frame
	if score > _high_score:
		_high_score = score
		var saved := ConfigFile.new()
		saved.set_value("best", "high_score", _high_score)
		saved.save(SAVED)
```

- This machine's code reads the match's values (the score) and writes this machine's fields. A line that only shows,
  such as a label reading "Best: " and the best score, may read the field too.
- The match's own code never reads or writes it: comparing the score with the best score there would make each machine
  decide differently, and is refused at that line with where to write it. Put that test in this machine's code, as
  above; or, to compare as the match sends an event, in a function with `#@on(<signal>) @local` above it, which hears it on this machine and carries
  what it needs on the event.
- Where every machine should have the value (a choice the player saved that changes the game), send it as a command
  from this machine's code: the server takes it into the match, and every machine has it from then on
  ([Commands](commands.md)).

A [checkpoint](testing.md) restores the match. Godot can replace the nodes that display it.
The scene root itself can be a `SimulatedIdentity` or `SimulatedIdentity2D`. Repeated loads restore
the saved hierarchy, including nested children spawned before the save. A plain parent is optional.
After a successful load, discard cached node references, wait until the runner has shown the restored
world, then look up each node again by a stable game ID. Reconnect any signals you wired by hand.
For example, an undo button can keep a gear's grid cell and find the gear at that cell after restore.
Keep the button on a plain UI node that survives the load.

After an update with other scenes, each saved object is still shown by the scene it was saved with, also where you moved or
renamed the file. One whose scene is gone stays in the match and isn't shown, and the output names it. A node of the main
scene is known by its path, so one you rename or move in the tree is another node.

A `ConfigFile` in `user://` holds what this machine saved. A field whose name starts with `_` is this machine's.
`_ready`, `_process` and a function with `@local` above it run on this machine, and the match never reads them. Simulated code that names a `_` field is refused (`PGD0074`):
move the line to `_process`, or drop the `_`.

## Who comes back to a saved match

A loaded [checkpoint](testing.md#save-and-restore-the-match) starts a session with the player who saved it, and nobody
hears `PlayerLeft` for the others. As each one joins it, the match hears them join with `rejoined`, the second parameter of a `player_joined` handler, true, since their
player number was in the saved match ([A player who comes back](events.md#a-player-who-comes-back)).

**Only the player who saved it is known to be the same person.** The others get their numbers in the order they join, so a
friend may come back as the player somebody else was, with what that player had. Where that matters, keep what a
person owns by their [account](who-joins.md#when-a-player-number-is-reused), in storage you trust.
