<!-- Written by the framework's docs tool from its shared page scenes.md: edit that page and write it again, not this file. -->

# Which scenes a match plays

A scene with simulated objects in it is one of the match's scenes: every machine has the same ones loaded, and their
simulated objects are the match's, placed as the scene places them, with the values you gave them in the Inspector.

- **The match plays the project's main scene** (right-click a scene in the FileSystem dock > **Set as Main Scene**), once
  [something starts it](network.md#what-starts-a-match). If it is a plain menu, the match plays the level you select below.
  Its simulated nodes, physics bodies and joints are the match's, and so are its plain `StaticBody3D`, `StaticBody2D`
  and `TileMapLayer` nodes: walls and floors need no script. Simulated code can change a layer's tiles
  ([Tilemaps](tilemaps.md)).
- **Play Scene** can run a gameplay level directly when the project starts in a plain menu. It uses the project’s start flags.
- **A scene simulated code changes to** (`change_scene_to_file`, `change_scene_to_packed`, `reload_current_scene`;
  in C# `ChangeSceneToFile`, `ChangeSceneToPacked`, `ReloadCurrentScene`) is the match's: changed on every machine at
  one tick ([Restarting, the next level, and scenes beside each other](scene-loads.md)).
- **A scene your simulated code instantiates** (a `PackedScene` set in the Inspector, preloaded, or loaded by its path) is read too: its
  root's values are the scene's, and its nodes come with it when it spawns (see [Spawning](spawning.md)).

- A `SimulatedComponent` child of a simulated node adds its fields to that node's entity, in the main scene and in a
  scene code instantiates.

## A menu before the match

**A standalone menu.** Set a plain menu with no simulated nodes as the main scene. Use a plain root
for each gameplay level and put the simulated nodes under it. The build finds these levels in the project.
The menu ignores the testing start flags. Pass the level path to the session call, so the menu stays
visible until you enter the match. A guest follows the host's level. Without a path, a menu starts the first
gameplay level in the build. Standalone dedicated servers start that first level.

```gdscript
extends Control


func play() -> void:
	Session.start("res://arena.tscn")


func host() -> void:
	var result := await Session.open_async(0, "", "res://arena.tscn")
	if not result.ok:
		print(result.message)


func join_room(code: String) -> void:
	var result := await Session.join_async(code, "res://arena.tscn")
	if not result.ok:
		print(result.message)
```

To return to the menu, leave the match and load the menu with Godot's scene tree.

**A menu over the level.** The level is the main scene, and the menu is a `CanvasLayer` in it with a plain script. Clear the
[start flags](network.md#what-starts-a-match), so no match runs under the menu until it starts one. A join can still fail
after the call, and leaves this machine in no match: show the menu again
([why it failed](who-joins.md#show-why-a-join-failed)).

```gdscript
extends CanvasLayer


func _ready() -> void:
	Session.disconnected.connect(_on_disconnected)


func play() -> void:
	if Session.start():          # a match of this machine's own
		hide()


func host() -> void:
	if Session.open():           # others can join with Session.room's code
		hide()


func join(code: String) -> void:
	if Session.join(code):       # the host's match
		hide()


func _on_disconnected(_reason: Session.Reason, _message: String) -> void:
	show()                       # left, kicked or not let in: this machine is in no match now
```

**A lobby everyone leaves together.** The lobby is the main scene, and a simulated node in it has a command that changes
to the level. The level then opens for every player at one tick, and its spawner gives each a body:

```gdscript
class_name Lobby
extends SimulatedIdentity


#@command @sender
func play(_sender: int) -> void:
	get_tree().change_scene_to_file("res://arena.tscn")
```

A plain button in the lobby sends it: `Simulated.send_command(lobby.play, [])`.

## Starting over

A restart loads the level again, as the engine does: every object of the scene is made again where the scene has it,
what was spawned in it goes, and each player joins the new scene, whose spawner gives them a body. The whole of it,
and the next level: [Restarting, the next level, and scenes beside each other](scene-loads.md).

`get_tree().reload_current_scene()` in a `#@command` or any simulated function.

A round that puts only some objects back can still do it in place: an event every object hears, and each one puts
itself back.

```gdscript
class_name Crate
extends SimulatedIdentity

signal restarted

var home := Vector3.ZERO


#@on(early_spawned)
func _setup() -> void:
	home = position


#@on(restarted)
func _again() -> void:
	position = home
	Simulated.snap(self)   # shown there at once
```

Whoever ends the round sends it to each one:

```gdscript
for crate in Simulated.find_all(Crate):
	crate.restarted.emit()
```

## Putting an object under another

Changing an object's parent works in simulated code as it does in the engine, for an object of the scene, a part of
one, or one the match spawned. The engine's hierarchy follows on every machine: the object is under its new parent,
moves with it, and is off while it is off.

```gdscript
class_name Hand
extends SimulatedIdentity

var held: Crate


#@command @with_ownership
func take(crate: Crate) -> void:
	if crate == null or held != null:
		return
	held = crate
	crate.reparent(self, false)             # under the hand...
	crate.position = Vector3(0.0, 1.0, 1.0)   # ...here


#@command @with_ownership
func drop() -> void:
	if held == null:
		return
	held.reparent(null)   # stays where it is in the world
	held = null
```

- **`reparent(parent)` keeps the node's place in the world**, and **`reparent(parent, false)` keeps its local
  place**, as in Godot. `get_parent()`, `get_child_count()` and `get_child(i)` read the hierarchy.

- **The parent changes as the tick ends.** Code later in the same tick still finds the object under its old parent.
- **To set a local place with the parent, change the parent keeping the local place first.** Otherwise the local
  place is worked out from the world's as the tick ends, which would undo a local position or rotation written after
  it.

- **An object that isn't simulated counts as a parent too, as in your engine**: what is under it has its local place on it.
  The match has it where your scene does. Code outside the simulation that moves it changes nothing in the match, only what is
  seen of the objects on it.

- `get_parent()` gives the nearest simulated node above, past any that isn't, and `null` where there is none.

- A physics body can't be put under another node. One that's under it in the scene
  [goes with it](physics.md#a-body-under-a-node-that-moves).
