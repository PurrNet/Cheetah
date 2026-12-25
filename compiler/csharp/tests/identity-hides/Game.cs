// The game this folder's classes run in: a racket, and the stick it turns off in the match.
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var stick = Spawn(new Stick()).GetComponent<Stick>();
        Spawn(new Racket { partner = stick });
    }
}
