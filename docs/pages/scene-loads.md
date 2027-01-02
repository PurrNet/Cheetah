---
title: Restarting, the next level, and scenes beside each other
features: [scene-loads]
---

Simulated code changes the match's scenes with the engine's own call: the level again, the next level, a scene loaded
beside the others and unloaded. A load is the match's: it happens on every machine at the same tick, at the end of
the tick that asked for it, so every player sees the same scenes. It is rolled back and replayed with the match like
anything else simulated code does.

```csharp unity
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public class Arena : SimulatedIdentity
{
    // The level again: everything in it is where the scene has it, and each player gets a body again
    [Command]
    public void Restart([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex);

    // The next level in the build's list
    [Command]
    public void Next([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex + 1);
}
```

```gdscript godot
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

```csharp godot-csharp file=Arena.cs
public partial class Arena : SimulatedIdentity
{
    // The level again: everything in it is where the scene has it, and each player gets a body again
    [Command]
    public void Restart([Sender] PlayerID sender = default) => GetTree().ReloadCurrentScene();

    // The next level, by its scene's path
    [Command]
    public void Next([Sender] PlayerID sender = default) => GetTree().ChangeSceneToFile("res://level_2.tscn");
}
```

```cpp unreal file=Arena.h
#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Arena.generated.h"

UCLASS()
class AArena : public ASimulatedActor
{
	GENERATED_BODY()
public:
	// The level again: everything in it is where the level has it, and each player gets a body again
	COMMAND(WithSender) void Restart(FPlayerID Sender) { UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this))); }

	// The next level, by its name
	COMMAND(WithSender) void Next(FPlayerID Sender) { UGameplayStatics::OpenLevel(this, TEXT("Level2")); }
};
```

:::unreal
In a simulated graph they are the nodes **Open Level (by Name)** and **Open Level (by Object Reference)**, with the level typed or
chosen on the node. Wire **Get Current Level Name** to Level Name to open the same one again.

A packaged game has only the levels Unreal is told to package, and a name in code tells it nothing. Add each one to
**Project Settings > Packaging > List of maps to include in a packaged build**. Packaging says which one is missing.
:::

## A scene loaded alone

Loading a scene by itself unloads every scene the match had loaded, and loads that one, a fresh copy, even where it is
the scene that was loaded:

- **Its objects are made again**, as the scene file has them, and hear `EarlySpawned` and `Spawned` as at the start.
- **What the old scene had goes with it**, including the objects spawned in it, such as the players' bodies. Their
  `Destroyed` handlers run.
- **The old scene's plain objects are gone before the new ones wake**, as when the engine loads a scene. A HUD or a
  music player that allows only one of itself finds none from the old scene.
- **Every player joins again.** The new scene's objects hear `PlayerJoined` once for each player in the match, in
  player order, at the start of the next tick, with {{rejoined}} false, since nobody left. So the spawner that gave
  each player a body when they joined gives them one in the new scene, and nothing else needs writing. An object that isn't in the new scene, such as one kept
  across loads, isn't told again.
- **The match goes on.** Its players, their connections, its time, its random numbers and the statics of your classes
  stay as they were. A static that should start over is set back by the code that starts the level.
- **The old scene's waits end**: a coroutine or an awaited function its objects started ends with them, as when the
  engine frees an object.

## Keeping an object across loads

:::unity
`DontDestroyOnLoad` keeps an object of a scene when another scene is loaded alone, as it does in Unity. Its entity
leaves its scene, and its GameObject moves to Unity's DontDestroyOnLoad. The copy the new scene brings destroys
itself:
:::

:::unity
```csharp unity
using PurrNet.Cheetah;

