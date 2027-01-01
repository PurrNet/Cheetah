---
title: Simulated classes under other classes
features: [inheritance]
---

A {{simulated-class}} can derive from another simulated class, abstract ones included. Override its methods, call the
base's body, find every object of the base and test which class one is, as you would anywhere else.

Here the base, `Pickup`, is abstract. It has a method each class under it gives a body, and a tick method a class may
override. A coin gives its own points; a jump boost gives one point, and overrides the tick: it calls the base's body
first, then bobs.

```csharp unity
public abstract class Pickup : SimulatedIdentity
{
    public abstract int Points();

    [Simulate]
    protected virtual void Spin()
    {
        transform.Rotate(0, 90 * Match.deltaTime, 0);
    }
}
```

```gdscript godot file=pickup.gd
@abstract
class_name Pickup
extends SimulatedIdentity


@abstract func points() -> int


#@simulate
func _spin(delta: float) -> void:
	rotate_y(delta)
```

```csharp godot-csharp file=Pickup.cs
public abstract partial class Pickup : SimulatedIdentity
{
    public abstract int Points();

    [Simulate]
    protected virtual void Spin()
    {
        Rotation += new Vector3(0, Match.DeltaTime, 0);
    }
}
```

```ts web file=pickup.ts
import { Match, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export abstract class Pickup extends Simulated {
    abstract points(): i32;

    @simulate spin() {
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
    }
}
```

```cpp unreal file=Pickup.h
UCLASS(Abstract)
class APickup : public ASimulatedActor
{
	GENERATED_BODY()
public:
	virtual int32 Points() const PURE_VIRTUAL(APickup::Points, return 0;);

	SIMULATE() virtual void Spin()
	{
		AddActorWorldRotation(FRotator(0, 90 * Match::DeltaTime(), 0));
	}
};
```

The coin, in a file of its own:

```csharp unity
public class Coin : Pickup
{
    public int bonusPoints = 5;

    public override int Points() => bonusPoints;
}
```

```gdscript godot file=coin.gd
class_name Coin
extends Pickup

@export var bonus_points := 5


func points() -> int:
	return bonus_points
```

```csharp godot-csharp file=Coin.cs
public partial class Coin : Pickup
{
    [Export] public int BonusPoints = 5;

    public override int Points() => BonusPoints;
}
```

```ts web file=coin.ts
import { type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class Coin extends Pickup {
    bonusPoints: i32 = 5;

    points(): i32 { return this.bonusPoints; }
}
```

```cpp unreal file=Coin.h
UCLASS()
class ACoin : public APickup
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 BonusPoints = 5;

	virtual int32 Points() const override { return BonusPoints; }
};
```

The jump boost, in a file of its own:

```csharp unity
public class JumpBoost : Pickup
{
    public float duration = 5f;

    public override int Points() => 1;

    [Simulate]
    protected override void Spin()
    {
        base.Spin();                                   // Pickup's turn, then a bob of its own
        transform.localPosition += Vector3.up * Mathf.Sin(Match.time * 3) * 0.01f;
    }
}
```

```gdscript godot file=jump_boost.gd
class_name JumpBoost
extends Pickup

@export var duration := 5.0


func points() -> int:
	return 1


func _spin(delta: float) -> void:
	super(delta)                                  # Pickup's turn, then a bob of its own
	position.y += sin(Match.time * 3.0) * 0.01
```

```csharp godot-csharp file=JumpBoost.cs
public partial class JumpBoost : Pickup
{
    [Export] public float Duration = 5f;

    public override int Points() => 1;

    [Simulate]
    protected override void Spin()
    {
        base.Spin();                                   // Pickup's turn, then a bob of its own
        Position += Vector3.Up * Mathf.Sin(Match.Time * 3) * 0.01f;
    }
}
```

```ts web file=jump_boost.ts
import { Match, Vec3, type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class JumpBoost extends Pickup {
    duration = 5;

    points(): i32 { return 1; }

    override spin() {                                  // no mark: a @simulate, as Pickup's
        super.spin();                                  // Pickup's turn, then a bob of its own
        this.position = this.position.add(Vec3.up.scale(Math.sin(Match.time * 3) * 0.01));
    }
}
```

