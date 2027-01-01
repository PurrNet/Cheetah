using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Transform = PurrNet.Cheetah.Builtins.Transform;
using Box3D = PurrNet.Cheetah.Game.Box3D;

public class Mover : SimulatedIdentity
{
    public float turned;

    [Simulate]
    static void Turn(Car car, PurrRigidbody body)
    {
        car.seen = body.mass;
        car.transform.rotation = car.transform.rotation * Quaternion.Euler(0, 1, 0);
        car.transform.position = body.position + car.transform.forward;
    }

    [Simulate]
    static void Look(Mover mine, Sign sign)
    {
        mine.turned = sign.transform.position.y;
        mine.transform.position = sign.transform.position;
    }

    [Simulate] static void Local(Sign sign) => sign.transform.localPosition = sign.transform.localPosition * 0.5f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Sign(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        Spawn(new Sign(), new Mover(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        Spawn(new Car(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) }, new Box3D.Body(), new Box3D.Box { density = 2 });
        Spawn(new Crate(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        Spawn(new Crate(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) }, new Box3D.Body(), new Box3D.Box { density = 2 });
    }
}
