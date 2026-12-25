<!-- Written by the framework's docs tool from its shared page coroutines.md: edit that page and write it again, not this file. -->

# Waiting in the match's time

Simulated code can wait: a mine that arms itself after a moment, a reload, a door that closes three seconds after it
opened. A wait runs in the match's time, the same on every machine. It is rolled back and replayed with the match,
and what the code changes after it is checked every tick like the rest. A wait in seconds counts whole ticks, at least one,
so a loop with a wait of 0 seconds in it goes round once a tick. It holds while the match is paused and slows with it
([The match clock](time-scale.md)).

```gdscript
class_name TimedMine
extends SimulatedIdentity

var armed := false


func _ready() -> void:
	Simulated.on(spawned, _on_spawned)


func _on_spawned() -> void:
	arm_and_detonate()


func arm_and_detonate() -> void:
	await get_tree().create_timer(0.4).timeout
	armed = true
	await get_tree().create_timer(0.4).timeout
	queue_free()
```

A simulated function waits with Godot's own `await`:

- `await get_tree().create_timer(seconds).timeout` waits in the match's time;
- `await get_tree().create_timer(seconds, true, false, true).timeout` ignores the time scale, as in Godot, and goes on
  through a pause;
- `await get_tree().physics_frame` waits for the next physics step, a tick away at full speed;
- `await` on a function that waits, this script's or another simulated node's (`await door.close()`), runs it and goes on
  when it ends. Where a script under writes the function again, the node's own runs.

A function that waits, called without `await`, runs on by itself while the caller goes on, as `arm_and_detonate()`
does above. Any other `await` is refused (PGD0062).

## Who runs code that waits

Every player's machine runs it, with the rest of the match. A player who joins in the middle goes on from where it is:
a countdown they walk into ends for them on the same tick as for everyone.

If you [hide something](visibility.md), code that waits follows the rule of
[commands](commands.md#who-runs-a-command): it runs on each machine whose player can see its object and the parts of
it that the code uses. A player who sees the object only later goes on with it from then.

A value kept in a local variable over a wait goes only to players who may have it. Where it was read from something a
player can't see, their machine doesn't run the rest, and receives what that changes on the objects they can see. To
keep something of another object over a wait, keep the object and read its field after the wait.
