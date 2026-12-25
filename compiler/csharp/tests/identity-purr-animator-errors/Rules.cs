using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Animator;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Wrong(), new Animated());
}
