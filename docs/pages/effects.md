---
title: Effects
features: [views-separation]
---

An explosion, a muzzle flash, a hit's sparks: each is something only this machine shows, so you make it in a View
where its cause is (see [What only this machine shows](views.md)). Each machine makes it once, after the tick has run
there, where the match has your object. The match doesn't keep it: it is no entity, and it isn't rolled back, sent
or checked.

```csharp unity
public partial class Cannon : SimulatedIdentity
{
    public GameObject muzzleFlash;   // a prefab of particles and a sound, set in the Inspector
    public int ticks;

    [Simulate]
    void Fire()
    {
        ticks += 1;
        if (ticks % 30 != 0) return;
        View(() =>
        {
            if (muzzleFlash != null)
            {
                var fx = Instantiate(muzzleFlash, transform.position, transform.rotation);
                fx.transform.localScale = Vector3.one * 2f;
                Destroy(fx, 3f);
            }
        });
    }
}
```

```gdscript godot file=cannon.gd
class_name Cannon
extends SimulatedIdentity

@export var _muzzle_flash: PackedScene   # particles and a sound: this machine's, so its name starts with _
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _fire)


func _fire(_delta: float) -> void:
	ticks += 1
	if ticks % 30 != 0:
		return
	var at := global_position
	Simulated.view(func():
		var fx := _muzzle_flash.instantiate() as Node3D
		get_tree().current_scene.add_child(fx)
		fx.global_position = at
	)
```

```csharp godot-csharp file=Cannon.cs
public partial class Cannon : SimulatedIdentity
{
    [Export] public PackedScene MuzzleFlash;   // particles and a sound
    public int Ticks;

    [Simulate]
    void Fire()
    {
        Ticks += 1;
        if (Ticks % 30 != 0) return;
        Vector3 at = GlobalPosition;
        View(() =>
        {
            var fx = MuzzleFlash.Instantiate<Node3D>();
            GetTree().CurrentScene.AddChild(fx);
            fx.GlobalPosition = at;
        });
    }
}
```

```ts web
import { simulate, Simulated, View, type i32 } from "@purrnet/cheetah";
import { muzzleFlash } from "./effects.js";

export class Cannon extends Simulated {
    ticks: i32 = 0;

    @simulate fire() {
        this.ticks += 1;
        if (this.ticks % 30 !== 0) return;
        const at = this.position;
        View(() => muzzleFlash(at));
    }
}
```

```ts web support file=effects.ts
export function muzzleFlash(_at: { x: number; y: number; z: number }) {}
```

```cpp unreal
UCLASS()
class ACannon : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<UParticleSystem> MuzzleFlash;   // set in Details
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Boom;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Fire()
	{
		Ticks++;
		if (Ticks % 30 != 0) return;
		ShowFlash(GetActorLocation(), GetActorRotation());
	}

	VIEW_CALL() UFUNCTION() void ShowFlash(const FVector& At, const FRotator& Way)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, MuzzleFlash, At, Way, FVector(2));
		UGameplayStatics::PlaySoundAtLocation(this, Boom, At);
	}
};
```

What a View reads of the match is as it is at the View's line: the object's place is where the match has it, and a
loop's counter is that pass's. A View inside a loop runs once each time the loop passes it.

:::unity godot-csharp
The class is `partial`, as any simulated class with a View is: the lambda becomes a method of a part of the class
made for you.
:::
:::unity
The field stays Unity's, and the build checks what the Inspector put in it (below). A View in a method that
`Invoke("Explode", fuse)` runs later runs when that method does, as in any other method. A View written just before
`Destroy(gameObject)` still runs: what it reads (`transform.position`, the prefab field) is copied at its line, so a
barrel that destroys itself as it explodes still shows the explosion where it stood.
:::
:::godot
The scene is kept in a field whose name starts with `_`, as it is this machine's. The effect is made under the
current scene, so it stays where it was made and plays out on its own.
:::
:::unreal
The method that makes the effect is marked `VIEW_CALL()`, and what it's called with is worked out at the call. Hand it the
place, as above: a barrel that destroys itself as it explodes still shows the explosion where it stood. A Niagara system is
spawned the same way, by `UNiagaraFunctionLibrary::SpawnSystemAtLocation`.

`SpawnActor` in such a method makes a plain Actor of this machine's (a decal, a shell that falls under Chaos). A simulated
Actor is made by `Match::Spawn`, in the match's code.
:::

:::unity
## Written in the match

Left in a simulated method outside a View, an `Instantiate` that is only for showing is an error that says to wrap
it, its test that the field is set with it (your IDE's fix and **Make Simulated** wrap it for you). It is taken for
one where all of these hold:

- **What you hand it is a field of the class** (or of a class it derives from) that you set in the Inspector, typed
  `GameObject` or one of Unity's components (`ParticleSystem`, `AudioSource`, `Light`, a plain `MonoBehaviour` of
  yours): `public GameObject hitEffect;`, `public ParticleSystem muzzleFlash;`.
