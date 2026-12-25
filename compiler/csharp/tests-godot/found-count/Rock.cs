using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "FoundCountTest", tickRate = 60)]

public struct Main : IScene { }

// How many entities FindAll<T>() finds, read as `.Count` in simulated code: what `.Count()` counts (Field.cs)
public partial class Rock : SimulatedIdentity2D
{
    public int Size = 1;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Rock());
        Spawn(new Field());
    }
}
