public abstract class State
{
    public int elapsed;

    public virtual void Enter(Guard guard) { }
    public virtual void Tick(Guard guard) { }
    public virtual void Exit(Guard guard) { }

    protected void Leave(Guard guard) => guard.ChangeState(new Patrol());
}

public class Patrol : State
{
    public override void Tick(Guard guard)
    {
        if (guard.seesPlayer)
            guard.ChangeState(new Chase());
        elapsed++; // expect: PCS0536
    }
}

// The place itself given another, and what is only read after it
public class Chase : State
{
    public override void Tick(Guard guard)
    {
        elapsed++;
        guard.current = new Search();
        guard.seen = elapsed; // expect: PCS0536
    }
}

// Through a method of its own, and a loop's next turn
public class Search : State
{
    public override void Tick(Guard guard)
    {
        for (int i = 0; i < 3; i++)
        {
            elapsed++; // expect: PCS0536
            if (guard.seesPlayer)
                Leave(guard);
        }
    }
}

// What is fine: nothing of the state's runs after the change
public class Rest : State
{
    int naps;

    public override void Enter(Guard guard) => elapsed = 0;

    public override void Tick(Guard guard)
    {
        elapsed++;
        if (guard.seesPlayer)
        {
            guard.ChangeState(new Chase());
            return;
        }
        if (elapsed > 9)
            guard.ChangeState(new Doze());
        else
            naps++;
        guard.seen++;
    }
}

public class Doze : State
{
    public override void Tick(Guard guard)
    {
        switch (elapsed)
        {
            case 3:
                guard.ChangeState(new Rest());
                break;
            default:
                elapsed++;
                break;
        }
    }
}

// A `break` that leaves only the switch: what is under it runs
public class Nod : State
{
    public override void Tick(Guard guard)
    {
        switch (guard.seen)
        {
            case 3:
                guard.ChangeState(new Rest());
                break;
        }
        elapsed++; // expect: PCS0536
    }
}

public class Drowse : State
{
    public override void Tick(Guard guard)
    {
        while (elapsed < 20)
        {
            elapsed++;
            if (elapsed > 5)
            {
                guard.ChangeState(new Rest());
                break;
            }
        }
        guard.seen = guard.current.elapsed;
    }
}

// `base.Enter(guard)` runs the base's own body and none that overrides it: the base's replaces nothing, though this one does
public class Startled : State
{
    public override void Enter(Guard guard)
    {
        base.Enter(guard);
        elapsed = 1;
        if (guard.seesPlayer)
            guard.ChangeState(new Chase());
    }

    // ...and one whose own body does replace it
    public override void Tick(Guard guard)
    {
        if (elapsed > 3)
            guard.ChangeState(new Rest());
        else
            Look(guard);
    }

    protected virtual void Look(Guard guard) { }
}

public class Shaken : Startled
{
    public override void Tick(Guard guard)
    {
        base.Tick(guard);
        elapsed++; // expect: PCS0536
    }
}

// ...or whose body calls what a class below it overrides
public class Wary : State
{
    public override void Tick(Guard guard) => Listen(guard);
    protected virtual void Listen(Guard guard) { }
}

public class Cornered : Wary
{
    protected override void Listen(Guard guard) => guard.ChangeState(new Patrol());

    public override void Tick(Guard guard)
    {
        base.Tick(guard);
        elapsed++; // expect: PCS0536
    }
}

// ...another class's object, which a change of the state doesn't touch
[System.Serializable]
public class Timer
{
    public int turns;

    public void Run(Guard guard)
    {
        if (guard.seesPlayer)
            guard.ChangeState(new Patrol());
        turns++;
    }
}
