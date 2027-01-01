---
title: State machines
features: [state-machines]
---

A state machine runs different code depending on what an object is doing: a zombie wanders, then chases. It needs
nothing special here. Write it as you would in a single-player game: the state is an ordinary field, so it is rolled
back and replayed with the match, and a sound or an effect goes in a method that [shows something](views.md).

## An enum

```csharp unity
public partial class Zombie : SimulatedIdentity
{
    public enum Mood { Wander, Chase }

    public Mood mood;
    public bool seesPlayer;
    public float speed;
    public AudioSource growl;

    [Simulate]
    void Think()
    {
        switch (mood)
        {
            case Mood.Wander:
                if (seesPlayer) ChangeMood(Mood.Chase);
                break;
            case Mood.Chase:
                transform.localPosition += transform.localRotation * Vector3.forward * speed * Match.deltaTime;
                if (!seesPlayer) ChangeMood(Mood.Wander);
                break;
        }
    }

    public void ChangeMood(Mood next)
    {
        if (mood == Mood.Chase) speed = 0f;       // leaving
        mood = next;
        if (mood == Mood.Chase)                   // entering
        {
            speed = 6f;
            PlayGrowl();
        }
    }

    [ViewCall] void PlayGrowl() => growl.Play();
}
```

```csharp godot-csharp file=Zombie.cs
public partial class Zombie : SimulatedIdentity
{
    public enum Mood { Wander, Chase }

    public Mood CurrentMood;
    public bool SeesPlayer;
    public float Speed;
    [Export] public AudioStreamPlayer3D Growl;

    [Simulate]
    void Think()
    {
        switch (CurrentMood)
        {
            case Mood.Wander:
                if (SeesPlayer) ChangeMood(Mood.Chase);
                break;
            case Mood.Chase:
                Speed += 0.1f;
                if (!SeesPlayer) ChangeMood(Mood.Wander);
                break;
        }
    }

    public void ChangeMood(Mood next)
    {
        if (CurrentMood == Mood.Chase) Speed = 0f;    // leaving
        CurrentMood = next;
        if (CurrentMood == Mood.Chase)                // entering
        {
            Speed = 6f;
            PlayGrowl();
        }
    }

    [ViewCall] void PlayGrowl() => Growl.Play();
}
```

```gdscript godot file=zombie.gd
class_name Zombie
extends SimulatedIdentity

enum Mood { WANDER, CHASE }

var mood: Mood = Mood.WANDER
var sees_player := false
var speed := 0.0


#@simulate
func _think(_delta: float) -> void:
	match mood:
		Mood.WANDER:
			if sees_player:
				change_mood(Mood.CHASE)
		Mood.CHASE:
			speed += 0.1
			if not sees_player:
				change_mood(Mood.WANDER)


func change_mood(next: Mood) -> void:
	if mood == Mood.CHASE: # leaving
		speed = 0.0
	mood = next
	if mood == Mood.CHASE: # entering
		speed = 6.0
		_play_growl()


#@view_call
func _play_growl() -> void:
	(get_node("Growl") as AudioStreamPlayer3D).play()
```

```ts web
import { Simulated, simulate, viewCall } from "@purrnet/cheetah";
import { growl } from "./sounds.js";

export enum Mood { Wander, Chase }

export class Zombie extends Simulated {
    mood: Mood = Mood.Wander;
    seesPlayer = false;
    speed = 0;

    @simulate
    think(): void {
        switch (this.mood) {
            case Mood.Wander:
                if (this.seesPlayer) this.changeMood(Mood.Chase);
                break;
            case Mood.Chase:
                this.speed += 0.1;
                if (!this.seesPlayer) this.changeMood(Mood.Wander);
                break;
        }
    }

    changeMood(next: Mood): void {
        if (this.mood === Mood.Chase) this.speed = 0;    // leaving
        this.mood = next;
        if (this.mood === Mood.Chase) {                  // entering
            this.speed = 6;
            this.playGrowl();
        }
    }

    @viewCall playGrowl(): void {
        growl.play();
    }
}
```

```ts web support file=sounds.ts
export const growl = { play() {} };
export const howling = { play() {} };
```

```cpp unreal
UENUM(BlueprintType)
enum class EZombieMood : uint8 { Wander, Chase };

UCLASS()
class AZombie : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EZombieMood Mood = EZombieMood::Wander;
	UPROPERTY() bool bSeesPlayer = false;
	UPROPERTY() float Speed = 0;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Growl;

	SIMULATE() void Think()
	{
		switch (Mood)
		{
		case EZombieMood::Wander:
			if (bSeesPlayer) ChangeMood(EZombieMood::Chase);
			break;
		case EZombieMood::Chase:
			AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
			if (!bSeesPlayer) ChangeMood(EZombieMood::Wander);
			break;
		}
	}

	void ChangeMood(EZombieMood Next)
	{
		if (Mood == EZombieMood::Chase) Speed = 0;    // leaving
		Mood = Next;
		if (Mood == EZombieMood::Chase)               // entering
		{
			Speed = 600;
			PlayGrowl();
		}
	}

	VIEW_CALL() UFUNCTION() void PlayGrowl() { UGameplayStatics::PlaySoundAtLocation(this, Growl, GetActorLocation()); }
};
```

