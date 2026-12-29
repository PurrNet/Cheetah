---
title: Hiding state from players
features: []
---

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

```csharp unity project=spy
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

```gdscript godot file=spy_agent.gd project=spy_spawn
class_name SpyAgent
extends SimulatedIdentity

var vault_code := 7331
```

```csharp godot-csharp file=SpyAgent.cs project=spy
public struct SecretIntel : IComponent
{
    public int VaultCode;
}

public partial class SpyAgent : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Begin()
    {
        AddComponent(new SecretIntel { VaultCode = 7331 });
        var vis = new Visibility();
        vis.Set<SecretIntel>(Audience.Only(OwnerId));    // only the owner receives the intel
        AddComponent(vis);
    }
}
```

```ts web file=spy.ts project=spy
import { Audience, Events, on, Simulated, Visibility, type i32 } from "@purrnet/cheetah";

export class SpyAgent extends Simulated {
    vaultCode: i32 = 7331;

    @on(Events.Spawned)
    begin() {
        Visibility.setComponent(this, SpyAgent, Audience.only(this.owner));   // only the owner receives this class's data
    }
}
```

```cpp unreal project=spy
UCLASS()
class USecretIntel : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 VaultCode = 0;
};

UCLASS()
class ASpyAgent : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<USecretIntel> Intel;

	ASpyAgent()
	{
		Intel = CreateDefaultSubobject<USecretIntel>(TEXT("Intel"));
	}

	ON(Spawned) void Begin()
	{
		Visibility::Set<USecretIntel>(this, FAudience::Only(OwnerId));   // only the owner receives the intel
		Intel->VaultCode = 7331;
	}
};
```

The object itself is still seen by everyone: only that part is hidden. An `Audience` is `All`, `None`, `Only(player)`
or `From(players)`, and `Add`, `Remove` and `Contains` change and read one you made.

On `PlayerLeft`, remove the departing player from private audiences or destroy their private
objects. Otherwise the next player assigned that number could receive the previous player's hand.
To restore a hand on reconnect, first check the account as described in
[When a player number is reused](who-joins.md#when-a-player-number-is-reused).

:::unity
### Reading a hidden component in a HUD

In plain C# or a `[View]`, ask the **entity** for a struct component. The component can disappear when
access changes, so clear the display when the lookup fails. Here `null` means hidden or absent. Zero
is a valid code.

```csharp unity project=spy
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
:::

:::godot
In GDScript they are `Audience.all`, `Audience.none`, `Audience.only(player)` and `Audience.from(players)`, with `add`,
`remove` and `contains`. `Visibility.reset_component(agent, SpyAgent)` clears the script's rule. The node's group still applies.

