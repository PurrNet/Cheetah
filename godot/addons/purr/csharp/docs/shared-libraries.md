<!-- Written by the framework's docs tool from its shared page shared-libraries.md: edit that page and write it again, not this file. -->

# Sharing simulation libraries

A single simulation library can supply the same rules to several games or engines. Add the library once
and use its types and functions in simulated code. The game compiles the library with your code. No
binding scripts are needed. You can keep writing the whole game in your usual language.

## Add a library

Put loose `.purr` files under `res://`, outside hidden folders, `addons`, `bin` and `obj`. List separate
packages in `res://purr.packages`. A folder with its own `purr.packages` is a separate package.

For example, keep a `combat` folder beside the game projects. Its own `purr.packages` starts with
`package Combat`. In the game's manifest, add the path to the folder on a line by itself.
Paths start at the folder containing the manifest.

Use `../combat` from the project root.

Include only packages you trust. Packages can include native code. A library can list dependencies of
its own. You only need to list the library your game uses directly.

## Use the shared rules

Suppose `Combat` provides a `Stats` value with `health` and `armor` fields, a `CreateStats` function and
a `CalculateDamage` function. A simulated method can create a fighter's stats and apply a hit like this.

```csharp
// At the top of the file
using PurrNet.Cheetah.Game.Combat;

// In a simulated method
Stats stats = Combat.CreateStats(100);
stats.health -= Combat.CalculateDamage(10, stats.armor);
```

Call these helpers from simulation code. Views can read the results. For a library that travels between
engines, use named namespaces, structs with plain fields, enums, components, events, commands and free functions
taking values.
Fields and parameters can be numbers, booleans, text, vectors, quaternions, players, your own structs and enums, and
lists and maps of those. A parameter can have a default, which a call may leave out. A namespace can be in another,
as `Combat.Rules`. Give functions unique names even after casing changes. Keep the library independent of the host
game so its declarations can be generated before the game compiles.

Only what's in a namespace is shared, apart from components, which all are.
If your language can't use something in a library, the rest still works.
The line that uses it gets an error that says why and what to change.

## Put a component on a node

A library's component can go on any `Node3D` or `Node2D` in your scenes, with no script on that node. Select the node, choose
**Add Child Node** and pick the component. `Player` in the namespace `Duel` is listed as `DuelPlayer`. Its fields are in the
Inspector, starting at the library's defaults.
A new component is listed once you build the C# project.

In C#, use it like a simulated class of your own, and drag the node in:

```csharp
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
Cheetah writes each component's script to `res://purr.generated`. Commit that folder, because your scenes use it.

## Hear events and send commands

A library's events and commands work like your own. Suppose `Duel` has the component `Player`, a `Hit` event that's sent to
a player, a `RoundOver` event for the whole match, and a `Heal` command for the player's owner:

```csharp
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

A command that runs on a component is a method of it, and any other is a function of its namespace. Simulated code can send
the events too. See [Commands and ownership](commands.md) and [Events](events.md).

## Get completions and errors

Open the project with the Cheetah plugin enabled and the compiler available. Keep the editor open while
editing libraries. On a build machine, import the project first with `godot --headless --import`.
Complete that import before the first `dotnet build` so the project has `PurrShared.g.cs`.

Save the library to refresh the names your editor offers. Renaming a function leaves the old call in
place so you can see which lines need updating. Allow time for compilation and indexing. If a completion
list is already open, typing another character can refresh it. If the library has an error, fix that
first. Your editor may still show the last valid declarations until the library compiles again.