public class Score : SimulatedIdentity
{
    public int points;
    public bool kept;

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned e)
    {
        foreach (var other in FindAll<Score>())
        {
            if (other != this && other.kept)
            {
                Destroy(gameObject); // The new scene's copy: the kept one is there
                return;
            }
        }
        kept = true;
        DontDestroyOnLoad(gameObject);
    }
}
```
:::

:::unity
Put Score on a root GameObject, or call `transform.SetParent(null)` on the line before, as managers grouped under one
prefab do. You can call `DontDestroyOnLoad(gameObject)` in `EarlySpawned`, in `Spawned` or in Unity's own `Awake`, which
the match follows. Behind an `if` of your own in `Awake` it stops the build (PCS0532), as that could be so on one
machine alone. What is under the object stays with it.

`DontDestroyOnLoad` of an object that is still under another stops the build, naming the object and the one at the top
it is under. Where the build can't know (an object made under another as the game runs), the Console shows the same
words as an error, and the object stays in its scene.

The kept object's `[Simulate]` method continues across loads. If it calls `LoadScene` on tick 100,
`SceneManager.GetActiveScene()` still names the old scene for the rest of that tick. On tick 101 the
same object runs in the new scene with its fields intact. This timing is for the simulated scene.
Unity shows it once it has loaded, and on a guest once the server has that tick too. The old scene
stays on the screen until then. For a reload test, save the old camera reference, wait with
a timeout until it compares equal to `null` and the new `Camera.main` is active, then aim.
This check assumes the camera belongs to the scene and is destroyed on reload.

When another simulated object needs the score, loop over `FindAll<Score>()` and use the one with
`kept` set. Guard the score's own tick with `if (!kept) return;` so a new copy waiting for destruction
cannot also score.

Keep a persistent menu or test driver on a separate plain root GameObject. One under a root with a
`SimulatedIdentity` is hidden, and goes, with that object of the match.

**Test a late join after a level change.** Give the host a point in the lobby, switch to the race,
then connect a built player. Check the score on the guest before letting it change the match.
Run once with the guest connecting from `Start` and once after it played a match alone in the lobby.
Wait with a deadline for the race and one live score. An object found by name can still have
its Inspector values while Unity loads the level. In plain Unity code, check
`score.TryGetComponent<PurrNet.Cheetah.Unity.PurrEntity>(out var view) && view.showing`
before reading the score. Have the guest earn a second point and check for two on both machines.

**A player who joins after the first scene is gone has the kept object too.** Their machine makes it from a copy of the
scene's own, in DontDestroyOnLoad, with the match's values, and doesn't load the scene or run its scripts. As when Unity
unloads the scene, a field that names another object of that scene is null there. A field that names one of the kept
object's children, or an asset, is set. A prefab the match made and kept, such as a player, is there as well, and so is
an object of the scene that a kept one picked up, where the code names its class: `item.transform.SetParent(transform)`
with an `Item item`. With only a `Transform` to go by, the Console says which object is missing.
:::

:::godot
`reparent(get_tree().root)` keeps a node of a scene when the scene changes, as moving it out of the scene does in
Godot. Its entity leaves its scene, and the node moves under the tree's root when the change frees its scene. The copy
the next scene brings frees itself:
:::

:::godot
```gdscript godot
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
:::

:::godot-csharp
`Reparent(GetTree().Root)` keeps a node of a scene when the scene changes, as moving it out of the scene does in
Godot. Its entity leaves its scene, and the node moves under the tree's root when the change frees its scene. The copy
the next scene brings frees itself:
:::

:::godot-csharp
```csharp godot-csharp file=Score.cs
public partial class Score : SimulatedIdentity
{
    public int Points;
    public bool Kept;

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned e)
    {
        foreach (var other in FindAll<Score>())
        {
            if (other != this && other.Kept)
            {
                QueueFree(); // The next scene's copy: the kept one is there
                return;
            }
        }
        Kept = true;
        Reparent(GetTree().Root);
    }
}
```
:::

:::godot godot-csharp
Only a node at the top of its scene is kept, and what is under it is kept with it. Keeping a node that is under
another, or the scene's root, which goes with its scene, stops the build, naming the node, the one at the top it is
under and the line: keep that one, or make the node a child of the scene's root. Where the build can't know (a node
made under another as the game runs), the Output shows the same words as an error, and the node stays in its scene.
Moving a node under any other node means what it did before.
:::

:::godot
A new node is kept from the start where you add it to the root, `get_tree().root.add_child(made)`, or beside the scene's own root,
as `owner.add_sibling(made)` does for a node placed in that scene. One that a kept node adds with `add_child` or `add_sibling` stays too. To have it go with the scene the match has now, write
`get_tree().current_scene.add_child(made)`.
:::