You can call `Visibility.set_group(lot, group)` before `add_child(lot)`. For individual components,
call `Visibility.set_component` or `Visibility.reset_component` in the new node's `spawned` handler.
It runs before the first update goes to players. For example, a lot can hide its weight with
`Visibility.set_component(self, Weight, Audience.none)`. A separate system can use the spawned
node as the first argument, as in `SpyVisibility` below. Set the rule here, but leave private
values unset until the server deals them. See [Secrets at spawn](#secrets-at-spawn).

For a HUD, connect to `Purr.frame_shown` and check each entry in `packet.entities`. For example,
on a public auction lot with separate price and cost components, `row.components.has("AskPrice")`
tells you whether to display `row.components["AskPrice"]["coins"]` this frame. Check
`row.components.has("BaseCost")` separately. Read text from the same row. If `AskPrice` has a
`String` field named `note`, `row.components["AskPrice"]["note"]` gives you its current text.
For an `Array[int]` field named `readers`, `row.components["AskPrice"]["readers"]` gives you a
`PackedInt32Array` of the current elements, including any trailing zeros. An empty array still
belongs to a visible component. Clear the display when its component or the whole entity is absent.
Other list types and maps still expose raw handles in these rows. Comparing those handles
cannot tell you whether the contents changed.

`Simulated.find_all(AskPrice)` can still find the scene node when the price is hidden. The node
can hold its initial value or the last price the player saw before losing access. Revoking access
stops future updates. It cannot erase information already delivered.

Save `SpyVisibility` in its own script. It runs for each spy when it spawns. You don't need to attach it
to a node.

```gdscript godot file=spy_visibility.gd project=spy_spawn
class_name SpyVisibility
extends SimulatedSystem


#@on(SpyAgent.spawned)
static func _hide(agent: SpyAgent) -> void:
	Visibility.set_component(agent, SpyAgent, Audience.only(agent.owner_id))
```

```tscn godot support project=spy_spawn file=spy_agent.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://spy_agent.gd" id="1"]

[node name="SpyAgent" type="Node3D"]
script = ExtResource("1")
```

Keeping the class argument outside `SpyAgent` avoids a [Godot 4.7.2 shutdown crash](testing.md)
on Windows.
:::

:::web
In TypeScript they are `Audience.all`, `Audience.none`, `Audience.only(player)` and `Audience.from(players)`, with
`add`, `remove` and `contains`. Call `Visibility.setComponent` once for each class you want to hide on the same
entity. Each class keeps its own rule, even when two classes share a group. `Visibility.resetComponent(this, SpyAgent)`
clears only that class's rule. The entity and scene restrictions still apply.

A guest can still list a visible entity with `sim.entities(BidSlip)` when both its `Slip` and `Wallet` parts are
hidden. Their fields read as `undefined`, and neither `sim.entities(Slip)` nor `sim.entities(Wallet)` lists it.
Use `Visibility.setGroup` on the entity to hide the whole object, including its model.
:::

:::unreal
### Reading a hidden component in a HUD

In Unreal they are `FAudience::All()`, `None()`, `Only(Player)` and `From(Players)`, with `Add`, `Remove` and `Contains`.
`Visibility::Reset<USecretIntel>(this)` shows the component again to whoever sees the Actor.

What a machine isn't shown stays on its Actor as its class made it, so ask for it with `TryGetComponent` in your own code. It's
null while the component is hidden. Zero is a valid code.

```cpp unreal fragment
void AIntelHud::DrawHUD()
{
	if (const USecretIntel* Intel = Agent ? Agent->TryGetComponent<USecretIntel>() : nullptr)
	{
		DrawText(FString::FromInt(Intel->VaultCode), FLinearColor::White, 20, 20);
	}
}
```

`FindComponentByClass` finds it either way. The player who hosts has every component: a HUD there asks `Agent->IsOwner()` too.
In a Blueprint the nodes are **Match Set Component Visibility**, **Audience Only** and **Try Get Component**.
:::

## Whole objects, shared by a group

A group hides whole objects from everyone outside it. Many objects share one group, and changing who is in the group
changes it for all of them at once.

:::unity
For objects already in the scene, have a manager create the group in `[On<Events.EarlySpawned>]` with
`clues = Visibility.CreateGroup(Audience.None);`. Give each clue a reference to the manager in the Inspector.
In the clue's `[On<Events.Spawned>]` method, call `AddComponent(new Visibility { group = manager.clues });`.
The manager can then reveal the existing clues together with `Visibility.Set`, just as for spawned clues below.
:::

:::unreal
For Actors already in the level, have a manager create the group in `ON(EarlySpawned)` with
`Clues = Visibility::CreateGroup(FAudience::None());`. Give each clue a reference to the manager in Details
(`UPROPERTY(EditAnywhere) TObjectPtr<AVault> Manager;`). In the clue's `ON(Spawned)`, call `Visibility::Set(this, Manager->Clues);`.
The manager can then reveal the existing clues together, just as for spawned clues below. An Actor of the level that this machine
isn't shown is neither drawn nor ticked, and comes back in its place.
:::

```csharp unity project=vault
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

```gdscript godot file=vault.gd project=vault
class_name Vault
extends SimulatedIdentity

@export var clue_scene: PackedScene
var clues: VisibilityGroup


#@on(spawned)
func _begin() -> void:
	clues = Visibility.create_group(Audience.none)   # nobody sees the clues yet
	var clue := clue_scene.instantiate() as VaultClue
	clue.code = 7331
	Visibility.set_group(clue, clues)               # before add_child
	add_child(clue)


#@command @sender
func unlock(sender: int) -> void:
	Visibility.update_group(clues, Audience.only(sender))


#@command @sender
func lock(_sender: int) -> void:
	Visibility.update_group(clues, Audience.none)
```

```tscn godot support project=vault file=vault_clue.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://vault_clue.gd" id="1"]

[node name="VaultClue" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support project=vault file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://vault.gd" id="1"]
[ext_resource type="PackedScene" path="res://vault_clue.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Vault" type="Node3D" parent="."]
script = ExtResource("1")
clue_scene = ExtResource("2")
```

```csharp godot-csharp file=Vault.cs project=vault
public partial class Vault : SimulatedIdentity
{
    [Export] public PackedScene ClueScene;                        // a scene with a VaultClue on its root
    public VisibilityGroup Clues;

    [On<Events.Spawned>]
    void Begin()
    {
        Clues = Visibility.CreateGroup(Audience.None);            // nobody sees the clues yet
        var clue = ClueScene.Instantiate<VaultClue>();
        clue.Code = 7331;
        AddChild(clue);
        clue.AddComponent(new Visibility { Group = Clues });
    }

    [Command]
    public void Unlock([Sender] PlayerID sender = default) => Visibility.Set(Clues, Audience.Only(sender));

    [Command]
    public void Lock([Sender] PlayerID sender = default) => Visibility.Set(Clues, Audience.None);
}
```

```ts web file=vault.ts project=vault
import { Audience, command, Events, on, Simulated, Visibility, VisibilityGroup, type Sender } from "@purrnet/cheetah";
import { VaultClue } from "./clue.js";

export class Vault extends Simulated {
    clues = VisibilityGroup.none;

    @on(Events.Spawned)
    begin() {
        this.clues = Visibility.createGroup(Audience.none);     // nobody sees the clues yet
        const clue = VaultClue.spawn({ code: 7331 });
        Visibility.setGroup(clue, this.clues);
    }

    @command unlock(sender: Sender) { Visibility.set(this.clues, Audience.only(sender)); }
    @command lock(_sender: Sender) { Visibility.set(this.clues, Audience.none); }
}
```

```cpp unreal project=vault
UCLASS()
class AVault : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVisibilityGroup Clues;

	ON(Spawned) void Begin()
	{
		Clues = Visibility::CreateGroup(FAudience::None());            // nobody sees the clues yet
		AVaultClue* Clue = Match::Spawn<AVaultClue>(GetActorLocation());
		Clue->Code = 7331;
		Visibility::Set(Clue, Clues);
	}

	COMMAND(WithSender) void Unlock(FPlayerID Sender) { Visibility::Set(Clues, FAudience::Only(Sender)); }

	COMMAND(WithSender) void Lock(FPlayerID Sender) { Visibility::Set(Clues, FAudience::None()); }
};
```

Each clue hears it when this machine starts or stops receiving it, in a {{local-handler}}:

```csharp unity project=vault
using PurrNet;

public class VaultClue : SimulatedIdentity
{
    public int code;
    public AudioSource found;

    [On<Events.Shown>, Local] void Appear() => found.Play();    // this machine starts receiving it
    [On<Events.Hidden>, Local] void Vanish() => found.Stop();   // ...and stops
}
```

```gdscript godot file=vault_clue.gd project=vault
class_name VaultClue
extends SimulatedIdentity

var code := 0


#@on(shown) @local   # this machine starts receiving it
func _appear() -> void:
	($Found as AudioStreamPlayer3D).play()


#@on(hidden) @local   # ...and stops
func _vanish() -> void:
	($Found as AudioStreamPlayer3D).stop()
```

```csharp godot-csharp file=VaultClue.cs project=vault
public partial class VaultClue : SimulatedIdentity
{
    public int Code;
    [Export] public AudioStreamPlayer3D Found;

    [On<Events.Shown>, Local] void Appear() => Found.Play();    // this machine starts receiving it
    [On<Events.Hidden>, Local] void Vanish() => Found.Stop();   // ...and stops
}
```

```ts web file=clue.ts project=vault
import { Events, local, on, Simulated, type i32 } from "@purrnet/cheetah";
import { found } from "./sounds.js";

export class VaultClue extends Simulated {
    code: i32 = 0;

    @on(Events.Shown) @local appear() { found.play(); }        // this machine starts receiving it
    @on(Events.Hidden) @local vanish() { found.stop(); }       // ...and stops
}
```

```ts web support file=sounds.ts project=vault
export const found = { play() {}, stop() {} };
```

```cpp unreal project=vault
UCLASS()
class AVaultClue : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Code = 0;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Found;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Lost;

	ON(Shown, Local) UFUNCTION() void Appear() { UGameplayStatics::PlaySoundAtLocation(this, Found, GetActorLocation()); }   // this machine starts receiving it
	ON(Hidden, Local) UFUNCTION() void Vanish() { UGameplayStatics::PlaySoundAtLocation(this, Lost, GetActorLocation()); }   // ...and stops
};
```

A part of an object can use a group too, in place of an `Audience`. Destroying a group
(`Visibility.DestroyGroup(group)`) leaves what still uses it hidden, never shown to everyone.

:::godot
`Visibility.destroy_group(group)` in GDScript.
:::

:::web
`Visibility.destroyGroup(group)` in TypeScript.
:::

:::unreal
`Visibility::DestroyGroup(Group)` in C++, and `Visibility::Set<USecretIntel>(this, Clues)` gives a component a group.
:::

## Changing who sees

Change who may see whenever the match needs, from any simulated code: a command, an event, a tick.

```csharp unity project=spy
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

