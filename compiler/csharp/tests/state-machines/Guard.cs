using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "StateMachinesTest", tickRate = 60)]

public struct Main : IScene { }
public struct Alarm : IEvent { }

public class Guard : SimulatedIdentity
{
    public enum State { Patrol, Chase, Attack, Stunned }

    public State state;
    public bool SeesTarget;
    public bool Hit;
    public int Shouts;
    public int Swings;
    public int Readies;
    public int Steps;
    public float Speed;

    // Stunned has only an enter: entered, it runs nothing each tick
    static readonly StateMachine<Guard, State> Machine = StateMachine<Guard, State>.Of(g => g.state)
        .State(State.Patrol, simulate: g => g.Patrol())
        .State(State.Chase, enter: g => g.Shout(), simulate: g => g.Chase(), exit: g => g.Calm())
        .State(State.Attack, enter: g => g.Ready(), simulate: g => g.Swing())
        .State(State.Stunned, enter: g => { g.Stop(); });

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

    void Ready() => Readies += 1;

    void Chase()
    {
        transform.position += Vector3.forward * Speed * Match.deltaTime;
        if (Machine.TicksIn(this) >= 30) state = State.Attack;
    }

    void Calm() => Speed = 0;

    void Swing()
    {
        Swings += 1;
        if (Hit)
        {
            Hit = false;
            Match.Send(new Alarm()); // heard by Hear: the attack starts again
        }
        if (!SeesTarget) state = State.Patrol;
    }

    void Stop() => Speed = 0;
}
