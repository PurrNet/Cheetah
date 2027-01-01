---
title: What only this machine shows
features: [views-separation, events-local-verified, view-calls]
---

Your simulated code is the match: it runs the same on every machine, rolled back and checked. What a machine shows
(an animation, a sound, a UI panel, particles) is that machine's, and you write it apart from the match. A
{{simulated-class}} holds both: the match's fields and code, and beside them what this machine shows of it.

```csharp unity
public struct Damage : IEvent
{
    public int amount;
}

public partial class Knight : SimulatedIdentity
{
    public int hp = 10;
    public Animator animator;
    public AudioSource hitSound;
    public GameObject gameOverPanel;
    public DeathScreen deathScreen;                              // a plain script of yours

    [On<Damage>] void Hurt(Damage d)                             // the match
    {
        hp -= d.amount;
        View(() => animator.SetTrigger("Hit"));                  // this machine, once the tick has run there
        if (hp <= 0) View(verified: true, () => deathScreen.Open());   // ...once the server confirmed the tick
    }

    [On<Damage>, Local] void ShowHurt(Damage d) => hitSound.Play();    // this machine, when it hears the event

    [View] void Show() => gameOverPanel.SetActive(hp <= 0);      // this machine, every frame
}
```

```gdscript godot file=knight.gd
class_name Knight
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 10


#@on(damaged)   # the match
func _hurt(amount: int) -> void:                       # the match
	hp -= amount
	Simulated.view(func(): (get_node("AnimationPlayer") as AnimationPlayer).play("hit"))   # once the tick has run here
	if hp <= 0:
		Simulated.view_verified(func(): (get_node("DeathScreen") as Control).show())       # ...once the server confirmed it


#@on(damaged) @local   # this machine, when it hears the event
func _show_hurt(_amount: int) -> void:                 # this machine, when it hears the event
	(get_node("HitSound") as AudioStreamPlayer3D).play()


func _process(_delta: float) -> void:                  # every frame
	(get_node("GameOver") as Control).visible = hp <= 0
```

```csharp godot-csharp file=Knight.cs
public struct Damage : IEvent
{
    public int Amount;
}

public partial class Knight : SimulatedIdentity
{
    public int Hp = 10;
    [Export] public AnimationPlayer Animator;
    [Export] public AudioStreamPlayer3D HitSound;
    [Export] public Control GameOverPanel;
    [Export] public DeathScreen DeathScreen;                     // a plain Godot script of yours

    [On<Damage>] void Hurt(Damage d)                             // the match
    {
        Hp -= d.Amount;
        View(() => Animator.Play("hit"));                        // this machine, once the tick has run there
        if (Hp <= 0) View(verified: true, () => DeathScreen.Open());   // ...once the server confirmed the tick
    }

    [On<Damage>, Local] void ShowHurt(Damage d) => HitSound.Play();    // this machine, when it hears the event

    [View] void UpdateGameOver() => GameOverPanel.Visible = Hp <= 0;       // this machine, every frame
}
```

```ts web
import { local, MatchEvent, on, Simulated, verified, view, View, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { deathScreen, gameOverPanel, hitSound, playHit } from "./ui.js";

export class Damage extends MatchEvent {
    amount: i32 = 1;
}

export class Knight extends Simulated {
    hp: i32 = 10;

    @on(Damage) hurt(d: Damage) {                              // the match
        this.hp -= d.amount;
        View(() => playHit(this));                             // this machine, once the tick has run there
        if (this.hp <= 0) View({ verified: true }, () => deathScreen.open());  // ...once the server confirmed the tick
    }

    @on(Damage) @local showHurt(d: Damage) {                   // this machine, when it hears the event
        hitSound.play();
    }

    @view show(model: Object3D) {                              // this machine, every frame
        gameOverPanel.hidden = this.hp > 0;
    }
}
```

```csharp unity support
public class DeathScreen : MonoBehaviour
{
    public void Open() { }
}
```

```csharp godot-csharp support file=DeathScreen.cs
public partial class DeathScreen : Control
{
    public void Open() { }
}
```

```ts web support file=ui.ts
export const hitSound = { play() {} };
export const deathScreen = { open() {} };
export const gameOverPanel = { hidden: true };
export function playHit(_knight: object) {}
```

```cpp unreal
USTRUCT()
struct FDamage : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 0;
};

UCLASS()
class AKnight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimMontage> Flinch;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> HitSound;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UUserWidget> DeathScreen;                 // a widget of yours

	AKnight()
	{
		Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
		Mesh->SetupAttachment(RootComponent);
	}

	ON(Damage) void Hurt(const FDamage& Damage)                      // the match
	{
		Hp -= Damage.Amount;
		PlayHit();                                                   // this machine, once the tick has run there
		if (Hp <= 0) ShowDeath();                                    // ...once the server confirmed the tick
	}

	VIEW_CALL() UFUNCTION() void PlayHit() { Mesh->GetAnimInstance()->Montage_Play(Flinch); }
	VIEW_CALL(Verified) UFUNCTION() void ShowDeath() { DeathScreen->AddToViewport(); }

	ON(Damage, Local) UFUNCTION() void ShowHurt(const FDamage& Damage)   // this machine, when it hears the event
	{
		UGameplayStatics::PlaySoundAtLocation(this, HitSound, GetActorLocation());
	}

	virtual void Tick(float DeltaSeconds) override                   // this machine, every frame
	{
		Super::Tick(DeltaSeconds);
		Mesh->SetVisibility(Hp > 0);
	}
};
```

:::unity web godot-csharp
- **`View(() => ...)`**, where the cause is: each machine runs the lambda once, after the tick has run there, as it
  predicts it; with `verified: true`, once the server has confirmed the tick. What the lambda reads of the match is
  copied at the line it stands on, and it changes nothing of the match. It runs once, so what a machine that joins
  later must see goes in a {{view-method}}.
