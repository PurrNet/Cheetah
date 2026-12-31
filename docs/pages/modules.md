---
title: Logic that several scripts share
features: [simulated-classes, types-math-random]
---

Write a piece of logic once, with the values it keeps, and use it in any script: a cooldown, a combo counter, a burn
that ticks down. It needs nothing special. It's a small type with fields and methods, held in a field of each script
that uses it.

:::unity godot-csharp unreal
Here it's a struct.
:::

:::godot
Here it's a `class` inside a simulated script. The script that holds the shared ones extends `SimulatedIdentity` and is
on no node.
:::

:::web
Here it's a plain class.
:::

```csharp unity
using System;

[Serializable]                                   // its fields show in the Inspector
public struct Cooldown
{
    public float length;
    public float left;

    public void Tick()
    {
        if (left > 0) left -= Match.deltaTime;
    }

    public bool Use()
    {
        if (left > 0) return false;
        left = length;
        return true;
    }
}
```

```gdscript godot file=modules.gd
class_name Modules
extends SimulatedIdentity


class Cooldown:
	var length := 1.0
	var left := 0.0

	func _init(seconds: float) -> void:
		length = seconds

	func step() -> void:
		if left > 0.0:
			left -= Match.delta_time

	func use() -> bool:
		if left > 0.0:
			return false
		left = length
		return true
```

```csharp godot-csharp file=Cooldown.cs
public struct Cooldown
{
    public float Length;
    public float Left;

    public void Tick()
    {
        if (Left > 0) Left -= Match.DeltaTime;
    }

    public bool Use()
    {
        if (Left > 0) return false;
        Left = Length;
        return true;
    }
}
```

```ts web file=cooldown.ts
import { Match, type f32 } from "@purrnet/cheetah";

export class Cooldown {
    length: f32 = 1;
    left: f32 = 0;

    constructor(length: f32) { this.length = length; }

    tick(): void {
        if (this.left > 0) this.left -= Match.deltaTime;
    }

    use(): boolean {
        if (this.left > 0) return false;
        this.left = this.length;
        return true;
    }
}
```

```cpp unreal file=Cooldown.h
#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Cooldown.generated.h"

USTRUCT(BlueprintType)
struct FCooldown
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Length = 1;
	UPROPERTY() float Left = 0;

	void Step()
	{
		if (Left > 0) Left -= Match::DeltaTime();
	}

	bool Use()
	{
		if (Left > 0) return false;
		Left = Length;
		return true;
	}
};
```

A turret reloads with one:

```csharp unity file=Turret.cs
public class Turret : SimulatedIdentity
{
    public Cooldown reload = new Cooldown { length = 0.4f };
    public int shots;

    [Simulate]
    void Fire()
    {
        reload.Tick();
        if (reload.Use()) shots++;
    }
}
```

```gdscript godot file=turret.gd
class_name Turret
extends SimulatedIdentity

var reload := Modules.Cooldown.new(0.4)
var shots := 0


#@simulate
func _fire(_delta: float) -> void:
	reload.step()
	if reload.use():
		shots += 1
```

```csharp godot-csharp file=Turret.cs
public partial class Turret : SimulatedIdentity
{
    public Cooldown Reload = new Cooldown { Length = 0.4f };
    public int Shots;

    [Simulate]
    void Fire()
    {
        Reload.Tick();
        if (Reload.Use()) Shots++;
    }
}
```

```ts web file=turret.ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Turret extends Simulated {
    reload = new Cooldown(0.4);
    shots: i32 = 0;

    @simulate fire() {
        this.reload.tick();
        if (this.reload.use()) this.shots++;
    }
}
```

```cpp unreal file=Turret.h
#pragma once
#include "CoreMinimal.h"
#include "Cooldown.h"
#include "Simulated.h"
#include "Turret.generated.h"

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FCooldown Reload;
	UPROPERTY() int32 Shots = 0;

	SIMULATE() void Fire()
	{
		Reload.Step();
		if (Reload.Use()) Shots++;
	}
};
```

A beacon has two:

```csharp unity file=Beacon.cs
public class Beacon : SimulatedIdentity
{
    public Cooldown blink = new Cooldown { length = 1 };
    public Cooldown alarm = new Cooldown { length = 10 };
    public bool lit;
    public int alarms;

    [Simulate]
    void Pulse()
    {
        blink.Tick();
        alarm.Tick();
        if (blink.Use()) lit = !lit;
        if (alarm.Use()) alarms++;
    }
}
```

