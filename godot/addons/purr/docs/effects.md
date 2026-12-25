<!-- Written by the framework's docs tool from its shared page effects.md: edit that page and write it again, not this file. -->

# Effects

An explosion, a muzzle flash, a hit's sparks: each is something only this machine shows, so you make it in a View
where its cause is (see [What only this machine shows](views.md)). Each machine makes it once, after the tick has run
there, where the match has your object. The match doesn't keep it: it is no entity, and it isn't rolled back, sent
or checked.

```gdscript
class_name Cannon
extends SimulatedIdentity

@export var _muzzle_flash: PackedScene   # particles and a sound: this machine's, so its name starts with _
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _fire)


func _fire(_delta: float) -> void:
	ticks += 1
	if ticks % 30 != 0:
		return
	var at := global_position
	Simulated.view(func():
		var fx := _muzzle_flash.instantiate() as Node3D
		get_tree().current_scene.add_child(fx)
		fx.global_position = at
	)
```

What a View reads of the match is as it is at the View's line: the object's place is where the match has it, and a
loop's counter is that pass's. A View inside a loop runs once each time the loop passes it.

The scene is kept in a field whose name starts with `_`, as it is this machine's. The effect is made under the
current scene, so it stays where it was made and plays out on its own.

## Good to know

- This machine's own scripts (a HUD, a camera, a plain script) make what they like, as always: they aren't part of the
  match.