:::

:::unreal
- **A method marked `VIEW_CALL()`**, called where the cause is: each machine runs it once, after the tick has run there, as
  it predicts it; `VIEW_CALL(Verified)` once the server has confirmed the tick. What it's called with is worked out at that
  line. It runs once, so what a machine that joins later must see goes in `Tick`. C++ has no way to run a lambda of a method
  that only the match runs, so an effect always has a method.
:::
- **A {{local-handler}}** hears an event of the match on this machine, as this machine predicted the tick: a rollback
  may take it back, so let it start an effect, not count. A {{verified-handler}} hears it once the server confirmed
  the tick. Network rollback can't take that confirmation back. Playing a [recording](testing.md)
  can deliver the event again.
- **A {{view-method}}** runs on this machine every frame, reading the match's fields as this frame has them: a health
  bar, a panel shown while something is true, a model's wobble.
- **A {{local-field}}** is this machine's: never sent, rolled back or checked. Only this machine's code reads and
  writes it.
:::unity
- **One GameObject shows several entities over a match.** When an entity goes, its object goes to sleep in a pool,
  and the next entity of that prefab wakes it again: `Awake` runs once, `OnEnable` and `OnDisable` each time, and
  `OnDestroy` not at all until the match stops. An instance `[Local]` field keeps its value across frames, even
  when only a `[View]` uses it. After `OnDisable` sees the departing entity, the pool clears the field to its
  type's default before the next entity wakes. For example, `[Local] public List<int> log = new List<int>();`
  becomes `null`. Reusing the object skips both the field initializer and `Awake`. In a `[View]` or
  `[On<Damage>, Local]` handler, use `log ??= new List<int>();` before `log.Add(d.amount);` so each entity
  gets its own list.
- A plain `MonoBehaviour` beside it on the object keeps what the last entity left. Reset it in
  `OnEnable`, and let go of what it made (a material, a mesh, a subscription) in `OnDisable`, which still knows the
  entity that went.
:::
:::unity godot-csharp
- A class with a `View(...)` is `partial`: each lambda becomes a method of a part of the class made for you. Your IDE
  offers to add the word.
