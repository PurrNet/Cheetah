using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Inspector", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// The scene's prefab is the bake's (compiler/tests/e2e/identity_events_inspector_baked.purr): a Health whose
// UnityEvents the Inspector wires to its Manager's methods and its Spare's, as PurrListeners.g.cs lists them, placed
// twice. This pair is made in code, and its Health has code's listeners alone.
public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var health = Spawn(new Health()).GetComponent<Health>();
        Spawn(new Manager { watching = health });
    }
}
