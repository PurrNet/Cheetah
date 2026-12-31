<!-- Written by the framework's docs tool from its shared page state-machines.md: edit that page and write it again, not this file. -->

# State machines

A state machine runs different code depending on what an object is doing: a zombie wanders, then chases. It needs
nothing special here. Write it as you would in a single-player game: the state is an ordinary field, so it is rolled
back and replayed with the match, and a sound or an effect goes in a method that [shows something](views.md).

## An enum

```csharp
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

## A class for each state

When states have fields of their own, make each a plain class. The base class and the method that changes state are
your code, so add what your game needs:

```csharp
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

The wolf holds its state, and hands itself to it:

```csharp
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

Changing state replaces the state object at once. A state that uses its own fields after `ChangeState` is refused, with
what to write: `return` right after the change, or do that work before it.

States that keep what they remember between visits can be made once, in a `List<WolfState>`, with a number that says
which is on: `states[current].Tick(this);`. A state's method may change that number, and not the list.

A state shows something by calling a `[ViewCall]` method of the object it is handed, as `Howl` is. The state
classes can't have type parameters (`State<T>`).

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine: the handler is told the state it was in and the one it's
in now, once for each change, though the tick is replayed
([reacting when a field changes](views.md#reacting-when-a-field-changes)).

With [a class for each state](#a-class-for-each-state), a HUD asks which class the state is, and reads its fields:

```csharp
public class WolfHud : MonoBehaviour
{
    public Wolf wolf;
    public UnityEngine.UI.Text label;

    void Update() => label.text = wolf.state is HuntState hunt ? $"Hunting for {hunt.time:0.0} s" : "Wandering";
}
```

What the HUD gets is this machine's copy of the match's object:

- **An object you keep follows the match while the state is of that class**, as its fields are filled where they are.
  When the state becomes another class, the field has another object, and the one you kept stays as it was.
- **Its constructor isn't run for the copy**, nor are its fields' starting values: every field is the match's.
- **Changing it in plain C# is refused** (`PCS0506`): send a [command](commands.md).
- **An `[OnChanged(...), Local]` handler hears a change of any of its fields**, and is told two objects: as it was, and
  as it is. For a change of state alone, compare their classes, or keep an enum beside the state and hear that.