:::godot-csharp
A new node is kept from the start where you add it to the root, `GetTree().Root.AddChild(made)`, or beside the scene's own root,
as `Owner.AddSibling(made)` does for a node placed in that scene. One that a kept node adds with `AddChild` or `AddSibling` stays too. To have it go with the scene the match has now, write
`GetTree().CurrentScene.AddChild(made)`.
:::

:::unreal
`Match::Keep(this)` keeps an Actor when another level is opened. Unreal has no call of its own for this. The Actor leaves its level,
and the plugin spawns it in each level after. The copy the next level brings destroys itself:

```cpp unreal file=Score.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Score.generated.h"

UCLASS()
class AScore : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Points = 0;
	UPROPERTY() bool bKept = false;

	ON(EarlySpawned) void Setup()
	{
		for (AScore* Other : Match::FindAll<AScore>())
		{
			if (Other == this || !Other->bKept) continue;
			Destroy(); // The next level's copy: the kept one is there
			return;
		}
		bKept = true;
		Match::Keep(this);
	}
};
```

What is attached to a kept Actor is kept with it. Keep an Actor that is attached to another, and the Output Log shows an error and
the Actor stays in its level: keep the one it's attached to, or detach it first. In a Blueprint it is the node **Match Keep**.
:::

## Scenes beside each other

:::unity
`LoadSceneMode.Additive` loads a scene beside those loaded, and `SceneManager.UnloadSceneAsync` unloads it. Nobody
joins again for these.
:::

:::godot godot-csharp
Godot's scene tree has one current scene, so a change always replaces it. A scene beside it is one you instantiate, add
and free, as in Godot. Nobody joins again for these.
:::

:::godot
```gdscript godot project=shop file=shop.gd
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

```gdscript godot project=shop file=shop_floor.gd
class_name ShopFloor
extends SimulatedIdentity
```

```tscn godot support project=shop file=shop_floor.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://shop_floor.gd" id="1"]

