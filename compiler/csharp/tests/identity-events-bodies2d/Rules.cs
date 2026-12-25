// A Ball, a box of 2 kilograms at the origin that nothing pulls, and the Bell it listens to.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A subscriber's own Rigidbody2D", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var bell = Spawn(new Bell()).GetComponent<Bell>();
        Spawn(new Ball { bell = bell }, new Body { gravityScale = 0 }, new Box { density = 2 });
    }
}