:::unity godot-csharp web
## A class for each state

When states have fields of their own, make each a plain class. The base class and the method that changes state are
your code, so add what your game needs:

```csharp unity file=WolfState.cs
public abstract class WolfState
{
    public virtual void Enter(Wolf wolf) { }
    public virtual void Tick(Wolf wolf) { }
    public virtual void Exit(Wolf wolf) { }
}

public class WanderState : WolfState
{
    public override void Tick(Wolf wolf)
    {
        if (wolf.seesPrey) wolf.ChangeState(new HuntState());
    }
}

public class HuntState : WolfState
{
    public float time;

    public override void Enter(Wolf wolf)
    {
        wolf.speed = 6f;
        wolf.Howl();
    }

    public override void Tick(Wolf wolf)
    {
        time += Match.deltaTime;
        if (time > 3f) wolf.ChangeState(new WanderState());
    }

    public override void Exit(Wolf wolf) => wolf.speed = 0f;
}
```

```csharp godot-csharp file=WolfState.cs
public abstract class WolfState
{
    public virtual void Enter(Wolf wolf) { }
    public virtual void Tick(Wolf wolf) { }
    public virtual void Exit(Wolf wolf) { }
}

public class WanderState : WolfState
{
    public override void Tick(Wolf wolf)
    {
        if (wolf.SeesPrey) wolf.ChangeState(new HuntState());
    }
}

public class HuntState : WolfState
{
    public float Time;

    public override void Enter(Wolf wolf)
    {
        wolf.Speed = 6f;
        wolf.Howl();
    }

    public override void Tick(Wolf wolf)
    {
        Time += Match.DeltaTime;
        if (Time > 3f) wolf.ChangeState(new WanderState());
    }

    public override void Exit(Wolf wolf) => wolf.Speed = 0f;
}
```

```ts web file=wolf-state.ts
import { Match, type f32 } from "@purrnet/cheetah";
import type { Wolf } from "./wolf.js";

export abstract class WolfState {
    enter(wolf: Wolf): void {}
    tick(wolf: Wolf): void {}
    exit(wolf: Wolf): void {}
}

export class WanderState extends WolfState {
    override tick(wolf: Wolf): void {
        if (wolf.seesPrey) wolf.changeState(new HuntState());
    }
}

export class HuntState extends WolfState {
    time: f32 = 0;

    override enter(wolf: Wolf): void {
        wolf.speed = 6;
        wolf.howl();
    }

    override tick(wolf: Wolf): void {
        this.time += Match.deltaTime;
        if (this.time > 3) wolf.changeState(new WanderState());
    }

    override exit(wolf: Wolf): void {
        wolf.speed = 0;
    }
}
```

The wolf holds its state, and hands itself to it:

```csharp unity file=Wolf.cs
public partial class Wolf : SimulatedIdentity
{
    public bool seesPrey;
    public float speed;
    public AudioSource howl;
    public WolfState state;

    [On<Events.EarlySpawned>] void Begin() => ChangeState(new WanderState());

    [Simulate] void Think() => state.Tick(this);

    public void ChangeState(WolfState next)
    {
        state?.Exit(this);
        state = next;
        state.Enter(this);
    }

    [ViewCall] public void Howl() => howl.Play();
}
```

```csharp godot-csharp file=Wolf.cs
public partial class Wolf : SimulatedIdentity
{
    public bool SeesPrey;
    public float Speed;
    [Export] public AudioStreamPlayer3D HowlSound;
    public WolfState State;

    [On<Events.EarlySpawned>] void Begin() => ChangeState(new WanderState());

    [Simulate] void Think() => State.Tick(this);

    public void ChangeState(WolfState next)
    {
        State?.Exit(this);
        State = next;
        State.Enter(this);
    }

    [ViewCall] public void Howl() => HowlSound.Play();
}
```

```ts web file=wolf.ts
import { Events, on, Simulated, simulate, viewCall } from "@purrnet/cheetah";
import { howling } from "./sounds.js";
import { WanderState, type WolfState } from "./wolf-state.js";

export class Wolf extends Simulated {
    seesPrey = false;
    speed = 0;
    state: WolfState | null = null;

    @on(Events.EarlySpawned) begin(): void {
        this.changeState(new WanderState());
    }

    @simulate think(): void {
        this.state?.tick(this);
    }

    changeState(next: WolfState): void {
        this.state?.exit(this);
        this.state = next;
        this.state.enter(this);
    }

    @viewCall howl(): void {
        howling.play();
    }
}
```
:::

:::unity godot-csharp
Changing state replaces the state object at once. A state that uses its own fields after `ChangeState` is refused, with
what to write: `return` right after the change, or do that work before it.