```gdscript godot file=dossier.gd project=spy
class_name Dossier
extends SimulatedIdentity

var code := 1234


#@on(spawned)
func _begin() -> void:
	Visibility.set_component(self, Dossier, Audience.only(owner_id))


#@command @with_ownership
func share() -> void:
	Visibility.set_component(self, Dossier, Audience.all)   # everyone receives it from now on
```

```csharp godot-csharp file=Dossier.cs project=spy
public partial class Dossier : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Begin()
    {
        AddComponent(new SecretIntel { VaultCode = 1234 });
        var vis = new Visibility();
        vis.Set<SecretIntel>(Audience.Only(OwnerId));             // only its owner receives it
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

```ts web file=dossier.ts project=spy
import { Audience, command, Events, on, Simulated, Visibility, withOwnership, type i32 } from "@purrnet/cheetah";

export class Dossier extends Simulated {
    code: i32 = 1234;

    @on(Events.Spawned)
    begin() {
        Visibility.setComponent(this, Dossier, Audience.only(this.owner));
    }

    @command @withOwnership
    share() {
        Visibility.setComponent(this, Dossier, Audience.all);   // everyone receives it from now on
    }
}
```

```cpp unreal project=spy
UCLASS()
class ADossier : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<USecretIntel> Intel;

	ADossier()
	{
		Intel = CreateDefaultSubobject<USecretIntel>(TEXT("Intel"));
	}

	ON(Spawned) void Begin()
	{
		Visibility::Set<USecretIntel>(this, FAudience::None());
		Intel->VaultCode = 1234;
	}

	COMMAND(WithOwnership) void Share()
	{
		Visibility::Set<USecretIntel>(this, FAudience::All());         // everyone receives the intel from now on
	}
};
```

:::web
When a part is hidden but its entity is visible, the page can still reach the part. Its simulated fields read
`undefined` even though TypeScript shows their declared match types. For a dossier on a visible entity, read
`const code: number | undefined = entity.dossier.code` and test `code !== undefined` before displaying it.
Zero is a valid code. Read it again each frame and clear the display when it disappears. A player hosting the
match sees the full state.

That check tells you what exists locally. When another player joins, your browser can
[predict the spawn](#predicting-without-a-secret) and briefly read the part's initial values, even if
its spawn handler calls `Visibility.setComponent`. Once the server's state arrives, the hidden fields
read as `undefined`. For an owner-only HUD, check `entity.isOwner` as well. If a score can become
public, wait for the game's publication flag before showing another player's score.

If even an empty ballot box should stay off other players' screens, create it in the first
accepted vote command and hide the whole entity with `Visibility.setGroup` and `Audience.none`.
Keep the public tally on a separate entity. This avoids predicting an empty box on player join.
:::

:::unity godot-csharp
`TryGetComponent` names the object's own `Visibility`, and a change to it is a change in the match. This works for any
struct component of the object's own. In a helper that returns a value, put the change inside
`if (TryGetComponent(out Visibility vis)) { ... }` with no other condition or `else`. Only a bare
`return;` in a void method lets you use the early return shown above. A guard such as
`if (!TryGetComponent(out Visibility vis)) return false;` leaves a later write outside the block (PCS0511).

`var vis = GetComponent<Visibility>();` gives a copy instead, as a struct is in
C#: give it back with `AddComponent(vis)` once you have changed it.
:::

:::unity
A `ref Visibility` parameter in `[Simulate]` or `[On<T>]` changes it in place. Another object's
(`other.TryGetComponent(out Visibility vis)`) is a copy too: `other.Add(vis)` gives it back.
:::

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

```csharp unity project=cards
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

