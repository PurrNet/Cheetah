// The scene of compiler/tests/e2e/identity_wheels_run_test.c, which ticks the Purr this folder lowers to with the Box3D
// package, at 50 ticks a second, on the plane y = 0:
//
// - a car of 1500 kg at the origin, 4 meters by 2, with a wheel of 0.35 m at each corner on an object of its own under
//   the car's (Driver.cs): the driver holds the front two, the back two in an array and all four as two axles;
// - a trailer of 400 kg at (20, 0, 0) on four wheels, one of them with the Tuner (Tuner.cs), which reads and sets every
//   member of its own;
// - a Mechanic on a wheel of the trailer (Mechanic.cs), who minds another of its wheels.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Wheels", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    static readonly float3 Down = new float3(0, -0.5f, 0);

    static void Fit(Entity car, int at, float3 center)
        => Spawn(new Corner { car = car.GetComponent<Driver>(), at = at }, new Part { of = car }, new Wheel { center = center, radius = 0.35f, mass = 20 });

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = Down }, new Box { size = new float3(200, 1, 200) });

        var car = Spawn(new Driver(), new Body { position = new float3(0, 0.8f, 0), mass = 1500 }, new Box { size = new float3(2, 0.6f, 4) });
        Fit(car, 0, new float3(-0.9f, 0, 1.4f));
        Fit(car, 1, new float3(0.9f, 0, 1.4f));
        Fit(car, 2, new float3(-0.9f, 0, -1.4f));
        Fit(car, 3, new float3(0.9f, 0, -1.4f));

        var trailer = Spawn(new Body { position = new float3(20, 0.8f, 0), mass = 400 }, new Box { size = new float3(1.6f, 0.6f, 2) });
        Spawn(new Gauge(), new Part { of = trailer }, new Wheel { center = new float3(-0.8f, 0, 0.8f), radius = 0.35f });
        var spare = Spawn(new Corner(), new Transform { localPosition = new float3(0.8f, 0, 0.8f), localRotation = quaternion.identity, localScale = new float3(2, 2, 2) }, new Part { of = trailer }, new Wheel { center = new float3(0.8f, 0, 0.8f), radius = 0.35f });
        Spawn(new Tuner(), new Part { of = trailer }, new Wheel { center = new float3(-0.8f, 0, -0.8f), radius = 0.35f });
        Spawn(new Mechanic { beside = spare.GetComponent<Corner>() }, new Part { of = trailer }, new Wheel { center = new float3(0.8f, 0, -0.8f), radius = 0.35f });
    }
}
