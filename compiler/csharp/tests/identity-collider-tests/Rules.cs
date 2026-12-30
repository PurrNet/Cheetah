// A collider as a condition: whether there is one, as `col != null` asks, for Unity's Collider and Collider2D. And one
// kept in a field, or a joint, asked in a method that needs nothing else of the match.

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
        Spawn(new Kept());
    }
}
