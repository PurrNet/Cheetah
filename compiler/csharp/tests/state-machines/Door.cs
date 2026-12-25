using PurrNet.Cheetah;

// A machine whose states have no exit, its enum outside the class, and a second machine on the same class
public enum DoorState { Shut, Open }
public enum LockState { Locked, Free }

public class Door : SimulatedIdentity
{
    public DoorState door;
    public LockState lockState;
    public int Opened;
    public int Freed;
    public int Waited;

    static readonly StateMachine<Door, DoorState> Swing = StateMachine<Door, DoorState>.Of(d => d.door)
        .State(DoorState.Shut)
        .State(DoorState.Open, enter: d => d.Opening(), simulate: d => d.Wait());

    static readonly StateMachine<Door, LockState> Lock = StateMachine<Door, LockState>.Of(d => d.lockState)
        .State(LockState.Locked, simulate: null)
        .State(LockState.Free, enter: d => d.Unlock());

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Match.Spawn(new Door());
    }

    [Simulate]
    void Tick()
    {
        Lock.Run(this);
        if (lockState == LockState.Free) Swing.Run(this);
    }

    void Opening() => Opened += 1;

    void Wait()
    {
        Waited += 1;
        if (Swing.TicksIn(this) >= 10) door = DoorState.Shut;
    }

    void Unlock() => Freed += 1;
}
