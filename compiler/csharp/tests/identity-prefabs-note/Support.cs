// What the example in examples.md names and doesn't show: the
// scene and a Spawner made in it. The example itself is Enemy.cs, Bullet.cs and Spawner.cs, text for text
// (the test compares them); objects.tprefab is the prefabs as Unity's bake writes them.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Spawner(), new Transform());
    }
}