```gdscript godot file=seat.gd project=cards
class_name Seat
extends SimulatedIdentity

var card := 0


#@on(spawned)
func _hide_card() -> void:
	Visibility.set_component(self, Seat, Audience.only(owner_id))   # the player in this seat alone


#@command @with_ownership
func choose(value: int) -> void:
	if card == 0 and value >= 1 and value <= 52:
		card = value


#@command @with_ownership
func reveal() -> void:
	if card == 0:
		return
	Visibility.set_component(self, Seat, Audience.all)              # everyone sees the card
```

```csharp godot-csharp file=Seat.cs project=cards
public struct Hand : IComponent
{
    public int Card;
}

public partial class Seat : SimulatedIdentity
{
    public bool Chosen;

    [Command, WithOwnership]
    public void Choose(int card)
    {
        if (Chosen || card < 1 || card > 52) return;
        Chosen = true;
        AddComponent(new Hand { Card = card });
        var vis = new Visibility();
        vis.Set<Hand>(Audience.Only(OwnerId));         // the player in this seat alone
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

```ts web file=seat.ts project=cards
import { Audience, command, Events, on, Simulated, Visibility, withOwnership, type i32 } from "@purrnet/cheetah";

export class Seat extends Simulated {
    card: i32 = 0;

    @on(Events.Spawned)
    hideCard() {
        Visibility.setComponent(this, Seat, Audience.only(this.owner));   // the player in this seat alone
    }

