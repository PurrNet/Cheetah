---
title: Sharing simulation libraries
features: [shared-purr]
---

A single simulation library can supply the same rules to several games or engines. Add the library once
and use its types and functions in simulated code. The game compiles the library with your code. No
binding scripts are needed. You can keep writing the whole game in your usual language.

## Add a library

:::unity
Put loose `.purr` files anywhere under `Assets`. For a library in its own folder, list the folder in
`Assets/purr.packages`. Unity also finds named packages under `Assets` automatically.
:::
:::godot godot-csharp
Put loose `.purr` files under `res://`, outside hidden folders, `addons`, `bin` and `obj`. List separate
packages in `res://purr.packages`. A folder with its own `purr.packages` is a separate package.
:::
:::web
Put loose `.purr` files under the Vite project root, outside hidden folders, `node_modules`, `dist`,
`build` and the configured output. List separate packages in `purr.packages` at the project root.
A folder with its own `purr.packages` is a separate package.
:::
:::unreal
Put loose `.purr` files beside your C++, anywhere in a module's folder under `Source`. List separate packages in
`purr.packages`, beside the `.uproject`.
:::

For example, keep a `combat` folder beside the game projects. Its own `purr.packages` starts with
`package Combat`. In the game's manifest, add the path to the folder on a line by itself.
Paths start at the folder containing the manifest.

:::unity
Use `../../combat` from `Assets/purr.packages`.
:::
:::godot godot-csharp web unreal
Use `../combat` from the project root.
:::

Include only packages you trust. Packages can include native code. A library can list dependencies of
its own. You only need to list the library your game uses directly.

## Use the shared rules

Suppose `Combat` provides a `Stats` value with `health` and `armor` fields, a `CreateStats` function and
a `CalculateDamage` function. A simulated method can create a fighter's stats and apply a hit like this.

```csharp unity fragment
// At the top of the file
using PurrNet.Cheetah.Game.Combat;

// In a simulated method
Stats stats = Combat.CreateStats(100);
stats.health -= Combat.CalculateDamage(10, stats.armor);
```

```gdscript godot fragment
var stats: Combat.Stats

#@simulate
func _tick(_delta: float) -> void:
    stats = Combat.create_stats(100)
    stats.health -= Combat.calculate_damage(10, stats.armor)
```

```csharp godot-csharp fragment
// At the top of the file
using PurrNet.Cheetah.Game.Combat;

// In a simulated method
Stats stats = Combat.CreateStats(100);
stats.health -= Combat.CalculateDamage(10, stats.armor);
```

```ts web fragment
stats: Combat.Stats = new Combat.Stats();

@simulate tick() {
    this.stats = Combat.createStats(100);
    this.stats.health -= Combat.calculateDamage(10, this.stats.armor);
}
```

```cpp unreal fragment
// At the top of the file
#include "Combat.purr.h"

// In a simulated method
FCombatStats Stats = Combat::CreateStats(100);
Stats.health -= Combat::CalculateDamage(10, Stats.armor);
```

:::unreal
In Blueprint the library's structs and enums are types like any other, and each function is a node under the library's name. Its
fields and functions keep the names the library gives them.
:::

Call these helpers from simulation code. Views can read the results. For a library that travels between
engines, use named namespaces, structs with plain fields, enums, components, events, commands and free functions
taking values.
Fields and parameters can be numbers, booleans, text, vectors, quaternions, players, your own structs and enums, and
lists and maps of those. A parameter can have a default, which a call may leave out. A namespace can be in another,
as `Combat.Rules`. Give functions unique names even after casing changes. Keep the library independent of the host
game so its declarations can be generated before the game compiles.

:::unity web
Only what's in a namespace is shared.
:::
:::godot godot-csharp unreal
Only what's in a namespace is shared, apart from components, which all are.
:::
If your language can't use something in a library, the rest still works.
The line that uses it gets an error that says why and what to change.

:::unity
## Put a component on a GameObject