```gdscript godot file=beacon.gd
class_name Beacon
extends SimulatedIdentity

var blink := Modules.Cooldown.new(1.0)
var alarm := Modules.Cooldown.new(10.0)
var lit := false
var alarms := 0


#@simulate
func _pulse(_delta: float) -> void:
	blink.step()
	alarm.step()
	if blink.use():
		lit = not lit
	if alarm.use():
		alarms += 1
```

```csharp godot-csharp file=Beacon.cs
public partial class Beacon : SimulatedIdentity
{
    public Cooldown Blink = new Cooldown { Length = 1 };
    public Cooldown Alarm = new Cooldown { Length = 10 };
    public bool Lit;
    public int Alarms;

    [Simulate]
    void Pulse()
    {
        Blink.Tick();
        Alarm.Tick();
        if (Blink.Use()) Lit = !Lit;
        if (Alarm.Use()) Alarms++;
    }
}
```

```ts web file=beacon.ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Beacon extends Simulated {
    blink = new Cooldown(1);
    alarm = new Cooldown(10);
    lit = false;
    alarms: i32 = 0;

    @simulate pulse() {
        this.blink.tick();
        this.alarm.tick();
        if (this.blink.use()) this.lit = !this.lit;
        if (this.alarm.use()) this.alarms++;
    }
}
```

```cpp unreal file=Beacon.h
#pragma once
#include "CoreMinimal.h"
#include "Cooldown.h"
#include "Simulated.h"
#include "Beacon.generated.h"

UCLASS()
class ABeacon : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FCooldown Blink;
	UPROPERTY(EditAnywhere) FCooldown Alarm;
	UPROPERTY() bool bLit = false;
	UPROPERTY() int32 Alarms = 0;

	SIMULATE() void Pulse()
	{
		Blink.Step();
		Alarm.Step();
		if (Blink.Use()) bLit = !bLit;
		if (Alarm.Use()) Alarms++;
	}
};
```

- **Its fields are the match's**, as the script's own are: predicted, rolled back and the same on every machine.
- **Nothing in it runs by itself.** Your {{tick-method}} calls it, so the order is the one you read there. A cooldown whose
  step you never call never ends.
- **Each field is one of its own.** `blink` and `alarm` count apart, and so do two beacons.

:::unity
`[Serializable]` lets the Inspector set each object's `reload.length`, as in any Unity script.
:::

:::godot
The Inspector doesn't show a field of a class. Give the script an exported field, and set it as the node spawns:
`reload.length = reload_time`, in a function on `spawned`.
:::

:::godot-csharp
Godot can't export a struct. Give the script an `[Export]` field, and set it as the node spawns:
`Reload.Length = ReloadTime;`, in an `[On<Events.Spawned>]` method.
:::

:::unreal
`EditAnywhere` on both the struct's field and the Actor's lets the Details panel set each Actor's `Reload.Length`.
:::

## One that uses others, and its object

One can hold another, and one can be handed the object it's on. Take the object as the base type, and any script can
use it. This one makes whatever has it hop:

```csharp unity allow=PCS0903
using System;

[Serializable]
public struct Hop
{
    public Cooldown rest;
    public float height;
    public int hops;

    public void Tick(SimulatedIdentity owner)
    {
        rest.Tick();
        if (!rest.Use()) return;
        hops++;
        owner.transform.position += Vector3.up * height;
    }
}
```

```gdscript godot file=hops.gd
class_name Hops
extends SimulatedIdentity


class Hop:
	var rest := Modules.Cooldown.new(2.0)
	var height := 0.5
	var hops := 0

	func step(owner: SimulatedIdentity) -> void:
		rest.step()
		if not rest.use():
			return
		hops += 1
		owner.position.y += height
```

```csharp godot-csharp file=Hop.cs
public struct Hop
{
    public Cooldown Rest;
    public float Height;
    public int Hops;

    public void Tick(SimulatedIdentity owner)
    {
        Rest.Tick();
        if (!Rest.Use()) return;
        Hops++;
        owner.Position += Vector3.Up * Height;
    }
}
```

```ts web file=hop.ts
import { Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Hop {
    rest = new Cooldown(2);
    height = 0.5;
    hops: i32 = 0;

    tick(owner: Simulated): void {
        this.rest.tick();
        if (!this.rest.use()) return;
        this.hops++;
        owner.position = owner.position.add(new Vec3(0, this.height, 0));
    }
}
```

