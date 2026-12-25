// The world of compiler/tests/e2e/identity_stays_cost2d_test.c, which times a tick of it: `count` triggers with a
// body in each (kinematic, drifting a tenth of a meter a second, so that it never sleeps and stays in for the run),
// every trigger heard by a Listener, whose OnTriggerStay2D runs each tick of each pair, where the host sets `stays`, and by
// a Quiet, which hears only the Enter, where it doesn't. What a Stay costs a pair a tick is the difference.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What a 2D Stay costs", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Size : ISingleton
{
    public int count;
    public bool stays;
    public int made;
}

public static class Rules
{
    // Spawned at the first tick, once the host has set the size
    [Simulate]
    static void Setup(ref Size size)
    {
        for (; size.made < size.count; size.made++)
        {
            int i = size.made;
            var at = new float2(3 * (i % 40), 3 * (i / 40));
            if (size.stays)
                Spawn(new Listener(), new Body { type = BodyType.Static, position = at }, new Box { size = new float2(2, 2), sensor = true });
            else
                Spawn(new Quiet(), new Body { type = BodyType.Static, position = at }, new Box { size = new float2(2, 2), sensor = true });
            Spawn(new Body { type = BodyType.Kinematic, position = at, velocity = new float2(0.1f, 0) }, new Circle { radius = 0.25f });
        }
    }
}
