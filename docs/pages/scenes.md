---
title: Which scenes a match plays
features: [scene-authoring]
---

A scene with simulated objects in it is one of the match's scenes: every machine has the same ones loaded, and their
simulated objects are the match's, placed as the scene places them, with the values you gave them in the Inspector.

:::unity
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

```csharp unity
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

```csharp unity project=menu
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
:::

:::godot godot-csharp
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
:::

:::godot godot-csharp
- A `SimulatedComponent` child of a simulated node adds its fields to that node's entity, in the main scene and in a
  scene code instantiates.
:::

:::godot godot-csharp
## A menu before the match

**A standalone menu.** Set a plain menu with no simulated nodes as the main scene. Use a plain root
for each gameplay level and put the simulated nodes under it. The build finds these levels in the project.
The menu ignores the testing start flags. Pass the level path to the session call, so the menu stays
visible until you enter the match. A guest follows the host's level. Without a path, a menu starts the first
gameplay level in the build. Standalone dedicated servers start that first level.

```gdscript godot file=menu.gd project=menu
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

```csharp godot-csharp file=Menu.cs project=menu
public partial class Menu : Control
{
    public void Play() => Session.Start(scene: "res://arena.tscn");

    public async void Host()
    {
        var result = await Session.OpenAsync(scene: "res://arena.tscn");
        if (!result.Ok) GD.Print(result.Message);
    }

    public async void Join(string code)
    {
        var result = await Session.JoinAsync(code, scene: "res://arena.tscn");
        if (!result.Ok) GD.Print(result.Message);
    }
}
```

To return to the menu, leave the match and load the menu with Godot's scene tree.

**A menu over the level.** The level is the main scene, and the menu is a `CanvasLayer` in it with a plain script. Clear the
[start flags](network.md#what-starts-a-match), so no match runs under the menu until it starts one. A join can still fail
after the call, and leaves this machine in no match: show the menu again
([why it failed](who-joins.md#show-why-a-join-failed)).

```gdscript godot file=title_menu.gd project=over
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

```csharp godot-csharp file=TitleMenu.cs project=over
public partial class TitleMenu : CanvasLayer
{
    public override void _EnterTree() => Session.Disconnected += Gone;
    public override void _ExitTree() => Session.Disconnected -= Gone;

    public void Play()
    {
        if (Session.Start()) Hide();     // a match of this machine's own
    }

    public void Host()
    {
        if (Session.Open()) Hide();      // others can join with Session.Room's code
    }

    public void Join(string code)
    {
        if (Session.Join(code)) Hide();  // the host's match
    }

    void Gone(DisconnectReason reason, string message) => Show();   // left, kicked or not let in: in no match now
}
```

**A lobby everyone leaves together.** The lobby is the main scene, and a simulated node in it has a command that changes
to the level. The level then opens for every player at one tick, and its spawner gives each a body:

```gdscript godot file=lobby.gd project=lobby
class_name Lobby
extends SimulatedIdentity


#@command @sender
func play(_sender: int) -> void:
	get_tree().change_scene_to_file("res://arena.tscn")
```

```csharp godot-csharp file=Lobby.cs project=lobby
public partial class Lobby : SimulatedIdentity
{
    [Command]
    public void Play([Sender] PlayerID sender = default) => GetTree().ChangeSceneToFile("res://arena.tscn");
}
```
:::

:::godot
A plain button in the lobby sends it: `Simulated.send_command(lobby.play, [])`.
:::

:::godot-csharp
A plain button in the lobby calls it: `lobby.Play()`.
:::

:::unreal
- **The level you press Play in** is the match's, once [something starts it](network.md#what-starts-a-match): its simulated
  Actors, and its plain collision (static meshes, brushes, a Landscape), which needs no class of yours. Press Play in any
  level that has a simulated Actor.
