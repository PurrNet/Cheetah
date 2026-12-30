<!-- Written by the framework's docs tool from its shared page getting-started.md: edit that page and write it again, not this file. -->

# Your first game

A cube for each player, moved with the arrow keys, played by two people. It takes two scripts and about ten minutes.
Every page is listed in [index.md](index.md).

You need Godot 4.5 or newer. This guide uses GDScript. For .NET, open
[C# setup](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/csharp/docs/getting-started.md)
and [C# tests](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/csharp/docs/testing.md).

## 1. Install

1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot, open the **AssetLib** tab at the top, press **Import...** and pick the zip. Tick **Ignore Asset Root**,
   then press **Install**. You now have `res://addons/purr/plugin.cfg`, and `res://addons/purrnet`, which signs in to
   purrnet.dev and [links your project](link-project.md).
3. Open **Project > Project Settings > Plugins** and tick **PurrNet Cheetah**.

By hand instead: copy the zip's `addons/purr` and `addons/purrnet` folders into your project's `addons` folder, so that
`res://addons/purr/plugin.cfg` exists. Check there is one copy: `addons/purr/purr/` or `addons/addons/purr/` makes Godot
load the addon twice. Without the editor (a CI runner), see [Testing your game](testing.md).

The first build downloads `purr`, the program that builds your game, at the version that fits (about 70 MB).
The **Cheetah** panel at the bottom of the editor shows how far it is, and you can go on meanwhile.

## 2. Write a simulated script

A player who moves with the arrow keys.

Save it as `mover.gd`:

```gdscript
class_name Mover
extends SimulatedIdentity

@export var speed := 5.0


# Once a tick, on every machine, with the input of the player who owns this node
#@simulate
func _move(delta: float) -> void:
	var input := Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	advance(input, delta)


# A helper that simulated code calls. Its name has no `_` in front
func advance(direction: Vector2, delta: float) -> void:
	position += Vector3(direction.x, 0.0, direction.y) * speed * delta
```

A script that extends `SimulatedIdentity` (or one of the simulated bodies) is part of the match. The server is in charge of it, your own moves show at once, and every
machine ends up with the same result.

The match runs the function under `#@simulate` every tick. To Godot that line is a comment, and Cheetah reads it: it is one
of the [attributes](scripts.md#attributes) that say what a function or a field is for.

The match reads Input Map actions as Godot's `Input` has them on the player's machine. For a scripted press in GDScript,
call `Input.action_press("ui_right")`, and `Input.action_release("ui_right")` after the match has advanced. For a key
that `Input.is_key_pressed` reads, send an `InputEventKey` with `physical_keycode` and `pressed = true` through
`Input.parse_input_event()`.

Something has to make a player for each person who joins.

Save it as `spawner.gd`:

```gdscript
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


#@on(Simulated.player_joined)
func _join(player: int) -> void:
	for mover: Mover in Simulated.find_all(Mover):
		if mover.owner_id == player:
			return   # They came back, and still have theirs

	var body := player_scene.instantiate() as Mover
	body.position = Vector3(joined * 2.0, 0.0, 0.0)
	body.give_ownership(player)   # Their input moves it
	add_sibling(body)
	joined += 1
```

Fields are the match's state. They are the same on every machine, rolled back with the match and checked each tick.

To spawn players with no code, add a **PurrPlayerSpawner3D** node in place of this class. It has a player scene, spawn
points, and what happens when a player leaves.

## 3. Make the scenes

1. **The player**: a new scene with a `Node3D` root named `Player`. Add a `MeshInstance3D` child and give it a
   **New BoxMesh**. Attach the mover script to the root. Save it as `player.tscn`.
2. **The level**: a new scene with a `Node3D` root named `Main`. Add a `Camera3D` at (0, 8, 8), turned -45 degrees
   around X, and a `DirectionalLight3D`.
3. Add a `Node3D` child named `Spawner` and attach the spawner script. Drag `player.tscn` onto its **Player Scene**.
4. Save it as `main.tscn` and make it the main scene: right-click it in the FileSystem dock > **Set as Main Scene**.

## 4. Press Play

Press **F5**. Your cube is in the middle and the arrow keys move it.

The project's [start flags](network.md#what-starts-a-match) started this match, in the test room of this computer: another
copy of the game you run here joins it. That takes about a second. For a match with no network, set **Project Settings >
Cheetah > Hosting Mode** to **Single Player**.

If `purr` is still downloading, Play waits and starts by itself. If a script has a mistake, the game doesn't start: the
Cheetah panel lists it, and a double-click opens the line.

## 5. Play with someone

Add a `CanvasLayer` named `Menu` to `main.tscn`, with this script. Create the controls when the menu enters
the tree. The build instantiates the scene to read it without running the ready callback, so controls created
in field initializers can be left without a parent.

Save it as `menu.gd`:

```gdscript
extends CanvasLayer

var _line: Label
var _code: LineEdit


func _ready() -> void:
	_line = Label.new()
	_line.custom_minimum_size.x = 400
	_line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_code = LineEdit.new()
	var box := VBoxContainer.new()
	add_child(box)
	box.add_child(_line)
	_code.placeholder_text = "Room code"
	box.add_child(_code)
	_button(box, "Host", func() -> void: Session.open())
	_button(box, "Join", func() -> void: Session.join(_code.text.strip_edges()))
	if OS.has_feature("web"):
		_button(box, "Copy Invite", _copy_invite)
	Session.room_changed.connect(func(room: String) -> void:
		if room != "":
			_line.text = "Room: " + room)
	Session.disconnected.connect(func(_reason: Session.Reason, message: String) -> void: _line.text = message)


func _button(box: Control, text: String, pressed: Callable) -> void:
	var button := Button.new()
	button.text = text
	button.focus_mode = Control.FOCUS_NONE   # The arrow keys stay the cube's
	button.pressed.connect(pressed)
	box.add_child(button)


func _copy_invite() -> void:
	if Session.room != "":
		var page: String = JavaScriptBridge.eval("location.origin + location.pathname")
		DisplayServer.clipboard_set(page + "?join=" + Session.room)
```

It isn't simulated code, so it isn't part of the match: it runs on this machine alone. To know how a join went, you can also
await it: [Know how a join went](network.md#know-how-a-join-went).

1. Open **Debug > Customize Run Instances...**, tick **Enable Multiple Instances** and set it to 2.
2. Press Play. Two windows open, and both show two cubes: the [start flags](network.md#what-starts-a-match) put them in one
   match, with no code.

To try the menu as your players use it, clear the flags: in **Project Settings > Cheetah > Testing**, untick everything in
**Start Server Flags** and **Start Client Flags**. Press Play again. Neither window is in a match, so there are no cubes.

1. In one, press **Host**. After a moment it shows a room code, and its cube.
2. In the other, type the code and press **Join**. Both windows now show two cubes.

The same works between two computers anywhere: the room is on PurrNet's relay, so nobody opens a port. Both machines
need the same build of the game. A Join from another is refused with a sentence that says so.

**To play with friends now, share a link.** Publish a web build with one command, no account needed:
[A link anyone can play](share-link.md). Adding `?join=` and a room's code to the link puts whoever opens it in that room.

The menu's **Copy Invite**, which only a web build shows, copies that link.

**Before you export the game**, clear the start flags as above, so the menu decides, and
[link a free PurrNet project](link-project.md) at the top of the **Cheetah** panel, at the bottom of the editor. Rooms
without one work only while you play from the editor. [Where a match is played](network.md) has the local network and dedicated servers.

## Before you write more

- **Simulated code changes only the match.** What only this machine shows (an animation, a sound, particles, UI) goes
  in a `_process`, which runs every frame, or once from inside a simulated method
  ([What only this machine shows](views.md)).
- **A field whose name starts with `_` is this machine's own.** It isn't sent, rolled back or checked. Every other field is the
  match's ([Simulated scripts](scripts.md)).
- **Plain scripts read the match and change nothing of it.** A HUD reads a simulated object's public fields as this
  frame shows them; to change something it sends a command ([Commands](commands.md)).
- **Set everything on a new node before `add_child`.** Its position, its fields and its owner
  ([Spawning](spawning.md)).
- **Errors say what to write.** A line simulated code can't run is refused with the fix, at its line.

## Next steps

- [Making your scripts simulated](porting.md): bring a game you already have.
- [Simulated scripts](scripts.md): what a simulated script may hold and do.
- [Physics](physics.md) and [2D physics](physics2d.md): bodies that fall and collide.
- [A whole small game](shooter.md): players, shots, hits, a score, a HUD and effects.