[node name="ShopFloor" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support project=shop file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://shop.gd" id="1"]
[ext_resource type="PackedScene" path="res://shop_floor.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Shop" type="Node3D" parent="."]
script = ExtResource("1")
floor_scene = ExtResource("2")
```
:::

:::godot-csharp
```csharp godot-csharp project=shop file=Shop.cs
public partial class Shop : SimulatedIdentity
{
    [Export] public PackedScene FloorScene;

    [Command]
    public void Open([Sender] PlayerID sender = default)
    {
        foreach (var there in FindAll<ShopFloor>()) return; // It's open already
        var made = FloorScene.Instantiate<ShopFloor>();
        made.Position = new Vector3(40, 0, 0);
        AddSibling(made);
    }

    [Command]
    public void Close([Sender] PlayerID sender = default)
    {
        foreach (var there in FindAll<ShopFloor>()) there.QueueFree();
    }
}
```

The script on the root of that scene:

```csharp godot-csharp project=shop file=ShopFloor.cs
public partial class ShopFloor : SimulatedIdentity { }
```
:::

:::godot godot-csharp
The scene's root needs a simulated script, `ShopFloor` here, which can be empty. Everything under the root comes with
it on every machine at the same tick, and goes with it: its simulated nodes, its bodies and its plain nodes.
:::

:::unreal
`LoadStreamLevel` loads a level beside the one the match is in, and `UnloadStreamLevel` lets it go. Nobody joins again for these.
Opening another level lets go of each level loaded this way.

```cpp unreal file=Shop.h
#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Shop.generated.h"

UCLASS()
class AShop : public ASimulatedActor
{
	GENERATED_BODY()
public:
	COMMAND(WithSender) void Open(FPlayerID Sender) { UGameplayStatics::LoadStreamLevel(this, TEXT("ShopFloor"), true, false, FLatentActionInfo()); }

	COMMAND(WithSender) void Close(FPlayerID Sender) { UGameplayStatics::UnloadStreamLevel(this, TEXT("ShopFloor"), FLatentActionInfo(), false); }
};
```

The level needs nothing in the **Levels** panel. Unreal loads it in the background, and its Actors appear once it has: the match
never waits for that, and `bShouldBlockOnLoad` changes nothing.
:::

:::unity
```csharp unity
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public class Shop : SimulatedIdentity
{
    [Command]
    public void Open([Sender] PlayerID sender = default) => SceneManager.LoadScene("ShopFloor", LoadSceneMode.Additive);

    [Command]
    public void Close([Sender] PlayerID sender = default) => SceneManager.UnloadSceneAsync("ShopFloor");
}
```
:::

:::unity
**Moving an object to another scene.** `SceneManager.MoveGameObjectToScene` moves one of the match's objects, with
everything under it, to another scene the match has loaded. Unloading the scene it left doesn't take it, and unloading
the one it's in does. Here a crate goes to the shop's floor, and stays there when the scene it came from is unloaded:
:::

:::unity
```csharp unity
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public class Crate : SimulatedIdentity
{
    [Command]
    public void Deliver([Sender] PlayerID sender = default)
    {
        var floor = SceneManager.GetSceneByName("ShopFloor");
        if (floor.isLoaded) SceneManager.MoveGameObjectToScene(gameObject, floor);
    }
}
```
:::

:::unity
As in Unity, the object must be at the top of its scene. One under another object stays where it is, and the Console
says so once: move the object it's under instead, or call `transform.SetParent(null)` on it first. A scene the match hasn't
loaded is said the same way. The move is done at the end of the tick, so a scene loaded in this tick can be moved to
from the next one.

A player who joins after the scene it came from is unloaded has the object too, as with
[an object kept across loads](#keeping-an-object-across-loads).
:::

## Waiting for a load

:::unity
`LoadSceneAsync` loads as `LoadScene` does. `yield return` waits for it: the match has the scene whole at the end of the
tick that asked, so the coroutine goes on in the next tick.
:::

:::godot godot-csharp
The change happens at the end of the tick that asks for it, as Godot's waits for the end of the frame: what follows
the call in the same function still runs, in the old scene. The new scene's nodes hear `spawned` as they come, and
each player joining it at the start of the next tick.
:::

:::unreal
The match has the level whole at the end of the tick that asked for it. Wait for the next tick, and its Actors are there:

```cpp unreal file=Door.h
#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Door.generated.h"

UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	COMMAND(WithSender) void Enter(FPlayerID Sender) { Travel(); }

	FMatchTask Travel()
	{
		UGameplayStatics::LoadStreamLevel(this, TEXT("Cellar"), true, false, FLatentActionInfo());
		co_await Match::NextTick();
		// Cellar's Actors are there from here
	}
};
```

In a simulated graph, what is wired to **Load Stream Level** or **Unload Stream Level** runs once the match has the level's Actors
or has let them go.
:::

:::unity
```csharp unity
using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public class Door : SimulatedIdentity
{
    [Command]
    public void Enter([Sender] PlayerID sender = default) => StartCoroutine(Travel());

    IEnumerator Travel()
    {
        var load = SceneManager.LoadSceneAsync("Cellar", LoadSceneMode.Additive);
        yield return load;
        // Cellar's objects are there from here
    }
}
```
:::

## Naming a scene

:::unity
A scene is named by its name, its path, or its index in the build's list (File > Build Profiles), as Unity names it.
A name or an index written in the code that isn't in the list stops the build, with the scenes the list has. One
worked out as the game runs that names no scene logs an error and loads nothing.
:::

:::unreal
A level is named as the Content Browser has it, `TEXT("Level2")`, or by its path, `TEXT("/Game/Maps/Level2")`, as in Unreal. Write the
name in the call: the build makes each level simulated code names a part of the match, so a name worked out as the game runs
is an error (`PUE0002`). Where the choice is the game's, write a call for each level. A name that isn't a level of the project
stops the build.
:::

:::godot
A scene is named by its path (`"res://level_2.tscn"`) or given as a `PackedScene` (an `@export var` set in the
Inspector, or `preload("res://level_2.tscn")`). Each node changes to the scene in its own field, so two portals can lead to
two levels. A path written in the code that isn't a scene of the project stops the build. A path worked out as the game runs is one of the project's scenes with a simulated node in it (not one whose
root is a simulated node, which is a scene code instantiates); one that names no such scene prints an error and
changes nothing. `reload_current_scene()` loads the scene the match last changed to, at first the main scene.
:::

:::godot-csharp
A scene is named by its path (`"res://level_2.tscn"`) or given as a `PackedScene` (an `[Export]` field set in the
Inspector, or `GD.Load<PackedScene>("res://level_2.tscn")`). Each node changes to the scene in its own field, so two portals
can lead to two levels, and it's a value like any other: `ChangeSceneToPacked(Levels[i])`, `ChangeSceneToPacked(won ? Next : Shop)`.
A path written in the code that isn't a scene of the project stops the build. A path worked out as the game runs is one of the project's scenes with a simulated node in it
(not one whose root is a simulated node, which is a scene code instantiates); one that names no such scene prints an
error and changes nothing. `ReloadCurrentScene()` loads the scene the match last changed to, at first the main scene.
:::

## Reading which scenes are loaded

:::unity
`SceneManager` and `Scene` are read as in Unity, of the match's scenes, which are the same on every machine and go
back with a rollback. `SceneManager.GetActiveScene()` is the scene the match last loaded alone (at first, the
build's first scene). `Match.timeSinceLevelLoad` is the match's time since then, as `Match.time` is Unity's
`Time.time`.

```csharp unity
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public class Waves : SimulatedIdentity
{
    public int wave;
    public string lastLoaded;

    [Simulate]
    void Spawning()
    {
        if (SceneManager.GetActiveScene().name != "Arena") return;      // or .buildIndex, .path, == another Scene
        if (SceneManager.GetSceneByName("Shop").isLoaded) return;       // the shop is open beside the arena
        wave = 1 + (int)(Match.timeSinceLevelLoad / 30);                // a wave each 30 seconds of this level
        lastLoaded = SceneManager.GetSceneAt(SceneManager.sceneCount - 1).name; // in the order the match loaded them
    }
}
```

A `Scene` has its `name`, `path`, `buildIndex`, `isLoaded` and `IsValid()`, and can be kept in a field, compared, and
given to `LoadScene` or `UnloadSceneAsync`. `GetSceneByBuildIndex`, `GetSceneByPath`, `loadedSceneCount` and
`sceneCountInBuildSettings` are there too. What a scene holds is found with `FindAll<T>()`.
:::

:::unreal
`UGameplayStatics::GetCurrentLevelName(this)` is the level the match last opened (at first, the one it began in), the same on
every machine, and it goes back with a rollback. `Match::TimeSinceLevelLoad()` is the match's time since then, as
`Match::Time()` is the match's time. `GetStreamingLevel(...)->IsLevelLoaded()` says whether the match has a level beside it.

```cpp unreal file=Waves.h
#pragma once

