using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Target(), new Body { position = new float3(0, 0, 5) }, new Box { size = new float3(1, 1, 1) },
            new Transform { localPosition = new float3(0, 0, 5) });
        Spawn(new Walker(), new Body { type = BodyType.Kinematic }, new Capsule(), new CollisionFilter(),
            new PurrNet.Cheetah.Game.Box3D.CharacterController(), new Transform());
        Spawn(new Shooter(), new Owner(), new Transform());
    }
}
