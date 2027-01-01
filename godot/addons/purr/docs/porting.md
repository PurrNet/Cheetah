<!-- Written by the framework's docs tool from its shared page porting.md: edit that page and write it again, not this file. -->

# Making your scripts simulated

You have a game in Godot's own way, or a script written as Godot's docs have it, and want it in the match. Most of the
script stays as it is: the same `position`, `velocity`, `move_and_slide()`, `Input` and signals. What changes is which code runs
in the match, and which only shows it on this machine.

**Make Simulated** makes most of those changes for you. It shows every change before it writes anything, and lists what it
left for you.

## Make Simulated

Ask for it in any of these places:

- **FileSystem dock**: select scripts or folders, then right-click > **Make Simulated...**
- **Script editor**: right-click a script in the list > **Make Simulated...**
- **Project > Tools > Cheetah: Make Simulated...**: the selected scripts, or the one that is open.

A window opens with what would change. **Nothing is written until you press Apply.** A script you changed in the meantime
isn't written, and a message says so. Press **Port Again** to read the scripts again.

From a terminal, in the project's folder:

```
godot --headless --script res://addons/purr/build/port.gd -- player.gd          # shows the changes, writes nothing
godot --headless --script res://addons/purr/build/port.gd -- enemies            # every script in the folder and under it
godot --headless --script res://addons/purr/build/port.gd -- --write enemies    # writes them
```

It ends with 0 when there is nothing to do, 3 when it ported everything, 4 when something is left for you, 1 when a
script couldn't be written, and 2 for a mistake in the command. `--json` gives the same as data.

This script of Godot's own:

```gdscript
class_name Runner
extends CharacterBody3D

@export var speed = 5.0
var coins = 0
var _boost = 0.0
@onready var label = $Label3D


func _physics_process(delta):
	var input = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	_boost = maxf(0.0, _boost - delta)
	velocity.x = input.x * (speed + _boost)
	velocity.z = input.y * (speed + _boost)
	move_and_slide()


func collect():
	coins += 1
	_boost = 2.0
	label.text = str(coins)
```

becomes this one:

```gdscript
class_name Runner
extends SimulatedCharacterBody3D

@export var speed := 5.0
var coins := 0
var boost := 0.0
@onready var _label = $Label3D


#@simulate
func _tick(delta: float):
	var input = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	boost = maxf(0.0, boost - delta)
	velocity.x = input.x * (speed + boost)
	velocity.z = input.y * (speed + boost)
	move_and_slide()


func collect():
	coins += 1
	boost = 2.0
	Simulated.view(func(): _label.text = str(coins))
```

### What it does

