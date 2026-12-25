using PurrNet.Cheetah;

[assembly: Settings(title = "Shared rooms", maxPlayers = 8)]

public struct Main : IScene { }

// Two methods in one file: each editor changes one of them, and both changes run in the match (SharedRoomTests.cs)
public partial class Counter : SimulatedIdentity
{
    public int first, second, ticks;

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin() => Match.Spawn(new Counter());

    [Simulate]
    void First()
    {
        ticks++;
        first = 1;
    }

    [Simulate]
    void Second()
    {
        second = 1;
    }
}