```cpp unreal file=Hop.h
#pragma once
#include "CoreMinimal.h"
#include "Cooldown.h"
#include "Simulated.h"
#include "Hop.generated.h"

USTRUCT(BlueprintType)
struct FHop
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FCooldown Rest;
	UPROPERTY(EditAnywhere) float Height = 50;
	UPROPERTY() int32 Hops = 0;

	void Step(ASimulatedActor* Owner)
	{
		Rest.Step();
		if (!Rest.Use()) return;
		Hops++;
		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0, 0, Height));
	}
};
```

A frog has one, and hands itself over:

```csharp unity file=Frog.cs
public class Frog : SimulatedIdentity
{
    public Hop hop = new Hop { rest = new Cooldown { length = 2 }, height = 0.5f };

    [Simulate]
    void Move() => hop.Tick(this);
}
```

```gdscript godot file=frog.gd
class_name Frog
extends SimulatedIdentity

var hop := Hops.Hop.new()


#@simulate
func _move(_delta: float) -> void:
	hop.step(self)
```

```csharp godot-csharp file=Frog.cs
public partial class Frog : SimulatedIdentity
{
    public Hop Hop = new Hop { Rest = new Cooldown { Length = 2 }, Height = 0.5f };

    [Simulate]
    void Move() => Hop.Tick(this);
}
```

```ts web file=frog.ts
import { simulate, Simulated } from "@purrnet/cheetah";
import { Hop } from "./hop.js";

export class Frog extends Simulated {
    hop = new Hop();

    @simulate move() { this.hop.tick(this); }
}
```

```cpp unreal file=Frog.h
#pragma once
#include "CoreMinimal.h"
#include "Hop.h"
#include "Simulated.h"
#include "Frog.generated.h"

UCLASS()
class AFrog : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FHop Hop;

	SIMULATE() void Move() { Hop.Step(this); }
};
```

It can keep the object too, in a field of the same base type, and test which class it is.

:::unity
`if (owner is Frog frog)` and `owner.TryGetComponent(out Frog frog)` both give the script, to read and change.
:::

:::godot
Test it with `if owner is Frog:`, then read and change it as `(owner as Frog).hop`. The base type is
`SimulatedIdentity2D` in 2D.
:::

:::godot-csharp
`if (owner is Frog frog)` gives the script, to read and change. The base type is `SimulatedIdentity2D` in 2D.
:::

:::web
`if (owner instanceof Frog)` lets the lines in it read and change `owner.hop`.
:::

:::unreal
`if (AFrog* Frog = Cast<AFrog>(Owner))` gives the Actor, to read and change.
:::

**Moving the object through the parameter has a cost.** The game can't tell which object that is, so the method runs on
one thread. That's fine for a few objects. For thousands, give back how far to move, and let the script move itself.

:::unity
The build says it with a hint (PCS0903) at the line that moves the object.
:::

## Many of them

Several go in an array, as any value does:

```csharp unity
public class Caster : SimulatedIdentity
{
    public Cooldown[] spells = new Cooldown[4];
    public int casts;

    [Simulate]
    void Step()
    {
        for (int i = 0; i < spells.Length; i++)
        {
            spells[i].Tick();
            if (spells[i].Use()) casts++;
        }
    }
}
```

```gdscript godot file=caster.gd
class_name Caster
extends SimulatedIdentity

var spells: Array[Modules.Cooldown] = [Modules.Cooldown.new(1.0), Modules.Cooldown.new(5.0)]
var casts := 0


#@simulate
func _step(_delta: float) -> void:
	for spell in spells:
		spell.step()
		if spell.use():
			casts += 1
```

```csharp godot-csharp file=Caster.cs
public partial class Caster : SimulatedIdentity
{
    public Cooldown[] Spells = new Cooldown[4];
    public int Casts;

    [Simulate]
    void Step()
    {
        for (int i = 0; i < Spells.Length; i++)
        {
            Spells[i].Tick();
            if (Spells[i].Use()) Casts++;
        }
    }
}
```

```ts web file=caster.ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Caster extends Simulated {
    spells = [new Cooldown(1), new Cooldown(5)];
    casts: i32 = 0;

    @simulate step() {
        for (const spell of this.spells) {
            spell.tick();
            if (spell.use()) this.casts++;
        }
    }
}
```

```cpp unreal file=Caster.h
#pragma once
#include "CoreMinimal.h"
#include "Cooldown.h"
#include "Simulated.h"
#include "Caster.generated.h"

UCLASS()
class ACaster : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TArray<FCooldown> Spells;
	UPROPERTY() int32 Casts = 0;

	SIMULATE() void Step()
	{
		for (FCooldown& Spell : Spells)
		{
			Spell.Step();
			if (Spell.Use()) Casts++;
		}
	}
};
```

