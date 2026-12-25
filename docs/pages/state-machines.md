---
title: State machines
features: [state-machines]
---

A state machine runs different code depending on what an object is doing: a guard patrols, chases, attacks. The state
is an ordinary field of an enum type: set it to change state, and read it anywhere, in a view too. A table, declared
once as a static field of the class, names each state's methods: what runs as the state is entered, every tick while
it is in it, and as it is left. The state and which state was entered last are part of the match: rolled back and
replayed with it, and checked every tick.

```csharp unity
public class Guard : SimulatedIdentity
{
    public enum State { Patrol, Chase, Attack }

    public State state;
    public bool seesPlayer;
    public float speed;
    public AudioSource alarm;

    static readonly StateMachine<Guard, State> Machine = StateMachine<Guard, State>.Of(g => g.state)
        .State(State.Patrol, simulate: g => g.Patrol())
        .State(State.Chase, enter: g => g.StartChase(), simulate: g => g.Chase(), exit: g => g.StopChase())
        .State(State.Attack, simulate: g => g.Attack());

    [Simulate]
    void Think()
    {
        Machine.Run(this);
    }

    void Patrol()
    {
        if (seesPlayer) state = State.Chase;
    }

    void StartChase() => speed = 6f;

    void Chase()
    {
        transform.localPosition += transform.localRotation * Vector3.forward * speed * Match.deltaTime;
        if (Machine.TicksIn(this) >= 60) state = State.Attack;
    }

    void StopChase() => speed = 0f;

    void Attack()
    {
        if (!seesPlayer) state = State.Patrol;
    }

    [OnChanged(nameof(state)), Local]
    void ShowState(State was, State now)
    {
        if (now == State.Chase) alarm.Play();
    }
}
```

```csharp godot-csharp file=Guard.cs
public partial class Guard : SimulatedIdentity
{
    public enum State { Patrol, Chase, Attack }

    public State CurrentState;
    public bool SeesPlayer;
    public float Speed;
    [Export] public AudioStreamPlayer3D Alarm;

    static readonly StateMachine<Guard, State> Machine = StateMachine<Guard, State>.Of(g => g.CurrentState)
        .State(State.Patrol, simulate: g => g.Patrol())
        .State(State.Chase, enter: g => g.StartChase(), simulate: g => g.Chase(), exit: g => g.StopChase())
        .State(State.Attack, simulate: g => g.Attack());

    [Simulate]
    void Think()
    {
        Machine.Run(this);
    }

    void Patrol()
    {
        if (SeesPlayer) CurrentState = State.Chase;
    }

    void StartChase() => Speed = 6f;

    void Chase()
    {
        Speed += 0.1f;
        if (Machine.TicksIn(this) >= 60) CurrentState = State.Attack;
    }

    void StopChase() => Speed = 0f;

    void Attack()
    {
        if (!SeesPlayer) CurrentState = State.Patrol;
    }

    [OnChanged(nameof(CurrentState)), Local]
    void ShowState(State was, State now)
    {
        if (now == State.Chase) Alarm.Play();
    }
}
```

```gdscript godot file=guard.gd
class_name Guard
extends SimulatedIdentity

enum Mode { PATROL, CHASE, ATTACK }

var mode: Mode = Mode.PATROL
var sees_player := false
var speed := 0.0

static var machine: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.PATROL, null, func(g): g.patrol())
	.state(Mode.CHASE, func(g): g.start_chase(), func(g): g.chase(), func(g): g.stop_chase())
	.state(Mode.ATTACK, null, func(g): g.attack()))


func _ready() -> void:
	Simulated.on(tick, _think)
	Simulated.changed_local("mode", _show_mode)


func _think(_delta: float) -> void:
	machine.run(self)


func patrol() -> void:
	if sees_player:
		mode = Mode.CHASE


func start_chase() -> void:
	speed = 6.0


func chase() -> void:
	speed += 0.1
	if machine.ticks_in(self) >= 60:
		mode = Mode.ATTACK


func stop_chase() -> void:
	speed = 0.0


func attack() -> void:
	if not sees_player:
		mode = Mode.PATROL


func _show_mode(_was: Mode, now: Mode) -> void:
	if now == Mode.CHASE:
		(get_node("Alarm") as AudioStreamPlayer3D).play()
```

