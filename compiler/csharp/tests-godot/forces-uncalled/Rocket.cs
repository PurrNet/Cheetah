using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ForcesUncalledTest", tickRate = 60)]

public struct Main : IScene { }

// Godot calls `_IntegrateForces` of the bodies it moves itself, and the match's isn't one
public partial class Rocket : SimulatedRigidBody3D
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Rocket());
        Spawn(new Tug());
        Spawn(new Buoy());
        Spawn(new Raft());
        Spawn(new Barge());
    }

    public override void _IntegrateForces(PhysicsDirectBodyState3D state) => state.ApplyCentralForce(Vector3.Up * 20f); // expect: PCS0947
}