```cpp unreal file=JumpBoost.h
UCLASS()
class AJumpBoost : public APickup
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Duration = 5;

	virtual int32 Points() const override { return 1; }

	virtual void Spin() override                     // the match's, as APickup's is
	{
		Super::Spin();                               // APickup's turn, then a bob of its own
		AddActorWorldOffset(FVector(0, 0, FMath::Sin(Match::Time() * 3)));
	}
};
```

A collector finds every pickup near it, whichever class it is:

```csharp unity
public class Collector : SimulatedIdentity
{
    public int score;
    public float boosted;

    [Simulate]
    void Collect()
    {
        foreach (var pickup in FindAll<Pickup>())     // every Coin and every JumpBoost
        {
            if (Vector3.Distance(pickup.transform.position, transform.position) > 1) continue;
            score += pickup.Points();                  // the Coin's or the JumpBoost's
            if (pickup is JumpBoost boost) boosted = boost.duration;
            Destroy(pickup.gameObject);
        }
    }
}
```

```gdscript godot file=collector.gd
class_name Collector
extends SimulatedIdentity

var score := 0
var boosted := 0.0


#@simulate
func _collect(_delta: float) -> void:
	for pickup: Pickup in Simulated.find_all(Pickup):        # every Coin and every JumpBoost
		if pickup.global_position.distance_to(global_position) > 1.0:
			continue
		score += pickup.points()                              # the Coin's or the JumpBoost's
		if pickup is JumpBoost:
			boosted = (pickup as JumpBoost).duration
		pickup.queue_free()
```

```csharp godot-csharp file=Collector.cs
public partial class Collector : SimulatedIdentity
{
    public int Score;
    public float Boosted;

    [Simulate]
    void Collect()
    {
        foreach (var pickup in FindAll<Pickup>())     // every Coin and every JumpBoost
        {
            if (pickup.GlobalPosition.DistanceTo(GlobalPosition) > 1) continue;
            Score += pickup.Points();                  // the Coin's or the JumpBoost's
            if (pickup is JumpBoost boost) Boosted = boost.Duration;
            pickup.QueueFree();
        }
    }
}
```

```ts web file=collector.ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { JumpBoost } from "./jump_boost.js";
import { Pickup } from "./pickup.js";

export class Collector extends Simulated {
    score: i32 = 0;
    boosted = 0;

    @simulate collect() {
        for (const pickup of Pickup.findAll()) {       // every Coin and every JumpBoost
            if (pickup.position.distance(this.position) > 1) continue;
            this.score += pickup.points();             // the Coin's or the JumpBoost's
            if (pickup instanceof JumpBoost) this.boosted = pickup.duration;
            pickup.destroy();
        }
    }
}
```

```cpp unreal file=Collector.h
UCLASS()
class ACollector : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Score = 0;
	UPROPERTY() float Boosted = 0;

	SIMULATE() void Collect()
	{
		for (APickup* Pickup : Match::FindAll<APickup>())    // every ACoin and every AJumpBoost
		{
			if (FVector::Dist(Pickup->GetActorLocation(), GetActorLocation()) > 100) continue;
			Score += Pickup->Points();                       // the coin's or the jump boost's
			if (const AJumpBoost* Boost = Cast<AJumpBoost>(Pickup)) Boosted = Boost->Duration;
			Pickup->Destroy();
		}
	}
};
```

## How it works in the match

- **Each class holds the fields it declares.** A `Coin` holds its own fields and `Pickup`'s, and is found as both.
- **Finding the base finds every class under it**: a search for `Pickup`, in simulated code and in this machine's code,
  gives every `Coin` and every `JumpBoost`. Test which one it is as your language does, and read the class's own
  fields after the test.
- **An override runs for the objects of its class**, both where the base's own code calls the method and where it is
  called through a reference of the base's type. Which body runs is known when the game is built, so a call costs what
  a plain call does; only a call through a reference tests the object's class.