```ts web
import { local, onChanged, Simulated, StateMachine, simulate } from "@purrnet/cheetah";
import { alarm } from "./ui.js";

export enum Mode { Patrol, Chase, Attack }

export class Guard extends Simulated {
    mode: Mode = Mode.Patrol;
    seesPlayer = false;
    speed = 0;

    static readonly machine = StateMachine.of<Guard, Mode>(g => g.mode)
        .state(Mode.Patrol, { simulate: g => g.patrol() })
        .state(Mode.Chase, { enter: g => g.startChase(), simulate: g => g.chase(), exit: g => g.stopChase() })
        .state(Mode.Attack, { simulate: g => g.attack() });

    @simulate
    think(): void {
        Guard.machine.run(this);
    }

    patrol(): void {
        if (this.seesPlayer) this.mode = Mode.Chase;
    }

    startChase(): void {
        this.speed = 6;
    }

    chase(): void {
        this.speed += 0.1;
        if (Guard.machine.ticksIn(this) >= 60) this.mode = Mode.Attack;
    }

    stopChase(): void {
        this.speed = 0;
    }

    attack(): void {
        if (!this.seesPlayer) this.mode = Mode.Patrol;
    }

    @onChanged("mode") @local
    showMode(was: Mode, now: Mode) {
        if (now === Mode.Chase) alarm.play();
    }
}
```

```ts web support file=ui.ts
export const alarm = { play() {} };
```

```cpp unreal
UENUM(BlueprintType)
enum class EGuardMode : uint8 { Patrol, Chase, Attack };

UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EGuardMode Mode = EGuardMode::Patrol;
	UPROPERTY() bool bSeesPlayer = false;
	UPROPERTY() float Speed = 0;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Alarm;

	SIMULATE() void Think() { Machine.Run(this); }

	void Patrol()
	{
		if (bSeesPlayer) Mode = EGuardMode::Chase;
	}

	void StartChase() { Speed = 600; }

	void Chase()
	{
		AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
		if (Machine.TicksIn(this) >= 60) Mode = EGuardMode::Attack;
	}

	void StopChase() { Speed = 0; }

	void Attack()
	{
		if (!bSeesPlayer) Mode = EGuardMode::Patrol;
	}

	ON_CHANGED(Mode, Local) UFUNCTION() void ShowMode(EGuardMode Was, EGuardMode Now)
	{
		if (Now == EGuardMode::Chase) UGameplayStatics::PlaySoundAtLocation(this, Alarm, GetActorLocation());
	}

	// Each state, and its methods: Enter, Simulate, Exit. nullptr for none
	static inline const TStateMachine<AGuard, EGuardMode> Machine = TStateMachine(&AGuard::Mode)
		.State(EGuardMode::Patrol, nullptr, &AGuard::Patrol)
		.State(EGuardMode::Chase, &AGuard::StartChase, &AGuard::Chase, &AGuard::StopChase)
		.State(EGuardMode::Attack, nullptr, &AGuard::Attack);
};
```

## When a state changes

A state set is entered at the machine's next run, not at once: there the old state's exit runs, then the new state's
enter, then its tick, all in that run. A state set inside an enter or a tick is entered at the run after, so one tick
never goes round in a loop. The first run enters the state the field holds. Setting the state the object is already
in does nothing; to enter it again (run its exit and enter once more), restart it:

```csharp unity fragment
Machine.Restart(this);
```

```csharp godot-csharp fragment
Machine.Restart(this);
```

```gdscript godot fragment
machine.restart(self)
```

```ts web fragment
Guard.machine.restart(this);
```

```cpp unreal fragment
Machine.Restart(this);
```