    @command @withOwnership
    choose(value: i32) {
        if (this.card === 0 && value >= 1 && value <= 52) this.card = value;
    }

    @command @withOwnership
    reveal() {
        if (this.card === 0) return;
        Visibility.setComponent(this, Seat, Audience.all);                // everyone sees the card
    }
}
```

```cpp unreal project=cards
UCLASS()
class UHand : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Card = 0;
};

UCLASS()
class ASeat : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UHand> Hand;
	UPROPERTY() bool bChosen = false;

	ASeat()
	{
		Hand = CreateDefaultSubobject<UHand>(TEXT("Hand"));
	}

	ON(Spawned) void Sit()
	{
		Visibility::Set<UHand>(this, FAudience::Only(OwnerId));    // the player in this seat alone
	}

	COMMAND(WithOwnership) void Choose(int32 Card)
	{
		if (bChosen || Card < 1 || Card > 52) return;
		bChosen = true;
		Hand->Card = Card;
	}

	COMMAND(WithOwnership) void Reveal()
	{
		Visibility::Set<UHand>(this, FAudience::All());            // everyone sees the card
	}
};
```

The table, which deals the turns and shows its cards to whoever sat down:

```csharp unity project=cards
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

```gdscript godot file=table.gd project=cards
class_name Table
extends SimulatedIdentity

var seated: Array[int] = []
var turn := 0                                       # whose turn: an index into seated
var cards: VisibilityGroup


#@on(spawned)
func _open() -> void:
	cards = Visibility.create_group(Audience.none)


#@command @sender
func sit_down(sender: int) -> void:
	if seated.has(sender):
		return
	seated.append(sender)
	Visibility.update_group(cards, Audience.from(seated))   # the table's cards, for everyone seated


#@command @sender
func end_turn(sender: int) -> void:
	if seated.is_empty() or seated[turn] != sender:
		return                                      # only the player whose turn it is
	turn = (turn + 1) % seated.size()
```

