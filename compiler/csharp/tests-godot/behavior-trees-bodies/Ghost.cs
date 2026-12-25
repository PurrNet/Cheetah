using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Trees and bodies", tickRate = 60)]

public struct Main : IScene { }

// Leaves that change what Godot's node has: its velocity and its layers
public partial class Ghost : SimulatedRigidBody3D
{
    static readonly BehaviorTree<Ghost> Tree = BehaviorTree<Ghost>.Sequence(g => g.Fade(), g => g.Rise());

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Ghost());

    [Simulate]
    void Think() => Tree.Run(this);

    BehaviorStatus Fade()
    {
        SetCollisionLayerValue(1, false);
        CollisionMask |= 2;
        return BehaviorStatus.Success;
    }

    BehaviorStatus Rise()
    {
        LinearVelocity = Vector3.Up;
        return BehaviorStatus.Success;
    }
}