The machine also says how many ticks the object has been in its state: 0 in the tick it was entered.

:::unity godot-csharp
| Call | What it does |
|---|---|
| `StateMachine<T, TState>.Of(g => g.field)` | The machine of the class's enum field that holds the state |
| `.State(value, enter:, simulate:, exit:)` | A state's methods, each `g => g.Method()`, a method of the class with no parameters; any may be left out |
| `Machine.Run(this)` | Enters a state set since the last run, then runs the state's `simulate` |
| `Machine.Restart(this)` | Enters the state again at the next run, though it hasn't changed |
| `Machine.TicksIn(this)` | Ticks since the state was entered |

Declare the machine as a `static readonly` field of the class, in one expression. A class may have several machines,
each over its own field. To change another object's state, set its field. The machine, its field and its states'
methods belong to one class, and the methods aren't virtual. An enum declared inside a class keeps its own name in the
match, so two classes that each declare an enum `State` are asked to rename one.
:::

:::godot
| Call | What it does |
|---|---|
| `StateMachine.of(func(g): return g.field)` | The machine of the script's enum field that holds the state |
| `.state(value, enter, simulate, exit)` | A state's functions, each `func(g): g.function()`, a function of the script with no parameters, or `null` |
| `machine.run(self)` | Enters a state set since the last run, then runs the state's `simulate` |
| `machine.restart(self)` | Enters the state again at the next run, though it hasn't changed |
| `machine.ticks_in(self)` | Ticks since the state was entered |

Declare the machine as a `static var` of the script, in one expression (in parentheses to go over several lines). The
field that holds the state is typed with one of the script's enums. A script may have several machines, each over its
own field. To change another node's state, set its field. The machine, its field and its states' functions belong to
one script, a script under it doesn't write a state's function again, and a state's function isn't a signal's handler.
:::

:::web
| Call | What it does |
|---|---|
| `StateMachine.of<T, S>(g => g.field)` | The machine of the class's enum field that holds the state |
| `.state(value, { enter, simulate, exit })` | A state's methods, each `g => g.method()`, a method of the class with no parameters; any may be left out |
| `Guard.machine.run(this)` | Enters a state set since the last run, then runs the state's `simulate` |
| `Guard.machine.restart(this)` | Enters the state again at the next run, though it hasn't changed |
| `Guard.machine.ticksIn(this)` | Ticks since the state was entered |

Declare the machine as a `static readonly` field of the class, in one expression. A class may have several machines,
each over its own field. To change another entity's state, set its field. The machine, its field and its states'
methods belong to one class, and a class under it doesn't override a state's method.
:::

:::unreal
| Call | What it does |
|---|---|
| `TStateMachine(&AGuard::Mode)` | The machine of the class's enum field that holds the state |
| `.State(Value, Enter, Simulate, Exit)` | A state's methods, methods of the class with no parameters; the last ones may be left out, and `nullptr` is none |
| `Machine.Run(this)` | Enters a state set since the last run, then runs the state's `Simulate` |
| `Machine.Restart(this)` | Enters the state again at the next run, though it hasn't changed |
| `Machine.TicksIn(this)` | Ticks since the state was entered |

Declare the machine as a `static inline const` of the class, below the methods it names. A class may have several machines, each
over its own field. To change another Actor's state, set its field.

In a Blueprint it is the **State Machine** node, under Cheetah > Match: wire a variable of an enum to **State**, and each state has a pin
that runs while the Actor is in it, with **Enter** and **Exit** pins ticked in Details. **Restart State Machine** and **Ticks In
State** are nodes beside it.
:::

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine, as the guard's alarm does: the handler is told the state
it was in and the one it's in now, once for each change, though the tick is replayed. Make it verified to hear only
the changes the server has confirmed ([reacting when a field changes](views.md#reacting-when-a-field-changes)).
Running and restarting the machine, and the ticks in a state, are the match's: a view that wants the ticks reads a
field the simulation copies them to.
