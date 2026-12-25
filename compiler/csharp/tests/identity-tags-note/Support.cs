// What the examples in examples.md leave out: the scene and what is
// in it. The other files are those examples to the letter. ../tags is the same game written by hand with
// components for the tags and queries in static methods, as a person writes it: its schedule must be this one's
// (twin.txt).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tags", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Totals : ISingleton
{
    public int enemies;
    public int turrets;
    public int anyHealth;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Enemy(), new Transform { localPosition = new float3(1, 0, 0) });
        Spawn(new Enemy { health = 1 }, new Transform { localPosition = new float3(9, 0, 0) });
        Spawn(new Turret());
    }
}
