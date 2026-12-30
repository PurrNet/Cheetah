// The game packages/test/unity_added_uses_test.c runs: 50 ticks a second. A component the code adds is read, changed and
// called on the lines after, as in Unity; the match has it from the tick's end.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A component the code has just added, read and called, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Fuel : IComponent
{
    public int left;
    public void Burn(int by) => left -= by;
}

public struct Spare : IComponent { public int left; }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Tower { power = 40 }); // One made with its class
        Spawn(new Hinged(), new Body { position = new float3(0, 50, 0), mass = 1 }, new Box());
        Spawn(new Hinged { later = true }, new Body { position = new float3(0, 50, 20), mass = 1 }, new Box());
    }
}