- **An override runs in the base's order**, unless it says an order of its own. What is ordered against the base's method
  is ordered against every override of it too.
- **An override calls the base's body** where it wants it, before its own lines, after them, or not at all.
- **This machine's code is inherited too**: the base's views and local handlers run for the classes under it, an
  override in its place.

:::unity
In plain C#, `UnityEngine.Object.FindObjectsByType<Pickup>(FindObjectsSortMode.None)` finds active Unity objects
of the base class and its subclasses. On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with
it is deprecated there and gives a warning. In simulated code use `FindAll<Pickup>()`. A scene's field
typed by the base (`public Pickup next;`) takes an object of any class under it.
:::

:::godot
A script extends a simulated script by its `class_name` (`extends Pickup`) or by its file
(`extends "res://pickup.gd"`). The attributes above the base's functions hold for the scripts under it: a script that
writes `_spin` again replaces the base's function for its own nodes, and the base's `#@simulate` runs it. The new one
takes no mark.
:::

:::web
An override of a `@simulate` or `@on(...)` method takes no mark: it is the kind of method it replaces, in the same
order. `Pickup.spawn({...})` of an abstract class is refused; spawn a class under it, and give each field to
`spawn` whichever class declares it (`Coin.spawn({ bonusPoints: 7 })`).

A class can start a field of the class above at another value. It stays one field, set again once the constructor above has
run:

```ts web file=big_coin.ts
import { Coin } from "./coin.js";

export class BigCoin extends Coin {
    bonusPoints = 50;                                   // an i32, as in Coin
}
```

`declare next: Coin | null;` gives a field of the class above a narrower type, and leaves its value.
:::

:::unreal
An override of a `SIMULATE` or `ON` method takes no mark of its own: it is the match's as its base's is, in the same order. A
`UPROPERTY() TObjectPtr<APickup>` takes an Actor of any class under it. What a Blueprint may override is a
`BlueprintNativeEvent`, as anywhere in Unreal: its graph runs in the match for that Blueprint's Actors, and its **Parent** node is
C++'s body.
:::

:::unity godot-csharp unreal
## Interfaces

What classes with no base in common all do is an interface. Here it's being hurt:

```csharp unity project=interfaces file=IDamageable.cs
public interface IDamageable
{
    void TakeHit(int amount);
}
```

```csharp godot-csharp project=interfaces file=IDamageable.cs
public interface IDamageable
{
    void TakeHit(int amount);
}
```

```cpp unreal project=interfaces file=Damageable.h
#pragma once
#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Damageable.generated.h"

UINTERFACE()
class UDamageable : public UInterface
{
	GENERATED_BODY()
};

class IDamageable
{
	GENERATED_BODY()
public:
	virtual void TakeHit(int32 Amount) = 0;
};
```

A crate has planks to lose:

```csharp unity project=interfaces file=Crate.cs
public class Crate : SimulatedIdentity, IDamageable
{
    public int planks = 3;

    public void TakeHit(int amount)
    {
        planks -= amount;
        if (planks <= 0) Destroy(gameObject);
    }
}
```

```csharp godot-csharp project=interfaces file=Crate.cs
public partial class Crate : SimulatedRigidBody3D, IDamageable
{
    public int Planks = 3;

    public void TakeHit(int amount)
    {
        Planks -= amount;
        if (Planks <= 0) QueueFree();
    }
}
```

```cpp unreal project=interfaces file=Crate.h
#pragma once
#include "CoreMinimal.h"
#include "Damageable.h"
#include "Simulated.h"
#include "Crate.generated.h"

UCLASS()
class ACrate : public ASimulatedActor, public IDamageable
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Planks = 3;

	virtual void TakeHit(int32 Amount) override
	{
		Planks -= Amount;
		if (Planks <= 0) Destroy();
	}
};
```

And a knight has armor:

```csharp unity project=interfaces file=Knight.cs
public class Knight : SimulatedIdentity, IDamageable
{
    public int hp = 100, armor = 2;

    public void TakeHit(int amount) => hp -= Mathf.Max(amount - armor, 1);
}
```