A library's component goes on any GameObject. Press **Add Component** and look under **PurrNet Cheetah**: `Player` in the
namespace `Duel` is in **Duel > Player**. Its fields are in the Inspector, starting at the library's defaults, and a
`MonoBehaviour` can read them:

```csharp unity fragment
using PurrNet.Cheetah.Authoring.Duel;
using UnityEngine;

public class HealthLabel : MonoBehaviour
{
    public Player target;

    void OnGUI() => GUILayout.Label($"{target.health}");
}
```
:::
:::web
## Use a component on the page

A library's component is a class on the page. `sim.entities` has every one in the match:

```ts web fragment
const player = sim.entities(Duel.Player).find(p => p.isOwner);
healthLabel.textContent = `${player?.health}`;
```

Each has `entity`, `alive`, `owner`, `isOwner`, `position` and `rotation` too.
:::
:::godot godot-csharp
## Put a component on a node

A library's component can go on any `Node3D` or `Node2D` in your scenes, with no script on that node. Select the node, choose
**Add Child Node** and pick the component. `Player` in the namespace `Duel` is listed as `DuelPlayer`. Its fields are in the
Inspector, starting at the library's defaults.
:::
:::godot-csharp
A new component is listed once you build the C# project.

In C#, use it like a simulated class of your own, and drag the node in:

```csharp godot-csharp fragment
using Godot;
using PurrNet.Cheetah.Game.Duel;

public partial class HealthLabel : Label
{
    [Export] public DuelPlayer Target;

    public override void _Process(double delta) => Text = $"{Target.health}";
}
```

Simulated code can also change its fields, look for every one with `FindAll<DuelPlayer>()`, and pass it to the library's
functions. A function that takes a `mut` component changes the node's values in place.

Your class can extend `DuelPlayer` to add to it.
:::
:::godot
In a script, name it `Duel.Player` and drag the node in:

```gdscript godot fragment
extends Label

@export var target: Duel.Player

func _process(_delta: float) -> void:
    text = "%d" % target.health
```

Simulated code can also change its fields, look for every one with `Simulated.find_all(Duel.Player)`, and pass it to the
library's functions. A function that takes a `mut` component changes the node's values in place.

Your script can extend `DuelPlayer` to add to it.
:::
:::godot godot-csharp
Cheetah writes each component's script to `res://purr.generated`. Commit that folder, because your scenes use it.
:::
:::unreal
## Give an Actor a component

A library's component can go on any simulated Actor, in its Blueprint or in the level. Press **Add** and pick the component.
`Player` in the namespace `Duel` is listed as **Duel Player**. Its fields are in Details, starting at the library's defaults.

In C++, use it like a simulated component of your own:

```cpp unreal fragment
#include "Duel.purr.h"

UCLASS()
class ADuelist : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ADuelist() { Player = CreateDefaultSubobject<UDuelPlayer>(TEXT("Player")); }

	UPROPERTY(VisibleAnywhere) UDuelPlayer* Player;

	SIMULATE() void Rest()
	{
		if (Player->health < 100) Duel::Heal(Player, 1);
	}
};
```

Simulated code can also look for every one with `Match::FindAll<UDuelPlayer>()`. A function that takes a `mut` component changes
the Actor's values in place.

Your class can derive from `UDuelPlayer` to add to it.

A component in no namespace, such as `Spin`, is `USpin` in a header of its own, `Spin.purr.h`. If Unreal already has a class with
the same name, yours gets `Purr` in front: `Player` is `UPurrPlayer`.
:::

## Hear events and send commands

A library's events and commands work like your own. Suppose `Duel` has the component `Player`, a `Hit` event that's sent to
a player, a `RoundOver` event for the whole match, and a `Heal` command for the player's owner:

```csharp unity fragment
using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring.Duel;
using UnityEngine;

public class Hud : MonoBehaviour
{
    public Player target;

    void OnEnable()
    {
        target.Subscribe<Hit>(Flash);                                // what is sent to target
        PurrEvents.Subscribe<RoundOver>(ShowBanner, verified: true); // the whole match's
    }

    void OnDisable()
    {
        target.Unsubscribe<Hit>(Flash);
        PurrEvents.Unsubscribe<RoundOver>(ShowBanner, verified: true);
    }

    public void OnHealClicked() => target.Heal(20);                  // asks the match

    void Flash(Hit hit) { }
    void ShowBanner(RoundOver round) { }
}
```

