using PurrNet;
using PurrNet.Cheetah;

[assembly: Settings(title = "Runner rooms", maxPlayers = 8)]

public struct Main : IScene { }

// What this machine last saw of the match
public static class LobbyView
{
    public static int ticks, players;

    public static void Set(int tick, int here)
    {
        ticks = tick;
        players = here;
    }
}

public partial class Lobby : SimulatedIdentity
{
    public int ticks, players;

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin() => Match.Spawn(new Lobby());

    [Simulate]
    void Count()
    {
        ticks++;
        View(() => LobbyView.Set(ticks, players));
    }

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined joined) => players++;

    [On<Events.PlayerLeft>]
    void Left(Events.PlayerLeft left) => players--;
}
