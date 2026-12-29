<!-- Written by the framework's docs tool from its shared page visibility.md: edit that page and write it again, not this file. -->

# Hiding state from players

What a player's machine receives, a cheater can read. `Visibility` keeps an object, or one part of its data, from
being sent to the players who shouldn't have it: cards in a hand, a spy's intel, an enemy team's base. The server
leaves hidden state out of the data it sends. A guest can still calculate anything derived from public
state and shared simulation code. See [predicting without a secret](#predicting-without-a-secret).

First say who may see, with an `Audience`: everyone, nobody, one player, or a list of players. Then give it to what you
hide.

Publishing a component reveals every field in it. If you publish a score, keep the card that earned it
in a separate private component. Check what the points themselves reveal, too. A perfect score against
a public target can identify the card even when you never send its value.

The fixed codes below make it easy to check who receives a component. Anyone with the game can read
a constant. For a private value supplied during play, see [the card table](#audiences-of-several-players).

## One part of an object

```csharp
public struct SecretIntel : IComponent
{
    public int vaultCode;
}

public class SpyAgent : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Begin()
    {
        AddComponent(new SecretIntel { vaultCode = 7331 });
        var vis = new Visibility();
        vis.Set<SecretIntel>(Audience.Only(owner));      // only the owner receives the intel
        AddComponent(vis);
    }
}
```

The object itself is still seen by everyone: only that part is hidden. An `Audience` is `All`, `None`, `Only(player)`
or `From(players)`, and `Add`, `Remove` and `Contains` change and read one you made.

On `PlayerLeft`, remove the departing player from private audiences or destroy their private
objects. Otherwise the next player assigned that number could receive the previous player's hand.
To restore a hand on reconnect, first check the account as described in
[When a player number is reused](who-joins.md#when-a-player-number-is-reused).

### Reading a hidden component in a HUD

In plain C# or a `[View]`, ask the **entity** for a struct component. The component can disappear when
access changes, so clear the display when the lookup fails. Here `null` means hidden or absent. Zero
is a valid code.

```csharp
public class IntelHud : MonoBehaviour
{
    public SpyAgent agent;

    public int? VaultCode()
    {
        if (agent != null && agent.entity.TryGetComponent(out SecretIntel intel))
            return intel.vaultCode;
        return null;
    }
}
```

In a `[View]` on `SpyAgent`, write `entity.TryGetComponent(out SecretIntel intel)`. Without `entity.`,
`TryGetComponent` calls Unity in plain code and throws for a struct (PCS0611). The shorter form works
in simulated code. To list all visible rows, use `var rows = Match.FindAll<SecretIntel>();`.
Loop with `for (int i = 0; i < rows.Count; i++)` and match `rows.Entity(i)` to `agent.entity`
before reading `rows[i].vaultCode`.

## Whole objects, shared by a group

A group hides whole objects from everyone outside it. Many objects share one group, and changing who is in the group
changes it for all of them at once.

For objects already in the scene, have a manager create the group in `[On<Events.EarlySpawned>]` with
`clues = Visibility.CreateGroup(Audience.None);`. Give each clue a reference to the manager in the Inspector.
In the clue's `[On<Events.Spawned>]` method, call `AddComponent(new Visibility { group = manager.clues });`.
The manager can then reveal the existing clues together with `Visibility.Set`, just as for spawned clues below.

```csharp
using PurrNet;

public class Vault : SimulatedIdentity
{
    public VisibilityGroup clues;

    [On<Events.Spawned>]
    void Begin()
    {
        clues = Visibility.CreateGroup(Audience.None);            // nobody sees the clues yet
        Spawn(new VaultClue { code = 7331 }, new Visibility { group = clues });
    }

    [Command]
    public void Unlock([Sender] PlayerID sender = default) => Visibility.Set(clues, Audience.Only(sender));

    [Command]
    public void Lock([Sender] PlayerID sender = default) => Visibility.Set(clues, Audience.None);
}
```

Each clue hears it when this machine starts or stops receiving it, in a method marked `[On<T>, Local]`:

```csharp
using PurrNet;

public class VaultClue : SimulatedIdentity
{
    public int code;
    public AudioSource found;

    [On<Events.Shown>, Local] void Appear() => found.Play();    // this machine starts receiving it
    [On<Events.Hidden>, Local] void Vanish() => found.Stop();   // ...and stops
}
```

A part of an object can use a group too, in place of an `Audience`. Destroying a group
(`Visibility.DestroyGroup(group)`) leaves what still uses it hidden, never shown to everyone.

## Changing who sees

Change who may see whenever the match needs, from any simulated code: a command, an event, a tick.

```csharp
public partial class Dossier : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Begin()
    {
        AddComponent(new SecretIntel { vaultCode = 1234 });
        var vis = new Visibility();
        vis.Set<SecretIntel>(Audience.Only(owner));               // only its owner receives it
        AddComponent(vis);
    }

    [Command, WithOwnership]
    public void Share()
    {
        if (!TryGetComponent(out Visibility vis)) return;
        vis.Set<SecretIntel>(Audience.All);                       // everyone receives the intel from now on
    }
}
```

`TryGetComponent` names the object's own `Visibility`, and a change to it is a change in the match. This works for any
struct component of the object's own. In a helper that returns a value, put the change inside
`if (TryGetComponent(out Visibility vis)) { ... }` with no other condition or `else`. Only a bare
`return;` in a void method lets you use the early return shown above. A guard such as
`if (!TryGetComponent(out Visibility vis)) return false;` leaves a later write outside the block (PCS0511).

`var vis = GetComponent<Visibility>();` gives a copy instead, as a struct is in
C#: give it back with `AddComponent(vis)` once you have changed it.

A `ref Visibility` parameter in `[Simulate]` or `[On<T>]` changes it in place. Another object's
(`other.TryGetComponent(out Visibility vis)`) is a copy too: `other.Add(vis)` gives it back.

## Audiences of several players

An audience of some players is made from a list of them. An audience is a value: one you keep grows and shrinks with
`Add` and `Remove`, and after changing it you hand it back to the group or the part it is for, and the change reaches
the players on the next tick.

Each player secretly chooses one card from their own deck, then reveals it. Only seated players see
the table's cards. Spawn each seat with its player as owner. Call the choice command from the player's
UI, then the reveal command when they're ready. The server rejects a second choice.

The choice stays between the server and the player who makes it, because the
[command](commands.md#who-runs-a-command) that makes it uses a part the other guests can't see. They receive no
card value until reveal. The host can always read it. Keep the choice out of shared inputs and predicted
ticks, including spawn handlers. A guest can repeat a deal made from shared [random numbers](random.md).

```csharp
public struct Hand : IComponent
{
    public int Card;
}

public class Seat : SimulatedIdentity
{
    public bool Chosen;

    [Command, WithOwnership]
    public void Choose(int card)
    {
        if (Chosen || card < 1 || card > 52) return;
        Chosen = true;
        AddComponent(new Hand { Card = card });
        var vis = new Visibility();
        vis.Set<Hand>(Audience.Only(owner));           // the player in this seat alone
        AddComponent(vis);
    }

    [Command, WithOwnership]
    public void Reveal()
    {
        if (!TryGetComponent(out Visibility vis)) return;
        vis.Set<Hand>(Audience.All);                   // everyone sees the card
    }
}
```

The table, which deals the turns and shows its cards to whoever sat down:

```csharp
using System.Collections.Generic;
using PurrNet;

public class Table : SimulatedIdentity
{
    public List<PlayerID> seated = new List<PlayerID>();
    public int turn;                                   // whose turn: an index into seated
    public VisibilityGroup cards;

    [On<Events.Spawned>]
    void Open() => cards = Visibility.CreateGroup(Audience.None);

    [Command]
    public void SitDown([Sender] PlayerID sender = default)
    {
        if (seated.Contains(sender)) return;
        seated.Add(sender);
        Visibility.Set(cards, Audience.From(seated));  // the table's cards, for everyone seated
    }

    [Command]
    public void EndTurn([Sender] PlayerID sender = default)
    {
        if (seated.Count == 0 || seated[turn] != sender) return;   // only the player whose turn it is
        turn = (turn + 1) % seated.Count;
    }
}
```

A kept audience does the same a player at a time: made from the list once, a player who stands up is taken out of it
with `Remove` and one who sits down put in with `Add`, and the audience is handed back to the group after each change.
A command that changes who sees what [runs on the server alone](commands.md#who-runs-a-command), so nobody learns more
from it than the audience lets them.

## Predicting without a secret

A guest can run a join handler before receiving the server's correction. If that handler deals both
players' cards from shared inputs, the guest can create both hands locally, even when the server sends
only one. Filtering the HUD cannot make that deal private. Keep private decisions on the server: deal in a
[command](commands.md#who-runs-a-command) marked `[Secret]`, which runs only there. Another option is to place the
dealer in a group with no audience **before** guests join and deal only where the dealer is present. For
unpredictable outcomes, keep the source of the secret off the guest as well. A shared random sequence
can be reproduced locally.

A hidden component is absent from the match data sent to that client. Test for it before reading it. A missing reserve price doesn't
mean the reserve is zero. Keep the public auction clock running everywhere, calculate the sale where the
reserve exists, and announce the result on a [verified event](events.md).

Keep the presence check close to the work that needs the secret. For example, if only the hacker sees a laser
grid, skipping the whole tick when the grid is missing also skips the thief's public movement and timers.
Run those independently. Let the grid decide whether to raise the alarm and expose only the intended result.
Every public change that depends on a secret can cost a correction on a machine without it.

Code that waits runs on the machines of the players who can see its object, also for a guest who joins or sees the
object while it waits ([who runs code that waits](coroutines.md#who-runs-code-that-waits)).

In the network status, **repairs** counts corrections applied to a player's projection. One repair can cover
several ticks. **Ticks run again** (`againTicks` or `again_ticks`) counts prediction work repeated after
corrections or wrong guesses. Both can grow with zero **world resends** (replacement worlds) and zero
**resyncs** (recovery from a full-world hash mismatch). If one role repeats far more ticks, look for public
work behind a check for a component that role lacks.

A correction holds only what came out otherwise on that guest's machine, so a few repairs a second are usually small.
A lot coming into view at once can start a one-second stream of updates. At 30 Hz a guest can then count about 30
repairs during that second, even while standing still. The host shares the server's world and receives neither. In a
projected match, `resyncs` stays zero even if a repair fails and the server sends a replacement world. Check world
resends and whether the verified tick keeps advancing.

## What hiding costs on the network

Each machine runs the match itself, so what every player can see costs next to nothing to keep in sync, however many
objects move. What a guest's machine couldn't work out has to be sent:

| What | What a guest receives |
|---|---|
| An object that everyone sees moves, fights, dies | Nothing for the object itself |
| An object comes into view | The object, once |
| Something hidden changes something the guest sees | The changed object |
| A [command](commands.md#who-runs-a-command) a guest runs too | The command, as it was called |
| A command a guest doesn't run | What it changed, where the guest sees that |
| A player's [input](input.md) | The input, unless it works on something hidden (below) |
| Code that waits, on an object the guest sees | Nothing if the guest saw it start, or what it goes on with, once |
| An event sent to the whole match by an object the guest can't see | That tick's events |

Send an event to the object it is about rather than to the whole match. Only the players who see that object then
receive it. Keep the whole match for what everyone should hear, such as the end of a round. See
[events](events.md).

A guest isn't sent a player's input while something that player owns is hidden from the guest, and the code that reads
the input:

- runs on it
- changes it, or uses a hidden part of it
- changes who sees what

What the input moved is then corrected on that guest's machine, many times a second. Anything else a player owns can be
hidden at no such cost. So read the input on the objects everyone sees, and use a
[command](commands.md#who-runs-a-command) for what a player does to something hidden.

## Comparing hashes

Time travel hashes the world held on this machine at the shown tick. In a full-world match, compare the same
match and build after both peers have verified the chosen tick. Check that both actually show that tick.

With visibility, the server keeps private rules and each guest holds a projection. The network checks that
guest against the server's projection for that player. The host and guest can have different time travel
hashes even when everyone sees every object. Turning off hiding at runtime leaves the projection code in place.
Compare confirmed public results at the same tick and check each role's access separately. For a full-world
control, build both peers without visibility references.

## Testing a secret

Run the same match twice with the same public actions. For example, swap two private votes from
2 and 5 to 5 and 2. The public total stays 7. On an observer, record which fields are present,
their values and the HUD each frame from join through reveal. Compare the runs at the same game
steps. Check transient frames too. A predicted ballot with initial values can appear briefly.
Record its fields so you can tell whether they change with the private vote.

In a disposable build, deliberately show the observer one vote. The comparison should now fail
before reveal. This also checks that the test reads the field where a leak would occur.

## Good to know

- **The host sees everything.** A player who hosts runs the match on their machine, so it has every object (as does the
  editor's Play, playing alone). Test what is hidden with a second machine, and use a [dedicated server](network.md#dedicated-servers)
  where no player should hold the whole match. In a game where one side must not see the other (a seeker and
  hiders), the host shouldn't play on that side, or the match should run on a dedicated server, where no player is
  the host.
- **No host migration.** No player holds the whole world, so a game that hides state can't hand the match to another
  player when the host leaves ([When the host leaves](network.md#when-the-host-leaves)).
- **What a player can't see doesn't reach them any other way.** They don't receive the
  [commands](commands.md#who-runs-a-command) that use it, or the events and `View` lambdas of a hidden object.