```csharp godot-csharp file=Table.cs project=cards
using System.Collections.Generic;

public partial class Table : SimulatedIdentity
{
    public List<PlayerID> Seated = new List<PlayerID>();
    public int Turn;                                   // whose turn: an index into Seated
    public VisibilityGroup Cards;

    [On<Events.Spawned>]
    void Open() => Cards = Visibility.CreateGroup(Audience.None);

    [Command]
    public void SitDown([Sender] PlayerID sender = default)
    {
        if (Seated.Contains(sender)) return;
        Seated.Add(sender);
        Visibility.Set(Cards, Audience.From(Seated));  // the table's cards, for everyone seated
    }

    [Command]
    public void EndTurn([Sender] PlayerID sender = default)
    {
        if (Seated.Count == 0 || Seated[Turn] != sender) return;   // only the player whose turn it is
        Turn = (Turn + 1) % Seated.Count;
    }
}
```

```ts web file=table.ts project=cards
import { Audience, command, Events, on, Simulated, Visibility, VisibilityGroup, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class Table extends Simulated {
    seated: PlayerID[] = [];
    turn: i32 = 0;                                     // whose turn: an index into seated
    cards = VisibilityGroup.none;

    @on(Events.Spawned)
    open() { this.cards = Visibility.createGroup(Audience.none); }

    @command sitDown(sender: Sender) {
        if (this.seated.includes(sender)) return;
        this.seated.push(sender);
        Visibility.set(this.cards, Audience.from(this.seated));   // the table's cards, for everyone seated
    }

    @command endTurn(sender: Sender) {
        if (this.seated.length === 0 || this.seated[this.turn] !== sender) return;   // only the player whose turn it is
        this.turn = (this.turn + 1) % this.seated.length;
    }
}
```

```cpp unreal project=cards
UCLASS()
class ATable : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FPlayerID> Seated;
	UPROPERTY() int32 Turn = 0;                                     // whose turn: an index into Seated
	UPROPERTY() FVisibilityGroup Cards;

	ON(Spawned) void Open() { Cards = Visibility::CreateGroup(FAudience::None()); }

	COMMAND(WithSender) void SitDown(FPlayerID Sender)
	{
		if (Seated.Contains(Sender)) return;
		Seated.Add(Sender);
		Visibility::Set(Cards, FAudience::From(Seated));            // the table's cards, for everyone seated
	}

	COMMAND(WithSender) void EndTurn(FPlayerID Sender)
	{
		if (Seated.Num() == 0 || Seated[Turn] != Sender) return;    // only the player whose turn it is
		Turn = (Turn + 1) % Seated.Num();
	}
};
```

