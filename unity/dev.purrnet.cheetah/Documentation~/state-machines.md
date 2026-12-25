<!-- Written by the framework's docs tool from its shared page state-machines.md: edit that page and write it again, not this file. -->

# State machines

A state machine runs different code depending on what an object is doing: a guard patrols, chases, attacks. The state
is an ordinary field of an enum type: set it to change state, and read it anywhere, in a view too. A table, declared
once as a static field of the class, names each state's methods: what runs as the state is entered, every tick while
it is in it, and as it is left. The state and which state was entered last are part of the match: rolled back and
replayed with it, and checked every tick.

```csharp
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

## When a state changes

A state set is entered at the machine's next run, not at once: there the old state's exit runs, then the new state's
enter, then its tick, all in that run. A state set inside an enter or a tick is entered at the run after, so one tick
never goes round in a loop. The first run enters the state the field holds. Setting the state the object is already
in does nothing; to enter it again (run its exit and enter once more), restart it:

```csharp
Machine.Restart(this);
```

The machine also says how many ticks the object has been in its state: 0 in the tick it was entered.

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

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine, as the guard's alarm does: the handler is told the state
it was in and the one it's in now, once for each change, though the tick is replayed. Make it verified to hear only
the changes the server has confirmed ([reacting when a field changes](views.md#reacting-when-a-field-changes)).
Running and restarting the machine, and the ticks in a state, are the match's: a view that wants the ticks reads a
field the simulation copies them to.