```gdscript godot fragment
extends Control

@export var target: Duel.Player


func _ready() -> void:
	Simulated.local(target.hit, _flash)             # what is sent to target
	Simulated.verified(Duel.round_over, _banner)    # the whole match's


func _on_heal_pressed() -> void:
	Simulated.send_command(target.heal, [20])       # asks the match


func _flash(_damage: int) -> void:
	pass


func _banner(_number: int) -> void:
	pass
```

```csharp godot-csharp fragment
using Godot;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Duel;

public partial class Hud : Control
{
    [Export] public DuelPlayer Target;

    public override void _EnterTree()
    {
        Target.Subscribe<Hit>(Flash);                                // what is sent to Target
        PurrEvents.Subscribe<RoundOver>(ShowBanner, verified: true); // the whole match's
    }

    public override void _ExitTree()
    {
        Target.Unsubscribe<Hit>(Flash);
        PurrEvents.Unsubscribe<RoundOver>(ShowBanner, verified: true);
    }

    public void OnHealClicked() => Target.Heal(20);                  // asks the match

    void Flash(Hit hit) { }
    void ShowBanner(RoundOver round) { }
}
```

```ts web fragment
sim.on(Duel.Hit, (hit, target) => flash(target, hit.damage));                   // each one, with what it was sent to
sim.on(Duel.RoundOver, round => showBanner(round.number), { verified: true });
healButton.onclick = () => player?.heal(20);                                    // asks the match
```

```cpp unreal fragment
#include "Duel.purr.h"

UCLASS()
class ADuelist : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ADuelist() { Player = CreateDefaultSubobject<UDuelPlayer>(TEXT("Player")); }

	UPROPERTY(VisibleAnywhere) UDuelPlayer* Player;

	ON(DuelHit, Local) UFUNCTION() void Flash(const FDuelHit& Hit) {}                          // what is sent to this Actor
	ON(DuelRoundOver, Local, Verified) UFUNCTION() void ShowBanner(const FDuelRoundOver& Round) {} // the whole match's

	UFUNCTION() void OnHealClicked() { Player->SendCommand<&UDuelPlayer::Heal>(20); }           // asks the match
};
```

:::unreal
In a Blueprint, the events are **On Duel Hit** and **On Duel Round Over**, and **Heal** is a node of the component.
:::

A command that runs on a component is a method of it, and any other is a function of its namespace. Simulated code can send
the events too. See [Commands and ownership](commands.md) and [Events](events.md).

## Get completions and errors

:::unity
Let Unity generate the declarations before adding callers. Keep **Build while editing** enabled for
external saves. If a clean checkout already has callers and lacks the generated package, run
`purr unity Assets -o Library/Purr --assets Assets --dev` from the project folder before opening Unity.
:::
:::godot godot-csharp
Open the project with the Cheetah plugin enabled and the compiler available. Keep the editor open while
editing libraries. On a build machine, import the project first with `godot --headless --import`.
:::
:::godot-csharp
Complete that import before the first `dotnet build` so the project has `PurrShared.g.cs`.
:::
:::web
Run Vite or the dedicated server builder before running standalone `tsc`. Keep the Vite dev server
running for edits. It updates `src/purr.generated.d.ts` for your editor.
:::
:::unreal
The plugin writes a header for each namespace, `Combat.purr.h`, as you save the library or open the editor, and again before Unreal's own
build. Commit these headers with the project. New types reach your C++ by Live Coding or a build, as from any new header. On a
machine with no editor, run `purr unreal --shared <project folder>` before building.
:::

Save the library to refresh the names your editor offers. Renaming a function leaves the old call in
place so you can see which lines need updating. Allow time for compilation and indexing. If a completion
list is already open, typing another character can refresh it. If the library has an error, fix that
first. Your editor may still show the last valid declarations until the library compiles again.