#include "CoreMinimal.h"
#include "Engine/LevelStreaming.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Waves.generated.h"

UCLASS()
class AWaves : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Wave = 0;

	SIMULATE() void Spawning()
	{
		if (UGameplayStatics::GetCurrentLevelName(this) != TEXT("Arena")) return;
		if (UGameplayStatics::GetStreamingLevel(this, TEXT("Shop"))->IsLevelLoaded()) return;    // the shop is open beside the arena
		Wave = 1 + int32(Match::TimeSinceLevelLoad() / 30);                                      // a wave each 30 seconds of this level
	}
};
```

What a level holds is found with `Match::FindAll<T>()`. The match can have a level a moment before Unreal shows it. A streamed
level's other members (`IsLevelVisible`) are this machine's: read them in `Tick`.
:::

:::godot
`get_tree().current_scene.scene_file_path` and `.name` are read as in Godot, of the match's scene, which is the same on
every machine and goes back with a rollback: the scene the match last changed to (at first, the main scene), and the
name of its root node. They can be kept in a field, compared, and given to `change_scene_to_file`.
`Match.time_since_level_load` is the match's time since that change (at first, since the match began), as
`Match.time` is the match's time.

```gdscript godot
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
:::

:::godot-csharp
`GetTree().CurrentScene.SceneFilePath` and `.Name` are read as in Godot, of the match's scene, which is the same on
every machine and goes back with a rollback: the scene the match last changed to (at first, the main scene), and the
name of its root node. They can be kept in a field, compared, and given to `ChangeSceneToFile`.
`Match.TimeSinceLevelLoad` is the match's time since that change (at first, since the match began), as `Match.Time` is
the match's time.

