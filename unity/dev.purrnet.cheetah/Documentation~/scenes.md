<!-- Written by the framework's docs tool from its shared page scenes.md: edit that page and write it again, not this file. -->

# Which scenes a match plays

A scene with simulated objects in it is one of the match's scenes: every machine has the same ones loaded, and their
simulated objects are the match's, placed as the scene places them, with the values you gave them in the Inspector.

Which those are:

- **A built player** opens the first enabled scene of the build's list (File > Build Profiles), and the match has that
  scene once [something starts it](network.md#what-starts-a-match). If the scene has no simulated objects (a menu), the
  match starts with the level the menu loads: see [A menu before the match](#a-menu-before-the-match).
- **Play in the editor** plays the scenes you have open that hold simulated objects, so you can press Play in any
  of them: the match has them from its first tick, as a player build's match has its first scene. The
  build's first scene isn't loaded unless it's one of them. A match started again while you play
  (`Session.Leave(); Session.Start();`, or a change to the code the running match can't take) starts with them
  too. A level played from the editor while the build starts in a menu hears `Events.PlayerJoined` for the host in
  its own spawner.
- **Another match keeps the scenes you have open**, whether this machine joins it or starts it. A scene the last match
  had and the new one has too stays loaded. Its plain objects are the ones they were, with their fields, their
  references and what your C# did to them: a camera, a HUD, an XR rig don't run `Awake` or `Start` again. Its
  simulated objects are the same GameObjects, now the new match's: hidden as the old match ends, shown again with the
  new match's values. What the old match spawned goes. A plain script that should start over with each match does that
  itself, in a local handler of `Events.Connected`, which runs as this machine is in a match.
- **A scene the new match doesn't have goes**, with its plain objects. Join a host that went on to the next level, and
  that level takes the place of yours. A plain object kept with `DontDestroyOnLoad` stays.
- **A scene simulated code loads** (`SceneManager.LoadScene`, `LoadSceneAsync`, `UnloadSceneAsync`) is the match's:
  loaded on every machine at one tick ([Restarting, the next level, and scenes beside each other](scene-loads.md)).
- **A scene you load yourself during a match** (`SceneManager.LoadScene` from plain C#, a menu's scene) is this
  machine's alone: the match doesn't have it and doesn't load it on other machines. Where it is one of the match's scenes, the Console
  says once that this copy is this machine's and shows nothing of the match.
- **Every scene the match loads** is in the build's list, or a player can't load it.
- **The build's list is the project's Scene List**, the one above the profiles in File > Build Profiles. A Build Profile
  with a list of its own must have the same scenes in the same order (it may stop sooner, for a demo). Anything else is
  an error at Play and stops a player build.

## A menu before the match

A game can open in a menu, a scene with no simulated objects. To play alone, start a match and load a level as in any Unity
game: the match starts with that level. To play with others, name the level as you open or join a match:

```csharp
using UnityEngine.SceneManagement;

public class TitleMenu : MonoBehaviour
{
    public UnityEngine.UI.Text line;

    public void Play() // a match of this machine's own
    {
        Session.Start();
        SceneManager.LoadScene("Race");
    }

    public async void Host()
    {
        var result = await Session.OpenAsync(scene: "Race"); // others can join
        if (!result.ok) line.text = result.message;
    }

    public async void Join(string code)
    {
        var result = await Session.JoinAsync(code, scene: "Race"); // the host's match
        if (!result.ok) line.text = result.message;
    }
}
```

- **Put the menu first** in File > Build Profiles > Scene List, and every level after it.
- **Loading a level starts no match by itself**, unless a runner in it has start flags for this machine. With a call like
  the ones above, the menu decides and those flags aren't used. They still start a match when you press Play in the level.
- **The menu stays until this machine is in the match.** Then the level loads and takes its place. If it fails, the player is
  still in the menu, and `result.message` says why ([Know how a join went](network.md#know-how-a-join-went)).
- **Without `scene`**, load the level yourself on the next line: `Session.Join(code); SceneManager.LoadScene("Race");`. The call
  waits for the level, and the match starts once, already joined. If joining fails, the player is in the level by then.
  With no level on its way, the Console says after 5 seconds what it waits for, and `Session.Leave()` takes the call back.
  An awaited call fails then, and says to pass `scene`.
- **The room plays the level it was opened with.** Players who join get that level, whichever one their menu loaded.
- **To go back to the menu**, leave the match, then load it: `Session.Leave(); SceneManager.LoadScene("Menu");`. The menu
  starts the next match as it did the first. Without the `Leave`, the match goes on and loads its level again.
- **With Lion's `NetworkManager`**, the match starts when the manager does. In Player Hosted, load the level on the server
  with `networkManager.sceneModule`. In Consensus, load it as above: `networkManager.StartHost(); SceneManager.LoadScene("Race");`.
- **A dedicated server opens no menu**: it starts in the list's first scene, so its build needs a level there.

## A menu over the match

A menu only this machine sees is a scene of its own, loaded by plain C# over the match's scene; going from one level
to the next for everyone is a load in simulated code ([scene-loads.md](scene-loads.md)). The menu:

- **The match's scene comes first** in File > Build Profiles > Scene List (`Race`), so a player build opens there. Set the
  [start flags](network.md#what-starts-a-match) of its runner to **None**: there is no match under the menu until it hosts or
  joins.
- **The menu is a scene with no simulated objects** (`Lobby`: a password, Host, a code, Join), after it in the list.
  A plain script loads it over the match's scene with `LoadSceneMode.Additive`, and unloads it when this machine
  hosts or joins. It is this machine's alone, and the match's scene stays under it.
- **A machine that joins gets the host's match scene**, as above.
- **The waiting room is in the match**: players who joined wait on the grid, and a round starts with a load of the
  race's scene from a `[Command]`, or in place with an event every object hears ([Starting over](#starting-over)).

```csharp
using UnityEngine.SceneManagement;

public class Lobby : MonoBehaviour
{
    const string Menu = "Lobby";

    // After the match's scene has loaded, on every start of the game
    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Show()
    {
        if (!SceneManager.GetSceneByName(Menu).isLoaded) SceneManager.LoadScene(Menu, LoadSceneMode.Additive);
    }

    public void Host()
    {
        Session.Open();
        Hide();
    }

    public void Join(string code)
    {
        Session.Join(code);
        Hide();
    }

    static void Hide() => SceneManager.UnloadSceneAsync(Menu);
}
```

## A player's setup and the scene it is in

`Events.PlayerJoined` is heard by the objects in the match as someone joins. A scene simulated code loads alone hears
it again for every player in the match, so its spawner gives each a body (see [scene-loads.md](scene-loads.md)). A
scene loaded beside the others doesn't: its objects find the players already there with `FindAll<Player>()`.

## Starting over

A restart loads the level again, as the engine does: every object of the scene is made again where the scene has it,
what was spawned in it goes, and each player joins the new scene, whose spawner gives them a body. The whole of it,
and the next level: [Restarting, the next level, and scenes beside each other](scene-loads.md).

`SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex)` in a `[Command]` or any simulated method. An
object kept with `DontDestroyOnLoad` stays.

A round that puts only some objects back can still do it in place: an event every object hears, and each one puts
itself back.

```csharp
public struct Restarted : IEvent { }

public class Crate : SimulatedIdentity
{
    public Vector3 home;

    [On<Events.EarlySpawned>] void Setup() => home = transform.position;

    [On<Restarted>] void Again()
    {
        transform.position = home;
        entity.Snap(); // shown there at once
    }
}
```

Whoever ends the round sends it to each one:

```csharp
foreach (var crate in FindAll<Crate>()) crate.entity.Send(new Restarted());
```

For an object with a dynamic `PurrRigidbody`, clear its velocities and move `rb.position` before calling
`entity.Snap()`:

```csharp
[On<Restarted>] void Respawn()
{
    rb.linearVelocity = Vector3.zero;
    rb.angularVelocity = Vector3.zero;
    rb.position = home;
    entity.Snap(); // shown there in the next frame, never at the old place first
}
```

In a method that calls `entity.Snap()`, itself or by a method it calls, what you write to `rb.position` or `rb.rotation` is the object's `transform`
too, at that line: no `transform.position = home;` beside it. Elsewhere the `transform` follows the body as the
physics next steps, so an object moved without a `Snap` glides there.

## Putting an object under another

Changing an object's parent works in simulated code as it does in the engine, for an object of the scene, a part of
one, or one the match spawned. The engine's hierarchy follows on every machine: the object is under its new parent,
moves with it, and is off while it is off.

```csharp
public class Hand : SimulatedIdentity
{
    public Crate held;

    [Command, WithOwnership]
    public void Take(Crate crate)
    {
        if (crate == null || held != null) return;
        held = crate;
        crate.transform.SetParent(transform, false);          // under the hand...
        crate.transform.localPosition = new Vector3(0, 1, 1); // ...here
    }

    [Command, WithOwnership]
    public void Drop()
    {
        if (held == null) return;
        held.transform.SetParent(null); // stays where it is in the world
        held = null;
    }
}
```

- **`SetParent(parent)` keeps the object's place in the world**, and **`SetParent(parent, false)` keeps its local
  place**, as in Unity. `transform.parent = parent` is the first.

- **The parent changes as the tick ends.** Code later in the same tick still finds the object under its old parent.
- **To set a local place with the parent, change the parent keeping the local place first.** Otherwise the local
  place is worked out from the world's as the tick ends, which would undo a local position or rotation written after
  it.

- **An object that isn't simulated counts as a parent too, as in your engine**: what is under it has its local place on it.
  The match has it where your scene does. Code outside the simulation that moves it changes nothing in the match, only what is
  seen of the objects on it.

- Writing `localPosition` or `localRotation` after `SetParent(parent)` is an error (PCS0589) at the `SetParent`.
- **Put back under the parent it had in the scene or the prefab**, the object is back where it was in Unity's
  hierarchy, under the same plain GameObjects and among the same siblings. So is one the match lets go of.
- **At the top of its scene, `transform.parent` is `null` and `transform.root` is the object itself.**
- `transform.parent` names a plain GameObject too. A script outside the simulation that turns it off or destroys it changes
  nothing in the match either.
- **Destroying a parent destroys what is under it.** Call `SetParent(null)` first for what should stay.
