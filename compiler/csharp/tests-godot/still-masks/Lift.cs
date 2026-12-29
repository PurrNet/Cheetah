using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// A mask holds up only a body physics moves: a lift's and a walker's own go to what they read, not to the filter
public partial class Lift : SimulatedAnimatableBody3D
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Lift());
        Spawn(new Walker());
        Spawn(new Crate());
    }

    [Simulate] void Step() { SetCollisionMaskValue(2, true); }
}