A kept audience does the same a player at a time: made from the list once, a player who stands up is taken out of it
with `Remove` and one who sits down put in with `Add`, and the audience is handed back to the group after each change.
A command that changes who sees what [runs on the server alone](commands.md#who-runs-a-command), so nobody learns more
from it than the audience lets them.

:::godot godot-csharp
## Hidden by line of sight

:::

:::godot
A node that is being spawned can be given its group before `add_child`, so nobody outside it ever receives it. Keep
the group in a field of the node, to change it later. Here each hider is its own player's alone as it spawns:

```gdscript godot file=hide_arena.gd project=sight
class_name HideArena
extends SimulatedIdentity

@export var hider_scene: PackedScene


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	for theirs: Hider in Simulated.find_all(Hider):
		if theirs.owner_id == player:
			return   # they came back, and still have it

	var body := hider_scene.instantiate() as Hider
	body.give_ownership(player)
	body.group = Visibility.create_group(Audience.only(player))
	Visibility.set_group(body, body.group)
	add_child(body)
```
:::

:::godot-csharp
A node that is being spawned can be given its group in the method that adds it, so nobody outside it ever receives it.
Keep the group in a field of the node, to change it later. Here each hider is its own player's alone as it spawns:

```csharp godot-csharp file=HideArena.cs project=sight
public partial class HideArena : SimulatedIdentity
{
    [Export] public PackedScene HiderScene;

    [On<Events.PlayerJoined>]
    void AddHider(Events.PlayerJoined joined)
    {
        foreach (var theirs in FindAll<Hider>())
            if (theirs.OwnerId == joined.Player) return;   // they came back, and still have it

        var group = Visibility.CreateGroup(Audience.Only(joined.Player));
        var body = HiderScene.Instantiate<Hider>();
        body.GiveOwnership(joined.Player);
        body.Group = group;
        AddChild(body);
        body.AddComponent(new Visibility { Group = group });
    }
}
```
:::

:::godot godot-csharp
Each tick, a hider works out who can see it: its own player, and every seeker with nothing between them. Only those
receive it, so a seeker's machine has no position of a hider behind a wall to cheat with.

```gdscript godot file=hider.gd project=sight
class_name Hider
extends SimulatedCharacterBody3D

var group: VisibilityGroup


#@simulate
func _sight(_delta: float) -> void:
	var seen_by := Audience.only(owner_id)
	var space := get_world_3d().direct_space_state
	for seeker: Seeker in Simulated.find_all(Seeker):
		var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(seeker.global_position, global_position))
		if not hit.is_empty() and hit.collider == self:
			seen_by.add(seeker.owner_id)
	Visibility.update_group(group, seen_by)
```

```csharp godot-csharp file=Hider.cs project=sight
public partial class Hider : SimulatedCharacterBody3D
{
    public VisibilityGroup Group;

    [Simulate]
    void Sight()
    {
        var seenBy = Audience.Only(OwnerId);
        var space = GetWorld3D().DirectSpaceState;
        foreach (var seeker in FindAll<Seeker>())
        {
            var ray = PhysicsRayQueryParameters3D.Create(seeker.GlobalPosition, GlobalPosition);
            var hit = space.IntersectRay(ray);
            if (hit.Count > 0 && hit["collider"].As<Node3D>() == this) seenBy.Add(seeker.OwnerId);
        }
        Visibility.Set(Group, seenBy);
    }
}
```

A seeker is a character of its own, owned by its player:

```gdscript godot file=seeker.gd project=sight
class_name Seeker
extends SimulatedCharacterBody3D
```

```csharp godot-csharp file=Seeker.cs project=sight
public partial class Seeker : SimulatedCharacterBody3D { }
```
:::

:::godot

```tscn godot support project=sight file=hider.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://hider.gd" id="1"]

[sub_resource type="CapsuleShape3D" id="2"]

[node name="Hider" type="CharacterBody3D"]
script = ExtResource("1")

[node name="Shape" type="CollisionShape3D" parent="."]
shape = SubResource("2")
```

```tscn godot support project=sight file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://hide_arena.gd" id="1"]
[ext_resource type="PackedScene" path="res://hider.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="HideArena" type="Node3D" parent="."]
script = ExtResource("1")
hider_scene = ExtResource("2")
```

On a machine that can no longer see it, the hider is hidden, and it comes back when it's seen again: draw that in functions
with `#@on(hidden) @local` and `#@on(shown) @local` above them.
:::

:::godot-csharp
On a machine that can no longer see it, the hider is hidden, and it comes back when it's seen again: draw that in methods
marked `[On<Events.Hidden>, Local]` and `[On<Events.Shown>, Local]`.
:::

## Predicting without a secret

A guest can run a join handler before receiving the server's correction. If that handler deals both
players' cards from shared inputs, the guest can create both hands locally, even when the server sends
only one. Filtering the HUD cannot make that deal private. Keep private decisions on the server: deal in a
[command](commands.md#who-runs-a-command) marked {{secret-mark}}, which runs only there. Another option is to place the
dealer in a group with no audience **before** guests join and deal only where the dealer is present. For
unpredictable outcomes, keep the source of the secret off the guest as well. A shared random sequence
can be reproduced locally.

:::godot
### Secrets at spawn

An existing guest can predict `Simulated.player_joined` and the new member's `spawned` handlers.
Even after `Visibility.set_component(member, Recipe, Audience.only(member.owner_id))`, a call to
`randi_range` there can give the observer the owner's exact recipe.

Start the recipe empty. Set its audience in `spawned`. Once the owner sees their member, send an
ownership-checked command as in [the card table](#audiences-of-several-players). Check and set a
`drawn` flag before emitting a signal to the systems that fill the recipe and purse. This keeps
the deal out of guest prediction. Use a private source for values players must never guess from
the shared random sequence.

Test with two guests joining close together. Watch `Purr.frame_shown` from the first frame and
check each other member's `row.components`. A predicted row can contain the empty components
before the correction removes them. Check for private values even on that first frame. A scene
node can retain a predicted value after the component disappears from the packet.
:::

:::godot-csharp
Test for the dealer with `HasComponent<Dealer>()` in simulation. On the board, add the dealer component
and restrict it with `vis.Set<Dealer>(Audience.None)` during initial setup. In the join handler, update
the public roster everywhere, then skip the deal where the dealer is missing. For the HUD, put each
hand's display fields on a node restricted to its recipient. Plain C# and `[View]` can read those nodes.

If the hand is already an `IComponent` struct on a public player, a `[View]` or a HUD's `_Process` asks
that player for it. `TryGetComponent` answers what this machine shows this frame, so a machine that wasn't
sent the hand gets `false`. This example goes inside the `Seat` [above](#audiences-of-several-players), with a `Label`
named `Card`.
In a GDScript test, also check the player's entry in `Purr.frame_shown` on every frame, including
the first frame after revocation. This checks what reaches the view. It does not inspect network traffic.

```csharp godot-csharp fragment
[View]
void ShowHand()
{
    var card = GetNode<Label>("Card");
    card.Visible = TryGetComponent(out Hand hand);
    if (card.Visible) card.Text = $"{hand.Card}";
}
```

A listen host has every hand. Select the local player's node before drawing. Check what a
guest can read on the guest itself.
:::

A hidden component is absent from the match data sent to that client. Test for it before reading it. A missing reserve price doesn't
mean the reserve is zero. Keep the public auction clock running everywhere, calculate the sale where the
reserve exists, and announce the result on a [verified event](events.md).

Keep the presence check close to the work that needs the secret. For example, if only the hacker sees a laser
grid, skipping the whole tick when the grid is missing also skips the thief's public movement and timers.
Run those independently. Let the grid decide whether to raise the alarm and expose only the intended result.
Every public change that depends on a secret can cost a correction on a machine without it.

Code that waits runs on the machines of the players who can see its object, also for a guest who joins or sees the
object while it waits ([who runs code that waits](coroutines.md#who-runs-code-that-waits)).

:::web
The browser's `sim.status` shows connection state, player number, host role, room, ping and disconnect
information. It does not expose repair or rollback counters. Check what each guest sees from its first
connected frame, after a role change and after reconnecting.
:::

:::unity godot godot-csharp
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
:::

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
