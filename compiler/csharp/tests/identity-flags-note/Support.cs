// What the example in examples.md names and doesn't show: the scene and a Door made
// in it. The example itself is Door.cs, text for text (the test compares them).

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Door());
    }
}
