<!-- Written by the framework's docs tool from its shared page state-machines.md: edit that page and write it again, not this file. -->

# State machines

A state machine runs different code depending on what an object is doing: a guard patrols, chases, attacks. The state
is an ordinary field of an enum type: set it to change state, and read it anywhere, in a view too. A table, declared
once as a static field of the class, names each state's methods: what runs as the state is entered, every tick while
it is in it, and as it is left. The state and which state was entered last are part of the match: rolled back and
replayed with it, and checked every tick.

```gdscript
class_name Guard
extends SimulatedIdentity

enum Mode { PATROL, CHASE, ATTACK }

var mode: Mode = Mode.PATROL
var sees_player := false
var speed := 0.0

static var machine: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.PATROL, null, func(g): g.patrol())
	.state(Mode.CHASE, func(g): g.start_chase(), func(g): g.chase(), func(g): g.stop_chase())
	.state(Mode.ATTACK, null, func(g): g.attack()))


func _ready() -> void:
	Simulated.on(tick, _think)
	Simulated.changed_local("mode", _show_mode)


func _think(_delta: float) -> void:
	machine.run(self)


func patrol() -> void:
	if sees_player:
		mode = Mode.CHASE


func start_chase() -> void:
	speed = 6.0


func chase() -> void:
	speed += 0.1
	if machine.ticks_in(self) >= 60:
		mode = Mode.ATTACK


func stop_chase() -> void:
	speed = 0.0


func attack() -> void:
	if not sees_player:
		mode = Mode.PATROL


func _show_mode(_was: Mode, now: Mode) -> void:
	if now == Mode.CHASE:
		(get_node("Alarm") as AudioStreamPlayer3D).play()
```

## When a state changes

A state set is entered at the machine's next run, not at once: there the old state's exit runs, then the new state's
enter, then its tick, all in that run. A state set inside an enter or a tick is entered at the run after, so one tick
never goes round in a loop. The first run enters the state the field holds. Setting the state the object is already
in does nothing; to enter it again (run its exit and enter once more), restart it:

```gdscript
machine.restart(self)
```

The machine also says how many ticks the object has been in its state: 0 in the tick it was entered.

| Call | What it does |
|---|---|
| `StateMachine.of(func(g): return g.field)` | The machine of the script's enum field that holds the state |
| `.state(value, enter, simulate, exit)` | A state's functions, each `func(g): g.function()`, a function of the script with no parameters, or `null` |
| `machine.run(self)` | Enters a state set since the last run, then runs the state's `simulate` |
| `machine.restart(self)` | Enters the state again at the next run, though it hasn't changed |
| `machine.ticks_in(self)` | Ticks since the state was entered |

Declare the machine as a `static var` of the script, in one expression (in parentheses to go over several lines). The
field that holds the state is typed with one of the script's enums. A script may have several machines, each over its
own field. To change another node's state, set its field. The machine, its field and its states' functions belong to
one script, a script under it doesn't write a state's function again, and a state's function isn't a signal's handler.

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine, as the guard's alarm does: the handler is told the state
it was in and the one it's in now, once for each change, though the tick is replayed. Make it verified to hear only
the changes the server has confirmed ([reacting when a field changes](views.md#reacting-when-a-field-changes)).
Running and restarting the machine, and the ticks in a state, are the match's: a view that wants the ticks reads a
field the simulation copies them to.
