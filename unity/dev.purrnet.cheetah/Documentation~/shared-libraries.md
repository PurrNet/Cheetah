<!-- Written by the framework's docs tool from its shared page shared-libraries.md: edit that page and write it again, not this file. -->

# Sharing simulation libraries

A single simulation library can supply the same rules to several games or engines. Add the library once
and use its types and functions in simulated code. The game compiles the library with your code. No
binding scripts are needed. You can keep writing the whole game in your usual language.

## Add a library

Put loose `.purr` files anywhere under `Assets`. For a library in its own folder, list the folder in
`Assets/purr.packages`. Unity also finds named packages under `Assets` automatically.

For example, keep a `combat` folder beside the game projects. Its own `purr.packages` starts with
`package Combat`. In the game's manifest, add the path to the folder on a line by itself.
Paths start at the folder containing the manifest.

Use `../../combat` from `Assets/purr.packages`.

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

Only what's in a namespace is shared.
If your language can't use something in a library, the rest still works.
The line that uses it gets an error that says why and what to change.

## Put a component on a GameObject

A library's component goes on any GameObject. Press **Add Component** and look under **PurrNet Cheetah**: `Player` in the
namespace `Duel` is in **Duel > Player**. Its fields are in the Inspector, starting at the library's defaults, and a
`MonoBehaviour` can read them:

```csharp
using PurrNet.Cheetah.Authoring.Duel;
using UnityEngine;

public class HealthLabel : MonoBehaviour
{
    public Player target;

    void OnGUI() => GUILayout.Label($"{target.health}");
}
```

## Hear events and send commands

A library's events and commands work like your own. Suppose `Duel` has the component `Player`, a `Hit` event that's sent to
a player, a `RoundOver` event for the whole match, and a `Heal` command for the player's owner:

```csharp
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

A command that runs on a component is a method of it, and any other is a function of its namespace. Simulated code can send
the events too. See [Commands and ownership](commands.md) and [Events](events.md).

## Get completions and errors

Let Unity generate the declarations before adding callers. Keep **Build while editing** enabled for
external saves. If a clean checkout already has callers and lacks the generated package, run
`purr unity Assets -o Library/Purr --assets Assets --dev` from the project folder before opening Unity.

Save the library to refresh the names your editor offers. Renaming a function leaves the old call in
place so you can see which lines need updating. Allow time for compilation and indexing. If a completion
list is already open, typing another character can refresh it. If the library has an error, fix that
first. Your editor may still show the last valid declarations until the library compiles again.