:::unity godot-csharp
## Generic ones, and callbacks

A struct can be generic, and it can call code you hand it, or keep it in an `Action` or `Func` field:

```csharp unity allow=PCS0936
using System;

[Serializable]
public struct Best<T> where T : struct
{
    public T value;
    public int changes;

    public void Set(T next)
    {
        value = next;
        changes++;
    }
}

[Serializable]
public struct Countdown
{
    public float left;

    public void Tick(Action done)
    {
        if (left <= 0) return;
        left -= Match.deltaTime;
        if (left <= 0) done();
    }
}

public class Bomb : SimulatedIdentity
{
    public Countdown fuse = new Countdown { left = 3 };
    public Best<int> score;
    public Best<Vector3> spot;

    [Simulate]
    void Burn() => fuse.Tick(() =>
    {
        score.Set(10);
        spot.Set(transform.position);
    });
}
```

```csharp godot-csharp file=Bomb.cs allow=PCS0936
using System;

public struct Best<T> where T : struct
{
    public T Value;
    public int Changes;

    public void Set(T next)
    {
        Value = next;
        Changes++;
    }
}

public struct Countdown
{
    public float Left;

    public void Tick(Action done)
    {
        if (Left <= 0) return;
        Left -= Match.DeltaTime;
        if (Left <= 0) done();
    }
}

public partial class Bomb : SimulatedIdentity
{
    public Countdown Fuse = new Countdown { Left = 3 };
    public Best<int> Score;
    public Best<Vector3> Spot;

    [Simulate]
    void Burn() => Fuse.Tick(() =>
    {
        Score.Set(10);
        Spot.Set(Position);
    });
}
```

A method that calls handed code runs on one thread, which a hint says (PCS0936). Where a `bool` says the same, as
`Use()` does, give that back instead: it's as short, and costs nothing.
:::

## Which way to share

| What you share | Write |
|---|---|
| Values and the code that changes them, in scripts with nothing else in common | A type like the ones on this page |
| A calculation that keeps nothing | A static function, called from anywhere |
| Fields and methods every script of a kind has | [A base class](inheritance.md) |
| Behavior that runs by itself on objects of many kinds | A script of its own on the object ([Code over many objects](scripts.md#code-over-many-objects)) |

:::web
A calculation can also be a function of a module, or a method of a constant object. The page and the match call the same one:

```ts web file=tank.ts
import { Simulated, simulate, view, type i32 } from "@purrnet/cheetah";

export const wrap = (angle: number) => angle > Math.PI ? angle - Math.PI * 2 : angle;

export function hurt(tank: Tank, by: i32) {
    tank.hp = Math.max(0, tank.hp - by);
}

export class Tank extends Simulated {
    hp: i32 = 100;
    angle = 0;

    @simulate turn() {
        this.angle = wrap(this.angle + 0.1);
        if (this.position.y < 0) hurt(this, 1);
    }

    @view draw() { document.title = `${wrap(this.angle + 1)}`; }
}
```

- One that changes the match, like `hurt`, is for simulated code. One that uses the page, like `document`, is for the page.
- A value that changes can't be a `let` of the module: make it a static field of a `Simulated` class.
:::

:::unreal
A Blueprint shares calculations with a Function Library or a macro. A Blueprint struct has no functions, so what keeps
values between ticks is a `USimulatedComponent`, or a C++ struct the Actor steps in C++.
:::

## Refused

:::unity godot-csharp
- **`[Simulate]`, `[On<T>]` or `[Command]` on a method of the struct** (PCS0039): only a script's methods run by
  themselves. Call the struct's from one.
- **A C# `event` in the struct** (PCS0132): give back what happened, or keep an `Action` in a field.
:::

:::unity
- **`Destroy(owner)`** (PCS0512): that would take only the script off the object. Write `Destroy(owner.gameObject)`.
:::

:::godot
- **A shared class in a script that isn't simulated**, such as one that extends `RefCounted` (PGD0123): make the script
  extend `SimulatedIdentity`. It needs no node.
- **A class that extends another** (PGD0123): give it a field that holds one.
- **A `Callable` handed to a function** (PGD0056): give back what happened, as `use()` does.
:::

:::web
- **A generic class or function, or a function handed to a method** (PTS0001): write it for the type it holds, and give
  back what happened, as `use()` does.
:::

:::unreal
- **`TFunction`, `TFunctionRef` and templates of your own** (PUE0004): write the struct for the type it holds, and give
  back what happened, as `Use()` does.
:::