- Inside `View(...)`, call any helper that only shows: `View(() => Flash());` needs no mark on `Flash`. One that changes
  the match is refused there (PCS0543): call it before the `View`. See [Methods with no mark](scripts.md#methods-with-no-mark).
:::
:::godot
- **`Simulated.view(func(): ...)`**, where the cause is: each machine runs the lambda once, after the tick has run
  there, as it predicts it; **`Simulated.view_verified(func(): ...)`** runs it once the server has confirmed the tick.
  What the lambda reads of the match is copied at its line, and it changes nothing of the match.
- Godot's events are signals, and the line above a function says which one runs it: `#@on(damaged)` in the match,
  `#@on(damaged) @local` on this machine as it predicts the tick, and `#@on(damaged) @local @verified` once the server
  confirmed it.
:::

## Show or hide an object

Keep a field of the match that says which object is seen, and set both from it in a {{view-method}}:

```csharp unity
public class Racket : SimulatedIdentity
{
    public bool raised;              // the match's
    public GameObject racketUp;      // two children, one for each pose
    public GameObject racketDown;

    [Command, WithOwnership] public void Lift(bool up) => raised = up;

    [View]
    void ShowPose()                  // this machine, every frame
    {
        racketUp.SetActive(raised);
        racketDown.SetActive(!raised);
    }
}
```

```gdscript godot file=racket.gd
class_name Racket
extends SimulatedIdentity

var raised := false                      # the match's


#@command @with_ownership
func lift(up: bool) -> void:
	raised = up


func _process(_delta: float) -> void:    # this machine, every frame
	(get_node("RacketUp") as Node3D).visible = raised
	(get_node("RacketDown") as Node3D).visible = not raised
```

```csharp godot-csharp file=Racket.cs
public partial class Racket : SimulatedIdentity
{
    public bool Raised;                  // the match's
    [Export] public Node3D RacketUp;     // two children, one for each pose
    [Export] public Node3D RacketDown;

    [Command, WithOwnership] public void Lift(bool up) => Raised = up;

    [View]
    void ShowPose()                      // this machine, every frame
    {
        RacketUp.Visible = Raised;
        RacketDown.Visible = !Raised;
    }
}
```

```ts web
import { command, Simulated, view, withOwnership } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Racket extends Simulated {
    raised = false;                      // the match's

    @command @withOwnership lift(up: boolean) {
        this.raised = up;
    }

    @view show(model: Object3D) {        // this machine, every frame
        model.getObjectByName("RacketUp")!.visible = this.raised;
        model.getObjectByName("RacketDown")!.visible = !this.raised;
    }
}
```

```cpp unreal
UCLASS()
class ARacket : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() bool bRaised = false;                                 // the match's
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Up;   // two components, one for each pose
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Down;

	ARacket()
	{
		Up = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Up"));
		Up->SetupAttachment(RootComponent);
		Down = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Down"));
		Down->SetupAttachment(RootComponent);
	}

	COMMAND(WithOwnership) void Lift(bool bUp) { bRaised = bUp; }

	virtual void Tick(float DeltaSeconds) override                    // this machine, every frame
	{
		Super::Tick(DeltaSeconds);
		Up->SetVisibility(bRaised);
		Down->SetVisibility(!bRaised);
	}
};
```

Every frame shows the field as it is now: from this machine's first frame, for a player who joins later, and after a
prediction the server didn't agree with. Code that runs once, when the field changes, misses all three. Keep that for what
plays once, such as a sound.

:::unity
That goes for `View(() => racketUp.SetActive(raised))`, a `[ViewCall]` method and an `[OnChanged(nameof(raised)), Local]`
one: each runs once.
:::

This only shows and hides. When another object has to feel it (a collider that should stop touching, simulated code that
should stop), it's the match's to change, in your simulated code.

:::unity
There, call `SetActive` in your simulated code: see [Turning objects off](active.md#show-or-hide-a-child).
The build warns when an object you hide this way has a collider that still touches. If that's what you want, turn off its
`Renderer` instead of the object.
:::

## Motion between ticks is drawn for you

The match runs a fixed number of ticks a second, and the screen draws more frames than that. Each frame, what you read of
the match is already blended between its last two ticks, so you never write that smoothing yourself:

| Where the value is | What a frame sees |
|---|---|
| A simulated object's position, rotation and scale | Blended. After a wrong prediction, position and rotation also ease to the right place |
| A field with a decimal number, a vector of them, a rotation or a color | Blended |
| Such a field inside a struct that is itself a field | Blended |
| A whole number or a vector of them, a bool, an enum or text | The latest tick's value |
| **Anything in a list, an array, a map or a set**, decimal numbers and vectors too | The latest tick's value |

**So a whole number or a bool changes before the object gets there.** On the frame where `grounded` turns true, the character
is still drawn a little above the floor, up to a tick behind. A landing effect placed at the object's position, or a test that
reads both, sees them disagree. Compare the two in simulated code, where they are of the same tick, and keep the answer
in a field.

**What another player spawns is drawn from where it began.** Their input reaches your machine a moment late, so a ball they
kicked has already flown some way when you first hear of it. It still appears where they kicked it, then catches up with
where the match has it, 180 ms at most. It takes the straight way there, so a ball that bounced meanwhile cuts that corner.
To show one where it already is instead, [snap it](spawning.md#teleporting) as it spawns, in the match's early spawned event.

A collection isn't blended because its items come and go: item 3 may be another thing than item 3 of the tick before.
Something that moves and is kept in one is therefore drawn in steps, 30 times a second at 30 ticks.

:::unity godot-csharp web
A [state that is a class](state-machines.md) is blended while it's of the same class. When it changes to another, a frame
sees the new state's own values at once.
:::

**Make each thing that moves a simulated object of its own.** Thrown crates are the usual case. Instead of one list with
every crate's position, spawn a crate for each:

```csharp unity
public class ThrownCrate : SimulatedIdentity
{
    public Vector3 velocity;

    [Simulate]
    void Fly()
    {
        velocity += Vector3.down * 9.81f * Match.deltaTime;
        transform.localPosition += velocity * Match.deltaTime;   // every frame draws it between two ticks
    }
}
```

```gdscript godot file=thrown_crate.gd
class_name ThrownCrate
extends SimulatedIdentity

var velocity := Vector3.ZERO


#@simulate
func _fly(delta: float) -> void:
	velocity += Vector3.DOWN * 9.81 * delta
	position += velocity * delta                             # every frame draws it between two ticks
```

```csharp godot-csharp file=ThrownCrate.cs
public partial class ThrownCrate : SimulatedIdentity
{
    public Vector3 Velocity;

    [Simulate]
    void Fly()
    {
        Velocity += Vector3.Down * 9.81f * Match.DeltaTime;
        Position += Velocity * Match.DeltaTime;              // every frame draws it between two ticks
    }
}
```

```ts web
import { Match, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class ThrownCrate extends Simulated {
    velocity = Vec3.zero;

    @simulate fly() {
        this.velocity = this.velocity.add(new Vec3(0, -9.81 * Match.deltaTime, 0));
        this.position = this.position.add(this.velocity.scale(Match.deltaTime));   // every frame draws it between two ticks
    }
}
```

```cpp unreal
UCLASS()
class AThrownCrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Velocity = FVector::ZeroVector;

	SIMULATE() void Fly()
	{
		Velocity += FVector(0, 0, -981) * Match::DeltaTime();
		AddActorWorldOffset(Velocity * Match::DeltaTime());  // every frame draws it between two ticks
	}
};
```

[Spawn](spawning.md) one when it's thrown, and visit them all with {{find-all}}. A crate that lies still costs little to
keep. A body of the match's [physics](physics.md) is blended the same way.

- **Keep a position in decimal numbers.** One kept as whole millimeters or whole degrees is shown in steps. The match
  gives every machine the same decimal results, so there's no need to round for that.
- **Keep an angle as a rotation**, or [mark the field](#smooth-corrections-on-a-model-you-place-yourself). A plain number
  going from 359 to 1 is blended through 180.
- **A jump on purpose**, like a teleport or a round starting over, is blended too. {{snap}} shows the new place at once.
- **Collections stay right for what doesn't move**: scores, an inventory, which walls are broken.

## Smooth corrections on a model you place yourself

The simulation already smooths prediction errors on the position and rotation of simulated transforms and physics
bodies. If the engine places the model for you, there's nothing to add. Scale gets ordinary interpolation between ticks.

For a model you place yourself, mark the **match fields** that hold its position and rotation. Suppose your
simulation tracks the tip of a crane. Here's how to place a visual child called Hook at that tip every frame.

```csharp unity
public class Crane : SimulatedIdentity
{
    [Position] public Vector3 tip;
    [Rotation] public Quaternion turn = Quaternion.identity;
    public Transform hook;

    [View] void Show()
    {
        hook.localPosition = tip;
        hook.localRotation = turn;
    }
}
```

```gdscript godot file=crane.gd
class_name Crane
extends SimulatedIdentity

#@position
var tip := Vector3.ZERO
#@rotation
var turn := Quaternion.IDENTITY


func _process(_delta: float) -> void:
	var hook: Node3D = $Hook
	hook.position = tip
	hook.quaternion = turn
```

```csharp godot-csharp file=Crane.cs
public partial class Crane : SimulatedIdentity
{
    [Position] public Vector3 Tip;
    [Rotation] public Quaternion Turn = Quaternion.Identity;
    [Export] public Node3D Hook;

    [View] void UpdateHook()
    {
        Hook.Position = Tip;
        Hook.Quaternion = Turn;
    }
}
```

```ts web
import { position, Quat, rotation, Simulated, Vec3, view } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Crane extends Simulated {
    @position tip = Vec3.zero;
    @rotation turn = Quat.identity;

    @view show(model: Object3D) {
        const hook = model.getObjectByName("Hook")!;
        const p = this.tip, q = this.turn;
        hook.position.set(p.x, p.y, p.z);
        hook.quaternion.set(q.x, q.y, q.z, q.w);
    }
}
```

```cpp unreal
UCLASS()
class ACrane : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(meta = (Position)) FVector Tip = FVector::ZeroVector;
	UPROPERTY(meta = (Rotation)) FQuat Turn = FQuat::Identity;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hook;

	ACrane()
	{
		Hook = CreateDefaultSubobject<USceneComponent>(TEXT("Hook"));
		Hook->SetupAttachment(RootComponent);
	}

	virtual void Tick(float DeltaSeconds) override
	{
		Super::Tick(DeltaSeconds);
		Hook->SetRelativeLocationAndRotation(Tip, Turn);
	}
};
```

:::unity godot godot-csharp web
Use a floating-point number or vector for position, and a quaternion or an angle in radians for rotation.
:::
:::unreal
Use an `FVector`, an `FVector2D` or a `float` for `Position`, and an `FQuat` for `Rotation`
(`Turn = FRotator(0, Yaw, 0).Quaternion();`).
:::
Rotations take the shorter arc. A field's name alone has no effect.

When a prediction is wrong, the match corrects immediately. The next frame keeps the hook where you saw it
and eases out the difference. How long that takes follows the connection: half the error is gone in about 0.7 of the time
your machine runs ahead of the server, so some 25 ms at a ping of 10, and never more than 75 ms. The rest goes at a steady speed, so the hook is where the match has
it after about 2.4 times that, 180 ms at most, unless another one adds to it. New motion still shows up as usual.
Read the marked fields directly each frame. Adding another smoothing step would make the hook lag.
Unmarked floating-point fields still blend between ticks but can jump on a correction.

An object that another player's late input spawned eases the same way, from the values the marked fields had in the tick
that made it.

If you use sharding or a prediction range, a marked 2D or 3D position can also determine where the entity is.
The first eligible position takes priority over the transform. Mark the entity's world position first if you
also track a local offset like the crane tip.

:::godot
Each marker goes on the line above its field.
:::
:::unity
For a teleport, call `entity.Snap()` in the match to clear the error and show the new pose immediately.
:::
:::godot-csharp
For a teleport, call `Entity.Snap()` in the match to clear the error and show the new pose immediately.
:::
:::godot
For a teleport, call `Simulated.snap(self)` (or `Simulated.snap(other)` / `Simulated.snap(field)`) in the match to clear the error and show the new pose immediately.
:::
:::web
For a teleport, call `this.snap()` (or `entity.snap()`) in the match to clear the error and show the new pose immediately.
:::
:::unreal
For a teleport, call `TeleportTo(GetActorLocation(), GetActorRotation())` in the match to clear the error and show the new
pose immediately.
:::
:::unity
A `[Verified]` component or singleton in a view still blends between confirmed ticks. It never picks up the
predicted view's remaining error.
:::

## Make corrections softer or sharper

The **correction smoothing** says how softly an object moves to its right place after a wrong prediction: `1`, the default,
adapts to the player's ping, `2` takes twice as long and `0` jumps at once. It covers everything the simulation smooths and
changes only what this machine shows, so each player can have their own.

```csharp unity
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class SmoothingOption : MonoBehaviour
{
    // A slider in your options menu calls this
    public void Set(float value) => PurrRunner.current.correctionSmoothing = value;
}
```

```gdscript godot
extends HSlider

func _ready() -> void:
	value_changed.connect(func(value: float) -> void: Purr.correction_smoothing = value)
```

```csharp godot-csharp
public partial class SmoothingOption : Node
{
    // The value_changed signal of a slider in your options menu calls this
    public void Set(double value) => Session.CorrectionSmoothing = (float)value;
}
```

```ts web fragment
sim.correctionSmoothing = 0.5; // or as the page loads it: Simulation.load(game, { correctionSmoothing: 0.5 })
```

```cpp unreal fragment
GetGameInstance()->GetSubsystem<UPurrMatch>()->SetCorrectionSmoothing(0.5f); // a Blueprint node too
```

:::unity
The value it starts with is **Correction Smoothing** on the `PurrRunner`, under **Advanced Settings**.
:::
:::godot godot-csharp
The value it starts with is **Project Settings > Cheetah > Correction Smoothing**.
:::
:::unreal
The value it starts with is **Project Settings > Plugins > PurrNet Cheetah > Correction Smoothing**.
:::

## Reacting when a field changes

To run code when a simulated field changes, bind a field-change handler instead of polling the previous value. It runs in the match, or on this machine when it hears the change.

```csharp unity
public partial class Forge : SimulatedIdentity
{
    public float heat;
    public int transitions;
    public AudioSource overheatSound;

    [OnChanged(nameof(heat))]
    void OnHeatChanged(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) transitions++;
    }

    [OnChanged(nameof(heat)), Local, Verified]
    void OnHeatVerified(float oldHeat, float newHeat)
    {
        if (newHeat >= 100f && oldHeat < 100f) overheatSound.Play();
    }
}
```

```gdscript godot file=forge.gd
class_name Forge
extends SimulatedIdentity

var heat := 0.0
var transitions := 0


#@on_changed(heat)
func _on_heat_changed(old_heat: float, new_heat: float) -> void:
	if new_heat > old_heat:
		transitions += 1


#@on_changed(heat) @local @verified
func _on_heat_verified(old_heat: float, new_heat: float) -> void:
	if new_heat >= 100.0 and old_heat < 100.0:
		(get_node("OverheatSound") as AudioStreamPlayer3D).play()
```

```csharp godot-csharp file=Forge.cs
public partial class Forge : SimulatedIdentity
{
    public float Heat;
    public int Transitions;
    [Export] public AudioStreamPlayer3D OverheatSound;

    [OnChanged(nameof(Heat))]
    void OnHeatChanged(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) Transitions++;
    }

    [OnChanged(nameof(Heat)), Local, Verified]
    void OnHeatVerified(float oldHeat, float newHeat)
    {
        if (newHeat >= 100f && oldHeat < 100f) OverheatSound.Play();
    }
}
```

```ts web
import { local, onChanged, Simulated, verified, type f32, type i32 } from "@purrnet/cheetah";
import { hitSound } from "./ui.js";

export class Forge extends Simulated {
    heat: f32 = 0;
    transitions: i32 = 0;

    @onChanged("heat")
    onHeatChanged(oldHeat: f32, newHeat: f32) {
        if (newHeat > oldHeat) this.transitions += 1;
    }

    @onChanged("heat") @local @verified
    onHeatVerified(oldHeat: f32, newHeat: f32) {
        if (newHeat >= 100 && oldHeat < 100) hitSound.play();
    }
}
```

```cpp unreal
UCLASS()
class AForge : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Heat = 0;
	UPROPERTY() int32 Transitions = 0;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> OverheatSound;

	ON_CHANGED(Heat) void Count(float Was)
	{
		if (Heat > Was) Transitions++;
	}

	ON_CHANGED(Heat, Local, Verified) UFUNCTION() void Warn(float Was, float Now)
	{
		if (Now >= 100 && Was < 100) UGameplayStatics::PlaySoundAtLocation(this, OverheatSound, GetActorLocation());
	}
};
```

:::unity godot godot-csharp web
A field-change handler accepts `()`, `(newValue)`, or `(oldValue, newValue)` matching the watched field's type (numbers, booleans, enums, vectors, rotations, colors, entities, or plain structs).
:::

:::unreal
A field-change handler takes nothing, what the field **was** (as `OnRep_Hp(int32 OldHp)` does), or what it was and what it is
now. It hears a number, a `bool`, an enum, a vector, a rotation, a color, an `FPlayerID`, a pointer to a simulated Actor, or a
`USTRUCT` of those. In a Blueprint, **On Heat Changed (Simulated)** and **(Local)** are its events, listed for each variable.
:::

:::unity godot-csharp
The field can also be an object of your own class, such as a [state](state-machines.md#showing-the-state).

The analyzer checks the field's name and the handler's signature as you type.

### Watching a static field

A static field of a simulated class is one value for the whole match. A static `[OnChanged]` method watches it, with
the same three signatures:

```csharp unity
public class Convoy : SimulatedIdentity
{
    public static int scrap;          // the match's: every machine has the same
    [Local] public static int shown;  // this machine's own

    [OnChanged(nameof(scrap))]
    static void ScrapMatch(int now)
    {
        if (now >= 10) scrap = 0;
    }

    [OnChanged(nameof(scrap)), Local]
    static void ScrapHere(int now) => shown = now;
}
```

```csharp godot-csharp
public partial class Convoy : SimulatedIdentity
{
    public static int Scrap;          // the match's: every machine has the same
    [Local] public static int Shown;  // this machine's own

    [OnChanged(nameof(Scrap))]
    static void ScrapMatch(int now)
    {
        if (now >= 10) Scrap = 0;
    }

    [OnChanged(nameof(Scrap)), Local]
    static void ScrapHere(int now) => Shown = now;
}
```

- The method is static exactly where the field is: a mix is an error that says which to change (PCS0555).
- **An instance `[OnChanged, Local]` method is this machine's C#**, on the object that shows the entity: it reaches
  {{engine-objects}}.
- **A static `[OnChanged, Local]` method has no object**, so it is compiled with the simulation's code and reaches none
  of them (PCS0510). It changes `[Local]` static fields, as above. For a sound, a HUD or a log, read the static field in
  a {{view-method}}.
:::

## A line left in the match

In the match's code, a line that reaches {{engine-objects}} is refused at its line.

:::unity godot-csharp
The error (PCS0548) says where it goes:
:::

```csharp unity fragment
[On<Damage>] void Hurt(Damage d)
{
    hp -= d.amount;
    animator.SetTrigger("Hit");   // error: wrap it where it is, View(() => animator.SetTrigger("Hit"));
}                                 // or write it in an [On<Damage>, Local] method that hears Damage, or in a [View]
```

```gdscript godot fragment
func _hurt(amount: int) -> void:
	hp -= amount
	(get_node("AnimationPlayer") as AnimationPlayer).play("hit")   # refused: put it in Simulated.view(func(): ...),
	                                                               # a function with #@on(damaged) @local, or _process
```

```csharp godot-csharp fragment
[On<Damage>] void Hurt(Damage d)
{
    Hp -= d.Amount;
    Animator.Play("hit");   // error (PCS0548): wrap it where it is, View(() => Animator.Play("hit"));
}                           // or write it in an [On<Damage>, Local] method, or in a [View] / _Process
```

```ts web fragment
@on(Damage) hurt(d: Damage) {
    this.hp -= d.amount;
    hitSound.play();   // refused (PTS0003): write it in View(() => hitSound.play()),
}                      // an @on(Damage) @local method or a @view
```

```cpp unreal fragment
ON(Damage) void Hurt(const FDamage& Damage)
{
	Hp -= Damage.Amount;
	Mesh->GetAnimInstance()->Montage_Play(Flinch);   // error (PUE0006): Mesh is this machine's. Put it in a
}                                                    // VIEW_CALL() method called here, an ON(Damage, Local) one or Tick
```

:::unity
Your IDE's fix wraps it where it stands, and **Make Simulated** wraps such lines when it ports a script (see
[Making your scripts simulated](porting.md)). An effect, an `Instantiate` of particles or a sound, is written the
same way (see [Effects](effects.md)). A wrapped line runs once: one that should always match a field
(`bar.value = hp;`) goes in a {{view-method}} instead (see [Show or hide an object](#show-or-hide-an-object)).
:::

## A View with a name

A {{view-call}} is a View you call: where the match's code calls it, the call is a {{view-lambda}} around that
call. Write it for an effect several places start, or one with more than a line to it.

- Its body is this machine's, as a View's lambda is: it reaches {{engine-objects}} and changes nothing of the match.
- Its arguments are worked out in the match, at the call, and handed to it: numbers, bools, text, enums and vectors.
  A parameter's default is sent where the call leaves it out.
- Called on another {{simulated-class}}'s object, it runs on that object, on each machine that shows it.
- A static one needs no object: call it from any of the match's code.
- {{view-call-verified}} waits until the server has confirmed the tick, at every call.
- Called from this machine's own code (a {{view-method}}, a {{local-handler}}, a View's lambda), it is a plain call.
- It returns nothing.

:::unity godot-csharp
Its class is `partial`, and a class of static ones `static partial`. A {{simulated-class}}'s object isn't an argument
it takes: call the method on that object (`rival.Cheer(0.5f)`), or pass the values of it the method needs.
:::

:::web godot
Another {{simulated-class}}'s object is an argument it takes, too.
:::

:::godot
It is local code, so its name starts with `_`, and each parameter has a type. A static one is called by its class,
`Knight._flash(...)`.
:::

:::web godot
A parameter's default is a literal (`1`, `0.5`, `true`, `"hit"`).
:::

:::unreal
Mark it and make it a `UFUNCTION()`, as Unreal finds it by its name. In a Blueprint it's a Custom Event with a **Match View
Call** node right after it. A `BlueprintImplementableEvent` that's marked is one a Blueprint draws and the match's C++ calls.
It takes `FString`, vectors, rotations, colors, an `FPlayerID`, pointers to simulated Actors and a `USTRUCT` of those too.
:::

```csharp unity project=named
public struct Damage : IEvent
{
    public int amount;
}

public partial class Knight : SimulatedIdentity
{
    public int hp = 10;
    public string title = "Knight";
    public Knight rival;
    public Animator animator;
    public AudioSource cheer;
    public DeathScreen deathScreen;

    [ViewCall] void PlayHit(int amount) => animator.SetTrigger(amount > 3 ? "Stagger" : "Hit");
    [ViewCall] public void Cheer(float loud) => cheer.PlayOneShot(cheer.clip, loud);
    [ViewCall, Verified] void PlayDeath() => deathScreen.Open();      // once the server confirmed the tick

    [On<Damage>] void Hurt(Damage d)                                  // the match
    {
        hp -= d.amount;
        PlayHit(d.amount);                          // a View: this knight's object, on each machine
        if (rival != null) rival.Cheer(0.5f);       // ...the other knight's object
        Scoreboard.Flash(title, hp);                // ...no object
        if (hp <= 0) PlayDeath();
    }
}

public static partial class Scoreboard
{
    [ViewCall] public static void Flash(string who, int hp) => Debug.Log(who + " at " + hp);
}
```

```gdscript godot file=knight.gd project=named
class_name Knight
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 10
var title := "Knight"
var rival: Knight


#@on(damaged)
func _hurt(amount: int) -> void:                       # the match
	hp -= amount
	_play_hit(amount)                                  # a View: this knight's node, on each machine
	if rival != null:
		rival._cheer(0.5)                              # ...the other knight's node
	Knight._flash(title, hp)                           # ...no node
	if hp <= 0:
		_play_death()


#@view_call   # a View where the match's code calls it
func _play_hit(amount: int) -> void:                   # plain GDScript: Godot's nodes, this machine
	(get_node("AnimationPlayer") as AnimationPlayer).play("stagger" if amount > 3 else "hit")


#@view_call
func _cheer(loud: float) -> void:
	(get_node("Cheer") as AudioStreamPlayer3D).play(loud)


#@view_call
static func _flash(who: String, left: int) -> void:
	print(who, " at ", left)


#@view_call @verified   # ...once the server confirmed the tick
func _play_death() -> void:
	(get_node("DeathScreen") as Control).show()
```

```csharp godot-csharp file=Knight.cs project=named
public struct Damage : IEvent
{
    public int Amount;
}

public partial class Knight : SimulatedIdentity
{
    public int Hp = 10;
    public string Title = "Knight";
    public Knight Rival;
    [Export] public AnimationPlayer Animator;
    [Export] public AudioStreamPlayer3D CheerSound;
    [Export] public DeathScreen DeathScreen;

    [ViewCall] void PlayHit(int amount) => Animator.Play(amount > 3 ? "stagger" : "hit");
    [ViewCall] public void Cheer(float loud) => CheerSound.Play(loud);
    [ViewCall, Verified] void PlayDeath() => DeathScreen.Open();      // once the server confirmed the tick

    [On<Damage>] void Hurt(Damage d)                                  // the match
    {
        Hp -= d.Amount;
        PlayHit(d.Amount);                          // a View: this knight's node, on each machine
        if (Rival != null) Rival.Cheer(0.5f);       // ...the other knight's node
        Scoreboard.Flash(Title, Hp);                // ...no node
        if (Hp <= 0) PlayDeath();
    }
}

public static partial class Scoreboard
{
    [ViewCall] public static void Flash(string who, int hp) => GD.Print(who, " at ", hp);
}
```

```ts web project=named
import { MatchEvent, on, Simulated, viewCall, type f32, type i32 } from "@purrnet/cheetah";

export class Damage extends MatchEvent {
    amount: i32 = 1;
}

export class Knight extends Simulated {
    hp: i32 = 10;
    title: string = "Knight";
    rival: Knight | null = null;

    @viewCall playHit(amount: i32) {                           // plain TypeScript: the page's own
        console.log(amount > 3 ? "stagger" : "hit");
    }

    @viewCall cheer(loud: f32) {
        console.log("cheer", loud);
    }

    @viewCall({ verified: true }) playDeath() {                // once the server confirmed the tick
        console.log(this.title, "fell");
    }

    @viewCall static flash(who: string, hp: i32) {
        document.title = `${who} at ${hp}`;
    }

    @on(Damage) hurt(d: Damage) {                              // the match
        this.hp -= d.amount;
        this.playHit(d.amount);                                // a View: this knight's object, on each machine
        if (this.rival !== null) this.rival.cheer(0.5);        // ...the other knight's object
        Knight.flash(this.title, this.hp);                     // ...no object
        if (this.hp <= 0) this.playDeath();
    }
}
```

```csharp unity support project=named
public class DeathScreen : MonoBehaviour
{
    public void Open() { }
}
```

```csharp godot-csharp support file=DeathScreen.cs project=named
public partial class DeathScreen : Control
{
    public void Open() { }
}
```

```cpp unreal project=named
USTRUCT()
struct FDamage : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 0;
};

UCLASS()
class AScoreboard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	VIEW_CALL() UFUNCTION() static void Flash(const FString& Who, int32 Hp)
	{
		UE_LOG(LogTemp, Display, TEXT("%s at %d"), *Who, Hp);
	}
};

UCLASS()
class AKnight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() FString Title = TEXT("Knight");
	UPROPERTY(EditAnywhere) TObjectPtr<AKnight> Rival;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimMontage> Flinch;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimMontage> Stagger;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> CheerSound;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;

	VIEW_CALL() UFUNCTION() void PlayHit(int32 Amount) { Mesh->GetAnimInstance()->Montage_Play(Amount > 3 ? Stagger : Flinch); }
	VIEW_CALL() UFUNCTION() void Cheer(float Loud) { UGameplayStatics::PlaySoundAtLocation(this, CheerSound, GetActorLocation(), Loud); }
	VIEW_CALL(Verified) UFUNCTION() void PlayDeath() { Mesh->SetSimulatePhysics(true); }   // once the server confirmed it

	ON(Damage) void Hurt(const FDamage& Damage)          // the match
	{
		Hp -= Damage.Amount;
		PlayHit(Damage.Amount);                          // this knight's Actor, on each machine
		if (Rival) Rival->Cheer(0.5f);                   // ...the other knight's Actor
		AScoreboard::Flash(Title, Hp);                   // ...no Actor
		if (Hp <= 0) PlayDeath();
	}
};
```

## Static views

:::unity godot godot-csharp web
A static view runs once per matching entity each frame. All its component parameters come from the same
entity. If one is missing, the view skips that entity. The class containing the method adds no filter.
Keep simulation changes in ticks, commands or simulated events.
:::

:::unreal
A view over many Actors is a loop in any Actor's `Tick`, a HUD's or a subsystem's: they are Actors of the level, so
`for (TActorIterator<AKnight> It(GetWorld()); It; ++It)` finds each knight this machine shows, with its match fields as this
frame has them. For thousands of them, `UPurrMatch::CopyTo` reads one field of them all in one call, and in a
Blueprint the **Copy Match Field** node does.
:::

:::unity
`[View] static void Show(Knight knight, PurrRigidbody body)` receives each shown knight with a body.
You can also take just `PurrRigidbody body` to see every shown body.
:::

:::godot-csharp
`[View] static void DisplayCrate(Crate crate)` receives each shown crate. Use the script class that extends
`SimulatedRigidBody3D` to read the body. A plain static view takes simulated nodes or `Entity`.
To read an `IComponent` struct a crate may have, ask the crate: `if (crate.TryGetComponent(out Loot loot))`.
:::

:::godot
On a `SimulatedSystem`, use `static func _process(delta: float, knight: Knight, hp: Health) -> void:`
to read each knight with a `Health` component. You can omit the frame delta.

To hear a knight's signal from a static system, name it by its class: `#@on(Knight.damaged)`. The function
takes the signal's arguments first, then components from the knight that sent it.
The sending node also goes after the signal's arguments. For example, if a basket emits two
integers, a system can take them alongside two components with
`static func store(a: int, b: int, basket: Basket, apple: Apple, pear: Pear) -> void:`.

```gdscript godot file=knight_effects.gd
class_name KnightEffects
extends SimulatedSystem


#@on(Knight.damaged) @local
static func show_damage(amount: int, knight: Knight) -> void:
	print(knight.name, " took ", amount, " damage")
```

Leave out `@local` for match logic, or add `@verified` for confirmed events.
:::

:::web
`@view static show(knight: Knight, body: Physics3D.Body)` reads every matching entity, even without
a model. Use an instance `@view` to receive the Three.js model.
:::

:::web
## Thousands that look the same

`sim.models` makes a model of its own for each entity, and Three.js or Babylon.js draws each with a call of its own. For
hundreds or thousands of one look (crates, bullets, grass that burns), draw them all in one call:

```ts web project=instances file=crate.ts
import { Simulated } from "@purrnet/cheetah";

export class Crate extends Simulated {
    open = false;
}
```

The page gives them one geometry and one material:

```ts web project=instances file=main.ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Crate } from "./crate.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(60, canvas.clientWidth / canvas.clientHeight, 0.1, 500);
const sim = await Simulation.load(game, { scene, canvas, start: true });

const crates = sim.instances(Crate, new THREE.BoxGeometry(), new THREE.MeshStandardMaterial());
const wood = new THREE.Color("#b5895a"), empty = new THREE.Color("#5a4630");

renderer.setAnimationLoop(() => {
    sim.frame();
    sim.entities(Crate).forEach((crate, i) => crates.setColorAt(i, crate.open ? empty : wood));
    if (crates.instanceColor) crates.instanceColor.needsUpdate = true;
    renderer.render(scene, camera);
});
```

```ts web support project=instances file=game/game.ts
import type { Game } from "@purrnet/cheetah";

export declare const game: Game;
```

- The match places each one, as it places a model. A crowd that stands still costs next to nothing.
- `crates` is Three.js's own `InstancedMesh`. Its instance `i` is `sim.entities(Crate)[i]`, so a ray's
  `hit.instanceId` says which entity it hit. The numbers shift when an entity goes: color by the list each frame, as here,
  or each time it changed.
- They share one geometry and one material (or an array of materials, for the geometry's groups). There is no model of
  each, so a `@view` that takes the model is refused, and so are an animator and a wheel's `mesh`: show those with
  `sim.models`.
- If an entity matches two calls of `sim.instances` or `sim.models`, the first one shows it. Name the special class first.

With Babylon.js, pass one mesh, which has its geometry and material:

```ts web project=instances-babylon file=crates.ts
import { MeshBuilder, type Scene } from "@babylonjs/core";
import type { Simulation } from "@purrnet/babylon";
import { Crate } from "./crate.js";

export function showCrates(sim: Simulation, scene: Scene): void {
    const crates = sim.instances(Crate, MeshBuilder.CreateBox("crate", {}, scene));
    crates.thinInstanceRegisterAttribute("color", 4);

    scene.onBeforeRenderObservable.add(() => {
        sim.entities(Crate).forEach((crate, i) =>
            crates.thinInstanceSetAttributeAt("color", i, crate.open ? [0.4, 0.3, 0.2, 1] : [0.7, 0.5, 0.4, 1], false));
        crates.thinInstanceBufferUpdated("color");
    });
    scene.onPointerPick = (_, pick) => {
        if (pick.pickedMesh === crates) console.log(sim.entities(Crate)[pick.thinInstanceIndex]);
    };
}
```

```ts web support project=instances-babylon file=crate.ts
import { Simulated } from "@purrnet/cheetah";

export class Crate extends Simulated {
    open = false;
}
```

- `crates` is the mesh you passed, drawn once for every crate by Babylon.js's thin instances. The match places it and
  disposes it when it closes. Its material stays.
- Pass a mesh with no position, rotation or scale of its own, and no other meshes in it. The error for one that has them
  says how to make it one.

To read one number of thousands of entities, take it by name: `sim.get(entity, Crate, "open")` reads that field alone,
where `sim.get(entity, Crate)` makes an object of all of them.
:::

:::unity web godot-csharp
## What a View is handed

What the lambda reads of the match is handed to it: numbers, bools, enums, vectors, rotations and colors, and an
entity. A line inside the lambda that changes the match is an error; one that calls the match's code says to work its
value out on the line before.
:::

:::unity godot-csharp
Text and a `char` are handed too, as the line had them.
:::

:::unity
Your `ScriptableObject` assets are handed too.
:::

:::unity godot-csharp
## Native views and parallel `[Local]` loops (`[View, Native]`)

A plain `[View]` method runs in C# on the main thread. Mark a static view `[View, Native]` to compile it into the native frame loop, where it reads the match and updates `[Local]` fields on threads with zero per-entity C# overhead:

```csharp unity fragment
[View, Native]
static void Fade(Query<FighterRow> fighters)
{
    foreach (ref var f in fighters.Parallel())
        f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);

    Parallel.ForEach(fighters, (ref FighterRow f) =>
    {
        f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);
    });
}
```

```csharp godot-csharp fragment
[View, Native]
static void Fade(Query<FighterRow> fighters)
{
    foreach (ref var f in fighters.Parallel())
        f.Fighter.Flash = Mathf.Max(0, f.Fighter.Flash - 0.1f);

    Parallel.ForEach(fighters, (ref FighterRow f) =>
    {
        f.Fighter.Flash = Mathf.Max(0, f.Fighter.Flash - 0.1f);
    });
}
```

In `[Simulate]`, `Query<TRow>` rows are read-only. Per-entity `[Simulate]` methods (or static methods taking `ref TComponent`) already run in parallel across entities automatically.
:::

## What a view doesn't do

A view shows; it doesn't move, switch off or make what the match holds.

:::unity web godot-csharp
This machine's code that moves a simulated object, turns one off or makes one is an error: move or turn a child that
only shows (a model with nothing simulated on it), or do it in the match's code.
:::

:::unity
That is moving a simulated object, turning one off, switching a simulated script off or instantiating a simulated
prefab in a `[View]`, an `[On<T>, Local]` or a `View(...)`. A child that only shows has no simulated script,
`PurrRigidbody` or collider.

In a plain `Update`, or a click's method, moving a simulated object or spawning a simulated prefab is a warning
(PCS0948): it happens on this machine only, and the match never sees it. Do it in a `[Simulate]`, `[On<T>]` or
`[Command]` method. A copy that only shows, such as a preview of where a crate would go, is fine: keep it in a field.
:::

:::godot
`_process`, `Simulated.view(func(): ...)` and functions with `@local` above them
are this machine's code: change the match's fields and nodes' places in simulated functions, never
there. Move a child that only shows (a mesh with no script).
:::

:::unreal
In `Tick`, an `ON(..., Local)` or a `VIEW_CALL()` method, a line that moves the simulated Actor, destroys it or writes a match
field is an error (PUE0006). Move a component of it that only shows (a mesh on the root), or do it in the match's code.
:::

:::unity
## Still taken out for you

Until they are decided, two kinds of line stay where you wrote them and are taken out of the match for you: a raise of
a C# event, a delegate or a `UnityEvent` (`OnChanged?.Invoke(hp)`), whose plain C# listeners hear it on each machine
once the tick has run (see [C# events between scripts](events.md)); and an `Instantiate` whose field the
Inspector decides (see [Effects](effects.md)).
:::
