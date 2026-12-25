// Each class made with what its methods' parameters need: a Spawn without the body is PCS0505, as it is for a
// GetComponent<PurrRigidbody>() used with no test.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Box2D = PurrNet.Cheetah.Game.Box2D;
using Box3D = PurrNet.Cheetah.Game.Box3D;

[assembly: Settings(title = "Bodies handed as parameters", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.PlayerLeft>] static void Clear(ref Fuel fuel) => fuel.left = 0;
    [On<Events.PlayerJoined>] static void Joined(Handed mine, PurrRigidbody rb, in Fuel fuel) => mine.speed = rb.mass + fuel.left;
    [On<Events.Spawned>] static void SetupBody(Handed mine, PurrRigidbody rb) { rb.mass = 4; mine.ticks++; }
    [Simulate] static void Fall(PurrRigidbody rb) { rb.AddForce(UnityEngine.Vector3.down); }
    [Simulate] static void Watch(Handed mine, in PurrRigidbody rb) => mine.speed = rb.linearVelocity.magnitude;
    [Simulate] static void Count(Handed mine, PurrRigidbody rb) => mine.ticks++;
    [Simulate] static void Twice(PurrRigidbody a, PurrRigidbody b) { a.angularDamping = b.linearDamping; }
    [Simulate] static void Walk(UnityEngine.CharacterController controller) { controller.Move(UnityEngine.Vector3.forward * Match.deltaTime); }
    [Simulate] static void Hop(PurrRigidbody2D rb) { rb.AddForce(UnityEngine.Vector2.up, UnityEngine.ForceMode2D.Impulse); }
    [View, Native] static void Show(Handed mine, PurrRigidbody rb) => mine.shown = rb.linearVelocity.magnitude;
    [On<Events.Spawned>, Local] static void Heard(Handed mine, PurrRigidbody rb) => mine.shown = rb.mass;
    [View] static void Bodies(PurrRigidbody rb) { }
    [View] static void FlatBodies(in PurrRigidbody2D rb) { }
    [View] static void Speed(Handed mine, PurrRigidbody rb) => mine.shown = rb.linearVelocity.magnitude;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new BounceOnSpace(), new Box3D.Body(), new Box3D.Box { density = 2 });
        Spawn(new Handed(), new Box3D.Body { gravityScale = 0 }, new Box3D.Box { density = 2 }, new Box3D.Target(), new Box3D.BodySettings(),
            new Fuel { left = 3 });
        Spawn(new Strider(), new Transform { localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Box3D.Body { type = Box3D.BodyType.Kinematic }, new Box3D.Capsule { offset = new float3(0, 1, 0) }, new Box3D.CharacterController(), new Box3D.Target(),
            new Box3D.CollisionFilter());
        Spawn(new Hopper(), new Box2D.Body(), new Box2D.Box { density = 2 });
    }
}
