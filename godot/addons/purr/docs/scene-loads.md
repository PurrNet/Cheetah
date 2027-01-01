<!-- Written by the framework's docs tool from its shared page scene-loads.md: edit that page and write it again, not this file. -->

# Restarting, the next level, and scenes beside each other

> **Partly built in Godot** (Scene changes from simulated code): You can restart or replace the current scene and keep nodes across changes with `reparent(get_tree().root)`. Godot has one current scene. To load another part of a level alongside it, instantiate a PackedScene and free it when done.

Simulated code changes the match's scenes with the engine's own call: the level again, the next level, a scene loaded
beside the others and unloaded. A load is the match's: it happens on every machine at the same tick, at the end of
the tick that asked for it, so every player sees the same scenes. It is rolled back and replayed with the match like
anything else simulated code does.

```gdscript
class_name Arena
extends SimulatedIdentity


# The level again: everything in it is where the scene has it, and each player gets a body again
#@command @sender
func restart(_sender: int) -> void:
	get_tree().reload_current_scene()


# The next level, by its scene's path
#@command @sender
func next(_sender: int) -> void:
	get_tree().change_scene_to_file("res://level_2.tscn")
```

## A scene loaded alone

Loading a scene by itself unloads every scene the match had loaded, and loads that one, a fresh copy, even where it is
the scene that was loaded:

- **Its objects are made again**, as the scene file has them, and hear `EarlySpawned` and `Spawned` as at the start.
- **What the old scene had goes with it**, including the objects spawned in it, such as the players' bodies. Their
  `Destroyed` handlers run.
- **The old scene's plain objects are gone before the new ones wake**, as when the engine loads a scene. A HUD or a
  music player that allows only one of itself finds none from the old scene.
- **Every player joins again.** The new scene's objects hear `PlayerJoined` once for each player in the match, in
  player order, at the start of the next tick, with `rejoined`, the second parameter of a `player_joined` handler, false, since nobody left. So the spawner that gave
  each player a body when they joined gives them one in the new scene, and nothing else needs writing. An object that isn't in the new scene, such as one kept
  across loads, isn't told again.
- **The match goes on.** Its players, their connections, its time, its random numbers and the statics of your classes
  stay as they were. A static that should start over is set back by the code that starts the level.
- **The old scene's waits end**: a coroutine or an awaited function its objects started ends with them, as when the
  engine frees an object.

## Keeping an object across loads

`reparent(get_tree().root)` keeps a node of a scene when the scene changes, as moving it out of the scene does in
Godot. Its entity leaves its scene, and the node moves under the tree's root when the change frees its scene. The copy
the next scene brings frees itself:

```gdscript
class_name Score
extends SimulatedIdentity

var points := 0


#@on(early_spawned)
func _setup() -> void:
	# This node starts in the opening scene and lives for the whole match.
	if Match.tick > 0:
		queue_free()   # A later scene brought another copy
		return
	reparent(get_tree().root)
```

Only a node at the top of its scene is kept, and what is under it is kept with it. Keeping a node that is under
another, or the scene's root, which goes with its scene, stops the build, naming the node, the one at the top it is
under and the line: keep that one, or make the node a child of the scene's root. Where the build can't know (a node
made under another as the game runs), the Output shows the same words as an error, and the node stays in its scene.
Moving a node under any other node means what it did before.

A new node is kept from the start where you add it to the root, `get_tree().root.add_child(made)`, or beside the scene's own root,
as `owner.add_sibling(made)` does for a node placed in that scene. One that a kept node adds with `add_child` or `add_sibling` stays too. To have it go with the scene the match has now, write
`get_tree().current_scene.add_child(made)`.

## Scenes beside each other

Godot's scene tree has one current scene, so a change always replaces it. A scene beside it is one you instantiate, add
and free, as in Godot. Nobody joins again for these.

```gdscript
class_name Shop
extends SimulatedIdentity

@export var floor_scene: PackedScene


#@command @sender
func open(_sender: int) -> void:
	for there: ShopFloor in Simulated.find_all(ShopFloor):
		return   # it's open already
	var made := floor_scene.instantiate() as ShopFloor
	made.position = Vector3(40, 0, 0)
	add_sibling(made)


#@command @sender
func close(_sender: int) -> void:
	for there: ShopFloor in Simulated.find_all(ShopFloor):
		there.queue_free()
```

The script on the root of that scene:

```gdscript
class_name ShopFloor
extends SimulatedIdentity
```

The scene's root needs a simulated script, `ShopFloor` here, which can be empty. Everything under the root comes with
it on every machine at the same tick, and goes with it: its simulated nodes, its bodies and its plain nodes.

## Waiting for a load

The change happens at the end of the tick that asks for it, as Godot's waits for the end of the frame: what follows
the call in the same function still runs, in the old scene. The new scene's nodes hear `spawned` as they come, and
each player joining it at the start of the next tick.

## Naming a scene

A scene is named by its path (`"res://level_2.tscn"`) or given as a `PackedScene` (an `@export var` set in the
Inspector, or `preload("res://level_2.tscn")`). Each node changes to the scene in its own field, so two portals can lead to
two levels. A path written in the code that isn't a scene of the project stops the build. A path worked out as the game runs is one of the project's scenes with a simulated node in it (not one whose
root is a simulated node, which is a scene code instantiates); one that names no such scene prints an error and
changes nothing. `reload_current_scene()` loads the scene the match last changed to, at first the main scene.

## Reading which scenes are loaded

`get_tree().current_scene.scene_file_path` and `.name` are read as in Godot, of the match's scene, which is the same on
every machine and goes back with a rollback: the scene the match last changed to (at first, the main scene), and the
name of its root node. They can be kept in a field, compared, and given to `change_scene_to_file`.
`Match.time_since_level_load` is the match's time since that change (at first, since the match began), as
`Match.time` is the match's time.

```gdscript
class_name Waves
extends SimulatedIdentity

var wave := 0
var level := ""


#@simulate
func _spawning(_delta: float) -> void:
	if get_tree().current_scene.scene_file_path != "res://arena.tscn":   # or .name
		return
	level = get_tree().current_scene.name
	wave = 1 + int(Match.time_since_level_load / 30.0)   # a wave each 30 seconds of this level
```

Add a node to the scene with `get_tree().current_scene.add_child(made)`, and find its nodes with `Simulated.find_all(Type)` or
`get_tree().current_scene.get_node("Door")`, which is null in a scene that has none there. The scene's
children as this machine holds them, and its other members, are an error in simulated code that says what to write.

In a view or test, Godot can give the new root a generated name such as `@Node2D@2` during a reload.
To check a reload of the same file, save the old root's instance ID first. Wait with a timeout for a
non-null current scene with the expected file path and a different instance ID. In GDScript use
`scene_file_path` and `get_instance_id()`. In C# use `SceneFilePath` and `GetInstanceId()`.
Instance IDs belong to one running process. Compare them only on that machine.

## What isn't written in simulated code

A change in a view (`Simulated.view(...)`), in `_process` or in another function of this machine's (one with
`@local` above it, `_ready`) is an error: it would change the scene on one machine only.
Change it in a function with `#@simulate` or `#@on(...)` above it, or send a command whose function changes it.

A change in plain GDScript (a menu) is this machine's alone, as before. Where it is one of the match's scenes, the
Output says once that the copy is this machine's and shows nothing of the match.
