using PurrNet.Cheetah;

public enum Mood { Calm, Angry }
public enum Other { One }
public enum Twin { A = 0, B = 0 }

// A machine of Brute's declared in another class: its hidden field is Brute's, by the machine's name alone
public static class Holder
{
    static readonly StateMachine<Brute, Mood> Away = StateMachine<Brute, Mood>.Of(b => b.mood); // expect: PCS0700
}

public class Brute : SimulatedIdentity
{
    public Mood mood;
    public Other other;
    [Local] public Mood shown;
    public int Hits;

    static readonly StateMachine<Brute, Mood> NotReadonly = StateMachine<Brute, Mood>.Of(b => b.mood); // fine
    static StateMachine<Brute, Mood> Loose = StateMachine<Brute, Mood>.Of(b => b.mood); // expect: PCS0700
    static readonly StateMachine<Brute, Mood> Bare; // expect: PCS0700
    static readonly StateMachine<Brute, Mood> LocalField = StateMachine<Brute, Mood>.Of(b => b.shown); // expect: PCS0700
    static readonly StateMachine<Brute, Mood> NotAField = StateMachine<Brute, Mood>.Of(b => Mood.Calm); // expect: PCS0700
    static readonly StateMachine<Brute, Mood> Twice = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Calm)
        .State(Mood.Calm); // purrc's to say
    static readonly StateMachine<Brute, Mood> NotAMethod = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Angry, enter: b => b.Hits++); // expect: PCS0700
    static readonly StateMachine<Brute, Mood> TakesOne = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Angry, simulate: b => b.Hit(2)); // expect: PCS0700

    protected static readonly StateMachine<Brute, Mood> Machine = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Angry, simulate: b => b.Rage());

    // A virtual state method: an override under Brute would never run
    static readonly StateMachine<Brute, Mood> Overridable = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Calm, simulate: b => b.Sulk()); // expect: PCS0700
    // Two members of one value: the second would never be told apart from the first (purrc's to say)
    public Twin twin;
    static readonly StateMachine<Brute, Twin> SameValue = StateMachine<Brute, Twin>.Of(b => b.twin)
        .State(Twin.A, simulate: b => b.Rage())
        .State(Twin.B, simulate: b => b.Rage());
    // A method lowered to the same name as the machine's own function
    static readonly StateMachine<Brute, Mood> Clash = StateMachine<Brute, Mood>.Of(b => b.mood) // expect: PCS0700
        .State(Mood.Calm, simulate: b => b.Rage());
    int Clash_Run() => Hits;

    // Restarted, never run: its states would never run (purrc's to say)
    static readonly StateMachine<Brute, Mood> NeverRun = StateMachine<Brute, Mood>.Of(b => b.mood)
        .State(Mood.Calm, simulate: b => b.Rage());

    [Simulate]
    void Tick()
    {
        Machine.Run(this);
        if (Hits > 3) NeverRun.Restart(this);
    }

    // What this machine shows: the match runs the machine, a view only reads its field
    [View]
    void Show()
    {
        Machine.Run(this); // expect: PCS0700
        if (Machine.TicksIn(this) > 2) Hits.ToString(); // expect: PCS0700
    }

    protected virtual void Sulk() { }

    [Simulate]
    static void Everyone()
    {
        foreach (var b in Match.FindAll<Brute>())
            Machine.Restart(b); // expect: PCS0700
    }

    void Rage() => Hit(1);
    void Hit(int times) => Hits += times;
}
