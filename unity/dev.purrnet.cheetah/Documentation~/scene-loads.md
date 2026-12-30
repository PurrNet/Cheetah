<!-- Written by the framework's docs tool from its shared page scene-loads.md: edit that page and write it again, not this file. -->

# Restarting, the next level, and scenes beside each other

Simulated code changes the match's scenes with the engine's own call: the level again, the next level, a scene loaded
beside the others and unloaded. A load is the match's: it happens on every machine at the same tick, at the end of
the tick that asked for it, so every player sees the same scenes. It is rolled back and replayed with the match like
anything else simulated code does.

```csharp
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

## A scene loaded alone

Loading a scene by itself unloads every scene the match had loaded, and loads that one, a fresh copy, even where it is
the scene that was loaded:

- **Its objects are made again**, as the scene file has them, and hear `EarlySpawned` and `Spawned` as at the start.
- **What the old scene had goes with it**, including the objects spawned in it, such as the players' bodies. Their
  `Destroyed` handlers run.
- **The old scene's plain objects are gone before the new ones wake**, as when the engine loads a scene. A HUD or a
  music player that allows only one of itself finds none from the old scene.
- **Every player joins again.** The new scene's objects hear `PlayerJoined` once for each player in the match, in
  player order, at the start of the next tick, with `e.rejoined` false, since nobody left. So the spawner that gave
  each player a body when they joined gives them one in the new scene, and nothing else needs writing. An object that isn't in the new scene, such as one kept
  across loads, isn't told again.
- **The match goes on.** Its players, their connections, its time, its random numbers and the statics of your classes
  stay as they were. A static that should start over is set back by the code that starts the level.
- **The old scene's waits end**: a coroutine or an awaited function its objects started ends with them, as when the
  engine frees an object.

## Keeping an object across loads

`DontDestroyOnLoad` keeps an object of a scene when another scene is loaded alone, as it does in Unity. Its entity
leaves its scene, and its GameObject moves to Unity's DontDestroyOnLoad. The copy the new scene brings destroys
itself:

```csharp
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

## Scenes beside each other

`LoadSceneMode.Additive` loads a scene beside those loaded, and `SceneManager.UnloadSceneAsync` unloads it. Nobody
joins again for these.

```csharp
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

**Moving an object to another scene.** `SceneManager.MoveGameObjectToScene` moves one of the match's objects, with
everything under it, to another scene the match has loaded. Unloading the scene it left doesn't take it, and unloading
the one it's in does. Here a crate goes to the shop's floor, and stays there when the scene it came from is unloaded:

```csharp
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

As in Unity, the object must be at the top of its scene. One under another object stays where it is, and the Console
says so once: move the object it's under instead, or call `transform.SetParent(null)` on it first. A scene the match hasn't
loaded is said the same way. The move is done at the end of the tick, so a scene loaded in this tick can be moved to
from the next one.

A player who joins after the scene it came from is unloaded has the object too, as with
[an object kept across loads](#keeping-an-object-across-loads).

## Waiting for a load

`LoadSceneAsync` loads as `LoadScene` does. `yield return` waits for it: the match has the scene whole at the end of the
tick that asked, so the coroutine goes on in the next tick.

```csharp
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

## Naming a scene

A scene is named by its name, its path, or its index in the build's list (File > Build Profiles), as Unity names it.
A name or an index written in the code that isn't in the list stops the build, with the scenes the list has. One
worked out as the game runs that names no scene logs an error and loads nothing.

## Reading which scenes are loaded

`SceneManager` and `Scene` are read as in Unity, of the match's scenes, which are the same on every machine and go
back with a rollback. `SceneManager.GetActiveScene()` is the scene the match last loaded alone (at first, the
build's first scene). `Match.timeSinceLevelLoad` is the match's time since then, as `Match.time` is Unity's
`Time.time`.

```csharp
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

## What isn't written in simulated code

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