- **An Actor a simulated one points at** comes with them, whatever its class: a Target Point or a mesh set in a `UPROPERTY`
  that simulated code reads ([Scripts](scripts.md#the-matchs-and-this-machines)). What's attached to it goes with it, collision and all.
- **A packaged game**'s match has the level it opens. A level with no simulated Actor (a menu) has no match: it starts with
  the level the menu opens. See [A menu before the match](#a-menu-before-the-match).
- **A level simulated code opens** (`UGameplayStatics::OpenLevel`) is the match's: opened on every machine at one tick, and
  the match goes on ([Restarting, the next level, and scenes beside each other](scene-loads.md)).
- **What simulated code spawns** (a `TSubclassOf` set in Details) is read too: a Blueprint's values are its Details, and
  its components come with it (see [Spawning](spawning.md)).
- **A World Partition** is in the match whole, whichever regions you have loaded in the editor and whatever streams in as
  you play. Simulated Actors in it are always loaded (**Is Spatially Loaded** is off), and one on a Data Layer that isn't
  activated as the level opens is left out, which a warning says: spawn that one with `Match::Spawn` instead.
- **Level Instances** hold simulated Actors as any level does, and one level shown twice has two of each.

## A menu before the match

A game can open in a menu, a level with no simulated Actor. To play alone, start a match and open a level as in any Unreal
game: the match starts with that level. To play with others, name the level as you open or join a match:

```cpp unreal file=TitleWidget.h project=title
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "PurrMatch.h"
#include "TitleWidget.generated.h"

UCLASS()
class UTitleWidget : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> Line;

	UPurrMatch* Match() const { return GetGameInstance()->GetSubsystem<UPurrMatch>(); }

	FPurrSessionDone Say()
	{
		return FPurrSessionDone::CreateWeakLambda(this, [this](const FPurrSessionResult& Result)
		{
			if (!Result.bOk) Line->SetText(FText::FromString(Result.Message));
		});
	}

public:
	UFUNCTION(BlueprintCallable) void Play()                                                            // a match of this machine's own
	{
		Match()->Start();
		UGameplayStatics::OpenLevel(this, TEXT("Race"));
	}
	UFUNCTION(BlueprintCallable) void Host() { Match()->Open(TEXT("Race"), Say()); }                    // others can join
	UFUNCTION(BlueprintCallable) void Join(const FString& Code) { Match()->Join(Code, TEXT("Race"), Say()); }    // the host's match
};
```

In Blueprint, set the **Level** pin of **Join Match**, **Open Match** or **Connect To Match**.

- **Opening a level starts no match by itself**, unless the [start flags](network.md#what-starts-a-match) name this game. A call
  like the ones above comes before them, so the menu decides.
- **The menu stays until this machine is in the match.** Then the level opens. If it fails, the player is still in the menu,
  and `Message` says why ([Know how a join went](network.md#know-how-a-join-went)).
- **Without a level**, open it yourself on the next line: `Match()->Join(Code)`, then `UGameplayStatics::OpenLevel(this,
  TEXT("Race"))`. The call waits for the level, and the match starts there, already joined. If joining fails, the player is in
  the level by then. `Leave` takes the call back.
- **To go back to the menu**, leave the match, then open it: `Match()->Leave()`, then `OpenLevel`.
:::

## Starting over

A restart loads the level again, as the engine does: every object of the scene is made again where the scene has it,
what was spawned in it goes, and each player joins the new scene, whose spawner gives them a body. The whole of it,
and the next level: [Restarting, the next level, and scenes beside each other](scene-loads.md).

:::unity
`SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex)` in a `[Command]` or any simulated method. An
object kept with `DontDestroyOnLoad` stays.
:::

:::godot
`get_tree().reload_current_scene()` in a `#@command` or any simulated function.
:::

:::godot-csharp
`GetTree().ReloadCurrentScene()` in a `[Command]` or any simulated method.
:::

:::unreal
`UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)))` in a `COMMAND` or any simulated
method. An Actor kept with `Match::Keep` stays.
:::

A round that puts only some objects back can still do it in place: an event every object hears, and each one puts
itself back.

```csharp unity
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

```gdscript godot file=crate.gd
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

```csharp godot-csharp file=Crate.cs
public struct Restarted : IEvent { }

public partial class Crate : SimulatedIdentity
{
    public Vector3 Home;

    [On<Events.EarlySpawned>] void Setup() => Home = Position;

    [On<Restarted>] void Again()
    {
        Position = Home;
        Entity.Snap(); // shown there at once
    }
}
```

```cpp unreal
USTRUCT()
struct FRestarted : public FMatchEvent
{
	GENERATED_BODY()
};

UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Home = FVector::ZeroVector;

	ON(EarlySpawned) void Setup() { Home = GetActorLocation(); }

	ON(Restarted) void Again()
	{
		TeleportTo(Home, GetActorRotation());   // shown there at once
	}
};
```

Whoever ends the round sends it to each one:

```csharp unity fragment
foreach (var crate in FindAll<Crate>()) crate.entity.Send(new Restarted());
```

```gdscript godot fragment
for crate in Simulated.find_all(Crate):
	crate.restarted.emit()
```

```csharp godot-csharp fragment
foreach (var crate in FindAll<Crate>()) crate.Send(new Restarted());
```

```cpp unreal fragment
for (ACrate* Crate : Match::FindAll<ACrate>()) Crate->Send(FRestarted{});
```

:::unity
For an object with a dynamic `PurrRigidbody`, clear its velocities and move `rb.position` before calling
`entity.Snap()`:

```csharp unity fragment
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
:::

:::unreal
For an Actor with a **Purr Body** that simulates, stop it as it's put back, by `Body->SetPhysicsLinearVelocity(FVector::ZeroVector)`
and `Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector)`. `TeleportTo` and a move with
`ETeleportType::TeleportPhysics` show it there in the next frame, never at the old place first. A plain
`SetActorLocation` glides there.
:::

## Putting an object under another

Changing an object's parent works in simulated code as it does in the engine, for an object of the scene, a part of
one, or one the match spawned. The engine's hierarchy follows on every machine: the object is under its new parent,
moves with it, and is off while it is off.

```csharp unity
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

```gdscript godot file=hand.gd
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

```csharp godot-csharp file=Hand.cs
public partial class Hand : SimulatedIdentity
{
    public Crate Held;

    [Command, WithOwnership]
    public void Take(Crate crate)
    {
        if (crate == null || Held != null) return;
        Held = crate;
        crate.Reparent(this, false);              // under the hand...
        crate.Position = new Vector3(0, 1, 1);    // ...here
    }

    [Command, WithOwnership]
    public void Drop()
    {
        if (Held == null) return;
        Held.Reparent(null); // stays where it is in the world
        Held = null;
    }
}
```

```cpp unreal
UCLASS()
class AHand : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ACrate> Held;

	COMMAND(WithOwnership) void Take(ACrate* Crate)
	{
		if (!Crate || Held) return;
		Held = Crate;
		Crate->AttachToActor(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);   // on the hand...
		Crate->SetActorRelativeLocation(FVector(100, 0, 100));                                  // ...here
	}

	COMMAND(WithOwnership) void Drop()
	{
		if (!Held) return;
		Held->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);   // stays where it is in the level
		Held = nullptr;
	}
};
```

:::unity
- **`SetParent(parent)` keeps the object's place in the world**, and **`SetParent(parent, false)` keeps its local
  place**, as in Unity. `transform.parent = parent` is the first.
:::

:::godot
- **`reparent(parent)` keeps the node's place in the world**, and **`reparent(parent, false)` keeps its local
  place**, as in Godot. `get_parent()`, `get_child_count()` and `get_child(i)` read the hierarchy.
:::

:::godot-csharp
- **`Reparent(parent)` keeps the node's place in the world**, and **`Reparent(parent, false)` keeps its local
  place**, as in Godot. `parent.AddChild(node)` moves a node under `parent`, and `GetParent()` reads where it is.
:::

:::unreal
- **`KeepWorldTransform` keeps the Actor's place in the level**, **`KeepRelativeTransform` takes its place for one on the
  parent**, and the two `SnapToTarget` rules put it at the parent's own, as in Unreal. `GetAttachParentActor()`,
  `GetAttachedActors(Found)` and `IsAttachedTo(Other)` read the hierarchy.
- An Actor attached in the level's Outliner starts the match so. A socket's or a bone's name is refused: the match has no
  sockets, so set the place with `SetActorRelativeLocation`, or attach the mesh alone, in `Tick`.
:::

- **The parent changes as the tick ends.** Code later in the same tick still finds the object under its old parent.
- **To set a local place with the parent, change the parent keeping the local place first.** Otherwise the local
  place is worked out from the world's as the tick ends, which would undo a local position or rotation written after
  it.

:::unity godot godot-csharp unreal
- **An object that isn't simulated counts as a parent too, as in your engine**: what is under it has its local place on it.
  The match has it where your scene does. Code outside the simulation that moves it changes nothing in the match, only what is
  seen of the objects on it.
:::

:::unity
- Writing `localPosition` or `localRotation` after `SetParent(parent)` is an error (PCS0589) at the `SetParent`.
- **Put back under the parent it had in the scene or the prefab**, the object is back where it was in Unity's
  hierarchy, under the same plain GameObjects and among the same siblings. So is one the match lets go of.
- **At the top of its scene, `transform.parent` is `null` and `transform.root` is the object itself.**
- `transform.parent` names a plain GameObject too. A script outside the simulation that turns it off or destroys it changes
  nothing in the match either.
- **Destroying a parent destroys what is under it.** Call `SetParent(null)` first for what should stay.
:::

:::godot-csharp
- Writing `Position` or `Quaternion` after `Reparent(parent)` is an error (PCS0589) at the `Reparent`.
:::

:::godot
- `get_parent()` gives the nearest simulated node above, past any that isn't, and `null` where there is none.
:::

:::godot-csharp
- `GetParent()` gives the nearest simulated node above, past any that isn't, and `null` where there is none.
:::

:::godot godot-csharp
- A physics body can't be put under another node. One that's under it in the scene
  [goes with it](physics.md#a-body-under-a-node-that-moves).
:::

:::unreal
- `GetAttachParentActor()` gives the nearest simulated Actor above, past any that isn't, and null where there is none. An Actor
  that isn't simulated is in the match, and is given, where a `UPROPERTY` that simulated code reads points at it.
- `SetActorRelativeLocation` after an attach with `KeepWorldTransform`, and `SetActorLocation` after one of the others, is an
  error (PUE0010) at that line.
- **Destroying a parent leaves what is on it where it is**, as in Unreal. Destroy those too for what should go with it.
:::
