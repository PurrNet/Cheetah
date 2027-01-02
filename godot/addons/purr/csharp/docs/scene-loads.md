<!-- Written by the framework's docs tool from its shared page scene-loads.md: edit that page and write it again, not this file. -->

# Restarting, the next level, and scenes beside each other

> **Partly built in Godot C#** (Scene changes from simulated code): You can restart or replace the current scene and keep nodes across changes with `Reparent(GetTree().Root)`. Godot has one current scene. To load another part of a level alongside it, instantiate a PackedScene and free it when done.

Simulated code changes the match's scenes with the engine's own call: the level again, the next level, a scene loaded
beside the others and unloaded. A load is the match's: it happens on every machine at the same tick, at the end of
the tick that asked for it, so every player sees the same scenes. It is rolled back and replayed with the match like
anything else simulated code does.

```csharp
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

## A scene loaded alone

Loading a scene by itself unloads every scene the match had loaded, and loads that one, a fresh copy, even where it is
the scene that was loaded:

- **Its objects are made again**, as the scene file has them, and hear `EarlySpawned` and `Spawned` as at the start.
- **What the old scene had goes with it**, including the objects spawned in it, such as the players' bodies. Their
  `Destroyed` handlers run.
- **The old scene's plain objects are gone before the new ones wake**, as when the engine loads a scene. A HUD or a
  music player that allows only one of itself finds none from the old scene.
- **Every player joins again.** The new scene's objects hear `PlayerJoined` once for each player in the match, in
  player order, at the start of the next tick, with `e.Rejoined` false, since nobody left. So the spawner that gave
  each player a body when they joined gives them one in the new scene, and nothing else needs writing. An object that isn't in the new scene, such as one kept
  across loads, isn't told again.
- **The match goes on.** Its players, their connections, its time, its random numbers and the statics of your classes
  stay as they were. A static that should start over is set back by the code that starts the level.
- **The old scene's waits end**: a coroutine or an awaited function its objects started ends with them, as when the
  engine frees an object.

## Keeping an object across loads

`Reparent(GetTree().Root)` keeps a node of a scene when the scene changes, as moving it out of the scene does in
Godot. Its entity leaves its scene, and the node moves under the tree's root when the change frees its scene. The copy
the next scene brings frees itself:

```csharp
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

Only a node at the top of its scene is kept, and what is under it is kept with it. Keeping a node that is under
another, or the scene's root, which goes with its scene, stops the build, naming the node, the one at the top it is
under and the line: keep that one, or make the node a child of the scene's root. Where the build can't know (a node
made under another as the game runs), the Output shows the same words as an error, and the node stays in its scene.
Moving a node under any other node means what it did before.

A new node is kept from the start where you add it to the root, `GetTree().Root.AddChild(made)`, or beside the scene's own root,
as `Owner.AddSibling(made)` does for a node placed in that scene. One that a kept node adds with `AddChild` or `AddSibling` stays too. To have it go with the scene the match has now, write
`GetTree().CurrentScene.AddChild(made)`.

## Scenes beside each other

Godot's scene tree has one current scene, so a change always replaces it. A scene beside it is one you instantiate, add
and free, as in Godot. Nobody joins again for these.

```csharp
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

```csharp
public partial class ShopFloor : SimulatedIdentity { }
```

The scene's root needs a simulated script, `ShopFloor` here, which can be empty. Everything under the root comes with
it on every machine at the same tick, and goes with it: its simulated nodes, its bodies and its plain nodes.

## Waiting for a load

The change happens at the end of the tick that asks for it, as Godot's waits for the end of the frame: what follows
the call in the same function still runs, in the old scene. The new scene's nodes hear `spawned` as they come, and
each player joining it at the start of the next tick.

## Naming a scene

A scene is named by its path (`"res://level_2.tscn"`) or given as a `PackedScene` (an `[Export]` field set in the
Inspector, or `GD.Load<PackedScene>("res://level_2.tscn")`). Each node changes to the scene in its own field, so two portals
can lead to two levels, and it's a value like any other: `ChangeSceneToPacked(Levels[i])`, `ChangeSceneToPacked(won ? Next : Shop)`.
A path written in the code that isn't a scene of the project stops the build. A path worked out as the game runs is one of the project's scenes with a simulated node in it
(not one whose root is a simulated node, which is a scene code instantiates); one that names no such scene prints an
error and changes nothing. `ReloadCurrentScene()` loads the scene the match last changed to, at first the main scene.

## Reading which scenes are loaded

`GetTree().CurrentScene.SceneFilePath` and `.Name` are read as in Godot, of the match's scene, which is the same on
every machine and goes back with a rollback: the scene the match last changed to (at first, the main scene), and the
name of its root node. They can be kept in a field, compared, and given to `ChangeSceneToFile`.
`Match.TimeSinceLevelLoad` is the match's time since that change (at first, since the match began), as `Match.Time` is
the match's time.

```csharp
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

In a view or test, Godot can give the new root a generated name such as `@Node2D@2` during a reload.
To check a reload of the same file, save the old root's instance ID first. Wait with a timeout for a
non-null current scene with the expected file path and a different instance ID. In GDScript use
`scene_file_path` and `get_instance_id()`. In C# use `SceneFilePath` and `GetInstanceId()`.
Instance IDs belong to one running process. Compare them only on that machine.

## What isn't written in simulated code

A change in a view (`[View]`, `View(() => ...)`) or a local handler (`[On<T>, Local]`) is an error: it would change the
scene on one machine only. Change it in simulated code, or call a `[Command]` that does.

A change in plain C# (a menu) is this machine's alone, as before. Where it is one of the match's scenes, the Output
says once that the copy is this machine's and shows nothing of the match.