```csharp godot-csharp project=interfaces file=Knight.cs
public partial class Knight : SimulatedCharacterBody3D, IDamageable
{
    public int Hp = 100, Armor = 2;

    public void TakeHit(int amount) => Hp -= Mathf.Max(amount - Armor, 1);
}
```

```cpp unreal project=interfaces file=Knight.h
#pragma once
#include "CoreMinimal.h"
#include "Damageable.h"
#include "Simulated.h"
#include "Knight.generated.h"

UCLASS()
class AKnight : public ASimulatedActor, public IDamageable
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 100;
	UPROPERTY(EditAnywhere) int32 Armor = 2;

	virtual void TakeHit(int32 Amount) override { Hp -= FMath::Max(Amount - Armor, 1); }
};
```

Spikes hurt whatever touches them and has the interface, with no word of crates or knights:

```csharp unity project=interfaces file=Spikes.cs
public class Spikes : SimulatedIdentity
{
    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.TryGetComponent(out IDamageable hurt)) hurt.TakeHit(10);
    }
}
```

```csharp godot-csharp project=interfaces file=Spikes.cs
public partial class Spikes : SimulatedArea3D
{
    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.Other is IDamageable hurt) hurt.TakeHit(10);
    }
}
```

```cpp unreal project=interfaces file=Spikes.h
#pragma once
#include "CoreMinimal.h"
#include "Damageable.h"
#include "Simulated.h"
#include "Spikes.generated.h"

UCLASS()
class ASpikes : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Touched) void Prick(const FTouched& Touch)
	{
		if (IDamageable* Hurt = Cast<IDamageable>(Touch.Other)) Hurt->TakeHit(10);
	}
};
```

A field, a list and a parameter can be of an interface: it's a reference to the object. One object answers to an interface once.
:::

:::unreal
- Keep one in a field as a `UPROPERTY() TScriptInterface<IDamageable>`. A `USimulatedComponent` can answer for its Actor, by
  `Actor->FindComponentByInterface<IDamageable>()`.
- A **Blueprint Interface** works in simulated graphs, with its **Message** nodes, and a Blueprint can have one of C++'s. What a
  Blueprint gives a C++ interface is its `BlueprintNativeEvent` and `BlueprintImplementableEvent` functions, called by
  `IDamageable::Execute_Mend(Actor, 3)` as anywhere in Unreal.
:::

## Refused

:::unity godot-csharp
- **Hiding a member of the base** (`new`, or the same name without `override`), and an override marked as another
  kind (PCS0501): mark the base's `virtual` and write `override`, or give the member its own name.
- **An abstract method called where no class the code runs for gives it a body** (PCS0501): give it a body under that
  class, or make it `virtual` with a body in the base.
- **A `[Command]` overridden** (PCS0501): a command is one for every class. Call a `virtual` method in it, which each
  class overrides.
- **A generic simulated class** (PCS0500): write a class for each type, with what they share in a base class.
- **`is` or `as` on the method's own object** (PCS0534): write a virtual method each class overrides.
:::

:::unity
- **A base class in another assembly** (PCS0501): keep both classes in one assembly.
:::

:::godot
- **`super` of a function no script above has** (PGD0081).
:::

:::web
- **`this instanceof Coin`** in a method a class under overrides (PTS0002): override the method instead.
- **`spawn` of an abstract class** (PTS0002); **`instanceof` of a class the reference can never be** (PTS0002).
- **An override marked as another kind** (PTS0004): leave its mark out.
- **A `@command` overridden** (PTS0004): a command is one for every class. Call a method in it that each class
  overrides.
- **A field of a class above, declared again** as `static`, with a decorator or with another type (PTS0008).
- **An event or an input class under another** (PTS0008).
:::

:::unreal
- **`Super::Method()` where no simulated class above has it** (PUE0007): take the line off.
- **A virtual `COMMAND`**: a command is one for every class. Have it call a virtual method each class overrides.
- **An override marked as another kind** (an `ON` of a `SIMULATE` method): leave its mark out.
:::