- **What it makes is asked only Unity's things**: nothing at all (`Instantiate(hitEffect, transform.position,
  Quaternion.identity);`), or Unity's on the lines after, in a local: `fx.transform.SetParent(...)`,
  `Destroy(fx, 2f)`, `fx.GetComponent<ParticleSystem>().Play()`,
  `Instantiate(shotSound, transform).Play()`. Those lines play with it.
- **No other line of your simulated code names the field**, except a test that it is set:
  `if (hitEffect != null) Instantiate(hitEffect, ...);`.

## When the Inspector decides

A `GameObject` field whose `Instantiate` asks nothing of what it makes could hold an enemy's prefab or a puff of
smoke: the code doesn't say which. Then the Inspector does, object by object, as in Unity:

```csharp unity fragment
public partial class Gun : SimulatedIdentity
{
    public GameObject shot;   // a bullet's prefab on one gun, a muzzle flash's on another
    public int ticks;

    [Simulate]
    void Fire()
    {
        ticks += 1;
        if (ticks % 30 != 0 || shot == null) return;
        var made = Instantiate(shot, transform.position, transform.rotation);
        Destroy(made, 1f);
    }
}
```

- Where `shot` holds a prefab of the match's (a simulated class at its root, or the match's objects under it), the
  line makes an entity of the match, and `Destroy(made, 1f)` destroys it a second of the match's time on.
- Where it holds a prefab with none (particles, a sound, a light), the line is an effect: made once on each machine,
  as a View is, and Unity's own `Destroy` takes it away.
- Where it holds nothing, `shot == null` is true, as in Unity. It is false for an effect too: the build writes a mark in
  the field for one, so the match knows it is set without keeping Unity's object.

Two Guns of one class may hold different kinds, and each does what Unity does. The IDE says so at the line
(PCS0924); until it is decided how such a line is written, it stays where you wrote it. What both can answer, so the
Inspector still decides:

- nothing (`Instantiate(shot);`, `Instantiate(shot, p, r);`), or made under the object's own Transform
  (`Instantiate(shot, transform)`);
- `Destroy` of it, now or after a time, on the lines right after it (`Destroy(made, 1f);`) or around it
  (`Destroy(Instantiate(shot, p, r), 1f);`);
- its place set on those lines (`made.transform.position = ...`, its `rotation` or its `localScale`);
- a test that the field is set, anywhere (`if (shot == null) return;`).

It costs the match one comparison where the line runs, and the field's prefab in the entity, as a spawner's.

## When it is one alone

- **A spawn**: a field typed by your simulated class (`public Bullet shot;`); what is made kept in a field, handed on,
  or asked something of the match's (`lastShot = Instantiate(shot, ...);`, `Instantiate(shot).GetComponent<Bullet>()`);
  made under another object's Transform (`Instantiate(crate, hold)`); the field named by another line
  (`other = shot;`); or a class that isn't `partial` (an effect needs the part the package writes).
- **An effect**: a field typed by one of Unity's components (`public ParticleSystem shot;`), or what is made asked
  Unity's things (`made.transform.SetParent(...)`, `made.GetComponent<ParticleSystem>().Play()`).

The build checks what you set in the Inspector against what the code makes: an effect's field set to a prefab with a
simulated class (or to one of the scene's simulated objects) is an error that says which object, which field and the
line to write, `public Enemy enemyPrefab;` with the class the prefab's root has; a spawn's field set to a prefab with
no simulated class says how to make it an effect; and a field the Inspector decides, set to one of the scene's
simulated objects, says to set it to a prefab.

## Refused, with what to write

- `if (hitEffect == null) return;` before an effect alone: the match doesn't keep its field, so it can't ask whether it
  is set. Test it where the effect is made, in the View: `View(() => { if (hitEffect != null) Instantiate(hitEffect,
  ...); });`.
- One of Unity's components made where it is no effect (its field named by another line, or what it makes asked
  something of the match's): the message names the line that kept it from being one.
- An element of a list or an array (`Instantiate(hitEffects[i], ...)`), a local or another object's field: keep the
  prefab in a field of the class.
:::

## Good to know

:::unity
- An effect whose objects have a `Rigidbody` of Unity's own moves under Unity's physics as in any Unity project, and
  lands on the level's colliders: the package leaves Unity's physics as your project has it (see
  [Physics](physics.md#what-unity-sees-of-the-simulations-objects)).
:::
- This machine's own scripts (a HUD, a camera, a plain script) make what they like, as always: they aren't part of the
  match.
