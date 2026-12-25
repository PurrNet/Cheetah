// A collider as a condition: whether there is one, as `col != null` asks, for Unity's Collider and Collider2D.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Feet());
        Spawn(new Feet2D());
    }
}