States that keep what they remember between visits can be made once, in a `List<WolfState>`, with a number that says
which is on: `states[current].Tick(this);`. A state's method may change that number, and not the list.

A state shows something by calling a `[ViewCall]` method of the object it is handed, as `Howl` is. The state
classes can't have type parameters (`State<T>`).
:::

:::web
Changing state replaces the state object at once. A method that changes its state's own fields can't use `this` after
`changeState` (`PTS0002`): `return` right after the change, or do that work before it.

- Ask which state is on with `instanceof`: `this.state instanceof HuntState`. The page can too: what it reads is an
  object of that class, with its methods.
- An interface does in place of the base class: `class HuntState implements WolfState`. What is a field of it may be a getter in a class.
  A method that only some states have is `leave?(): void` or `leave?: () => void` in it: call it with `this.state.leave?.()`.
- States that keep what they remember between visits can be made once, in a list, with a number that says which is on:
  `this.states[this.current]!.tick(this)`. A state's method may change that number, and not the list.
- Fields of one name in two of the classes need the same type. A method that overrides another takes and gives the
  same types.
- The classes can't have type parameters (`State<T>`).
:::

:::web
## A machine to use again

Write the machine as a small class, and give an object as many as it needs:

```ts web file=bear.ts
import { Match, Simulated, simulate, type f32, type i32 } from "@purrnet/cheetah";

export class Machine {
    state: i32 = 0;
    private since: f32 = 0;

    /** Whether it wasn't in `next` yet. */
    go(next: i32): boolean {
        if (this.state === next) return false;
        this.state = next;
        this.since = Match.time;
        return true;
    }

    seconds(): f32 { return Match.time - this.since; }
}

export enum Walk { Stand, Run }
export enum Bite { Ready, Rest }

export class Bear extends Simulated {
    walk = new Machine();
    bite = new Machine();
    seesPrey = false;
    speed = 0;
    bites: i32 = 0;

    @simulate
    think(): void {
        if (this.walk.go(this.seesPrey ? Walk.Run : Walk.Stand)) this.speed = this.seesPrey ? 6 : 0;
        if (this.bite.state === Bite.Rest) {
            if (this.bite.seconds() > 2) this.bite.go(Bite.Ready);
        } else if (this.seesPrey) {
            this.bites++;
            this.bite.go(Bite.Rest);
        }
    }
}
```

The class needs nothing from Cheetah: its fields are rolled back with the object that has it. A method can be handed
that object, `this.brain.tick(this)`, and change it. A list or a `Map` holds them too: `this.brains[i]!.go(next)`.

- It can't have type parameters (`PTS0001`).
- Each belongs to the field, list or `Map` it is in. `const walk = this.walk` is refused (`PTS0002`): write `this.walk`
  where you use it.
- A method called on one in a list can't change that list. Return what to change, and change it after the call.
- The page calls a method that only reads the object's fields. One that changes them, or reads `Match`, is the
  match's (`PTS0007`).
:::

:::unreal
## In a Blueprint

Use the **State Machine** node, under Cheetah > Match. Wire a variable of an enum to **State**: each state has a pin
that runs while the Actor is in it, with **Enter** and **Exit** pins ticked in Details. A state set is entered at the
node's next run. **Restart State Machine** enters the state again though it hasn't changed, and **Ticks In State** is
how many ticks the Actor has been in it, 0 in the tick it was entered.
:::

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine: the handler is told the state it was in and the one it's
in now, once for each change, though the tick is replayed
([reacting when a field changes](views.md#reacting-when-a-field-changes)).

:::unity godot-csharp
With [a class for each state](#a-class-for-each-state), a HUD asks which class the state is, and reads its fields:

```csharp unity file=WolfHud.cs
public class WolfHud : MonoBehaviour
{
    public Wolf wolf;
    public UnityEngine.UI.Text label;

    void Update() => label.text = wolf.state is HuntState hunt ? $"Hunting for {hunt.time:0.0} s" : "Wandering";
}
```

```csharp godot-csharp file=WolfHud.cs
public partial class WolfHud : Label
{
    [Export] public Wolf Wolf;

    public override void _Process(double delta) =>
        Text = Wolf.State is HuntState hunt ? $"Hunting for {hunt.Time:0.0} s" : "Wandering";
}
```

What the HUD gets is this machine's copy of the match's object:

- **An object you keep follows the match while the state is of that class**, as its fields are filled where they are.
  When the state becomes another class, the field has another object, and the one you kept stays as it was.
- **Its constructor isn't run for the copy**, nor are its fields' starting values: every field is the match's.
- **Changing it in plain C# is refused** (`PCS0506`): send a [command](commands.md).
- **An `[OnChanged(...), Local]` handler hears a change of any of its fields**, and is told two objects: as it was, and
  as it is. For a change of state alone, compare their classes, or keep an enum beside the state and hear that.
:::