- **The class.** `extends CharacterBody3D` becomes `extends SimulatedCharacterBody3D`, and so on
  ([Which class to extend](scripts.md#which-class-to-extend)). Scripts that extend one another are changed together.
- **Ticks.** `_physics_process` becomes a function the match runs every tick, marked `#@simulate`. So does a `_process` that changes the match.
  One that only shows things stays.
- **The start.** The lines of `_ready` that set the match's fields move to a function that runs as the node comes into the
  match, marked `#@on(spawned)`. The rest of `_ready` stays on this machine.
- **Signals.** `body_entered.connect(...)` becomes `#@on(body_entered)` above its function, or `#@on(body_entered) @local`
  where the function only shows things. The same goes for the script's own signals.
- **Names.** A leading `_` means this machine's. A field or function the match uses loses it, and a node of the scene
  (`@onready var label`) gets one. A name that a text, a scene or another script uses keeps its spelling, and you're told.
- **What only shows** goes in a `Simulated.view(func(): ...)`, neighbors in one.
- **Types**, where the value or every call says which: `var hp = 3` becomes `var hp := 3`. A spawned scene gets its class.

A script on a node that shows things stays plain: a `Control`, a `Camera3D`, a `CanvasLayer`. When you choose a folder,
so does a `Node3D` or `Node2D` that holds a camera. Choose that script by name to port it anyway.

### What it leaves for you

It never guesses. What has no certain fix is listed at its line, in the build's words. A script with something left isn't
wrong, only unfinished: the **Cheetah** panel lists the same lines until they're done.

An exported field that holds a sound, a label or another thing the match can't have needs a `_` in its name. That changes
the name the scene saved it under, so rename it yourself and set it again in the Inspector.

## Where to start

1. **Decide what the match is.** Players, enemies, shots, doors, pickups, the score and the round's clock are the match's.
   The HUD, menus, cameras, sounds and particles are this machine's, and their scripts stay plain.
2. **Begin with one script**, the player's. Port it, press Play, then take the next. A project where only some scripts are
   simulated plays, and what isn't simulated yet runs on each machine alone. Physics bodies are the match's from the
   start, so a script that isn't ported yet can't move its body. The build warns of those it finds.
3. **Port together what changes one another.** A coin that adds to a player's score, and the player, are both the match's.
4. **Take out the networking you had.** The match sends itself.

## What each thing becomes

| In Godot | In the match |
|---|---|
| `_physics_process(delta)` | A function marked `#@simulate` ([Every tick](scripts.md#every-tick)) |
| `_integrate_forces(state)` | The same, with `apply_central_force()` and the rest called on the body itself. Godot never calls this one here |
| `_process(delta)` that shows things | Stays. It reads the match, and changes nothing of it |
| `_ready()` that sets the match's fields | A function marked `#@on(spawned)` ([When it is made](scripts.md#when-it-is-made-and-destroyed)) |
| `_input(event)`, `_unhandled_input(event)` | Read `Input` in a tick. For mouse look, see [Input](input.md) |
| `body_entered.connect(_hit)` | `#@on(body_entered)` above `_hit`. A signal connected in the editor's Node dock: disconnect it there |
| `$HitBox.body_entered.connect(...)` | A script that extends `SimulatedArea3D` on `HitBox`, which calls its parent's |
| `scene.instantiate()` | `scene.instantiate() as Enemy` ([Spawning](spawning.md)) |
| `$Door`, `get_node("../Door")` | The same ([A node by its path](spawning.md#a-node-by-its-path)) |
| `get_node("/root/Main/Door")`, or a path from a node that code made to one of the scene | `get_tree().current_scene.get_node("Door")` |
| `get_tree().get_nodes_in_group("enemies")` | `Simulated.find_all(Enemy)` |
| `await get_tree().create_timer(1.0).timeout` | The same, in the match's time |
| A `Timer` node | A field counted down in a tick, or the `await` above |
| A tween or an `AnimationPlayer` that shows | In a `Simulated.view(func(): ...)` |
| A tween that moves a platform or a door | Move it in a tick: `position = position.move_toward(target, speed * delta)` |
| `rotation.x += turn` on something that rolls over, `rotation_degrees.y` that counts rounds | The same. The match keeps the angles you set as Godot does, on each node whose code reads them back, which adds 28 bytes to it (8 in 2D). `rotate_object_local(Vector3.RIGHT, turn)` needs none |
| An `AnimationPlayer` the game depends on | [PurrAnimator](animator.md) |
| A `NavigationAgent3D` that leads a body | [PurrNavigationAgent3D](navigation.md#an-agent) |
| `agent.velocity_computed.connect(_go)` | `#@on(agent.velocity_computed)` above `_go`. The same for its other signals |
| A button that changes the match | A [command](commands.md) |
| `visible = false`, to turn an object off | `process_mode`, in the match ([Active](active.md)) |
| A game manager autoload | A simulated node in the main scene. Its `static var`s are one for the whole match |

### If your game used Godot's multiplayer

| In Godot | In the match |
|---|---|
| `MultiplayerSynchronizer` | Nothing. Remove it: every field of a simulated script is the match's |
| `MultiplayerSpawner` | Nothing. A node simulated code adds is on every machine. For players, a [player spawner](spawning.md) |
| `if not is_multiplayer_authority(): return` | Nothing. `Input` in simulated code is the owner's, on every machine |
| `set_multiplayer_authority(id)` | `give_ownership(player)` |
| `multiplayer.get_unique_id()` | `is_owner` in this machine's code, `owner_id` in the match |
| `@rpc` that asks the server | A [command](commands.md) |
| `@rpc` that tells everyone | Nothing. Change the field, and show it from `_process` or an [event](events.md) |
| `ENetMultiplayerPeer`, `multiplayer.peer_connected` | `Session.open()`, `Session.join(code)` and `Simulated.player_joined` ([Network](network.md)) |
| `@rpc` code you haven't moved yet | Keeps working, with a [`CheetahMultiplayerPeer`](godot-multiplayer.md) |