```csharp godot-csharp file=Waves.cs
public partial class Waves : SimulatedIdentity
{
    public int Wave;
    public string Level = "";

    [Simulate]
    void Spawning()
    {
        if (GetTree().CurrentScene.SceneFilePath != "res://arena.tscn") return; // or .Name
        Level = GetTree().CurrentScene.Name;
        Wave = 1 + (int)(Match.TimeSinceLevelLoad / 30);            // a wave each 30 seconds of this level
    }
}
```

Add a node to the scene with `GetTree().CurrentScene.AddChild(made)`, and find its nodes with `FindAll<T>()` or
`GetTree().CurrentScene.GetNode<Door>("Door")`, which is null in a scene that has none there. The scene's
children as this machine holds them, and its other members, are an error in simulated code that says what to write.
:::

:::godot godot-csharp
In a view or test, Godot can give the new root a generated name such as `@Node2D@2` during a reload.
To check a reload of the same file, save the old root's instance ID first. Wait with a timeout for a
non-null current scene with the expected file path and a different instance ID. In GDScript use
`scene_file_path` and `get_instance_id()`. In C# use `SceneFilePath` and `GetInstanceId()`.
Instance IDs belong to one running process. Compare them only on that machine.
:::

## What isn't written in simulated code

:::unity
Each of these is an error that says what to write instead:

- **A load from a view** (`[View]`, `View(() => ...)`, a local handler): it would change the scenes on one machine
  only. Load in simulated code, or call a `[Command]` that does.
- **`SceneManager.sceneLoaded`, `sceneUnloaded` and `activeSceneChanged`**: a scene's objects hear
  `[On<Events.Spawned>]` as the match loads it, and `[On<Events.Destroyed>]` as it unloads it.
- **`allowSceneActivation`, `completed`, `isDone` and `progress`**: the match has the scene whole at the end of the tick
  that loads it. Write what follows after `yield return load;`.
- **`SetActiveScene`, `CreateScene` and `MergeScenes`**, and a scene's `GetRootGameObjects()`
  and `rootCount`: these are Unity's scenes as this machine holds them. Find a scene's objects with `FindAll<T>()`.
- **`Time.timeSinceLevelLoad`**: write `Match.timeSinceLevelLoad`, as for the rest of `Time`.

A menu with no simulated objects that plain C# loads additively stays open when the match changes levels.
This works before or after the runner starts, even if the menu is in Build Settings. If simulated code loads
that same scene, the match owns its own copy. A scene with simulated objects open when the editor starts the
runner joins the match. While this machine is in no match, one you load by hand is what the next match starts with
([A menu before the match](scenes.md#a-menu-before-the-match)). During a match it gives this machine a separate copy
and a warning.

A lobby that calls `Instantiate` in `PlayerJoined` owns the cars it makes, even if the handler only reads
the lobby's fields. Loading the race alone destroys those cars. Let the race's `PlayerJoined` create the new
cars. A spawner kept across loads belongs to no scene, so its cars stay until destroyed.
:::

:::unreal
Opening or streaming a level in what this machine runs of a simulated class (`Tick`, `BeginPlay`, an `ON(..., Local)` method, a
`VIEW_CALL()`) is an error (`PUE0006`): it would take this machine alone out of the match. Do it in a `SIMULATE` or `ON` method, or
call a `COMMAND` that does.

A level opened by what isn't simulated, such as a menu's widget, the Player Controller or the Game Mode, is this machine's alone, and
it leaves the match ([A menu before the match](scenes.md#a-menu-before-the-match)).

`Match::Keep` is only for the match's own Actors. What should live on this machine from level to level is a Game Instance
Subsystem's, as in any Unreal game.
:::

:::godot
A change in a view (`Simulated.view(...)`), in `_process` or in another function of this machine's (one with
`@local` above it, `_ready`) is an error: it would change the scene on one machine only.
Change it in a function with `#@simulate` or `#@on(...)` above it, or send a command whose function changes it.

A change in plain GDScript (a menu) is this machine's alone, as before. Where it is one of the match's scenes, the
Output says once that the copy is this machine's and shows nothing of the match.
:::

:::godot-csharp
A change in a view (`[View]`, `View(() => ...)`) or a local handler (`[On<T>, Local]`) is an error: it would change the
scene on one machine only. Change it in simulated code, or call a `[Command]` that does.

A change in plain C# (a menu) is this machine's alone, as before. Where it is one of the match's scenes, the Output
says once that the copy is this machine's and shows nothing of the match.
:::
