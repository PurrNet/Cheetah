using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GodotStateMachinesTest", tickRate = 60)]

public struct Main : IScene { }
public struct Alarm : IEvent { }

public partial class Guard : SimulatedIdentity
{
    public enum State { Patrol, Chase, Attack }

    public State state;
    public bool SeesTarget;
    public int Shouts;
    public int Swings;
    public int Steps;
    public float Speed;

    static readonly StateMachine<Guard, State> Machine = StateMachine<Guard, State>.Of(g => g.state)
        .State(State.Patrol, simulate: g => g.Patrol())
        .State(State.Chase, enter: g => g.Shout(), simulate: g => g.Chase(), exit: g => g.Calm())
        .State(State.Attack, simulate: g => g.Swing());

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Guard());
    }

    [Simulate]
    void Think() => Machine.Run(this);

    [On<Alarm>]
    void Hear() => Machine.Restart(this);

    void Patrol()
    {
        Steps += 1;
        if (SeesTarget) state = State.Chase;
    }

    void Shout() => Shouts += 1;

    void Chase()
    {
        Speed += 1;
        if (Machine.TicksIn(this) >= 30) state = State.Attack;
    }

    void Calm() => Speed = 0;

    void Swing()
    {
        Swings += 1;
        if (Swings % 10 == 0) Match.Send(new Alarm());
        if (!SeesTarget) state = State.Patrol;
    }
}
