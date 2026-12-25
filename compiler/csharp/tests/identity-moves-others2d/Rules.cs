// The scene of compiler/tests/e2e/identity_moves_others2d_run_test.c, which ticks the Purr this folder lowers to with
// the Box2D package and holds what each class's comments say:
//
// - a Slab, a kinematic box 2 meters wide and 0.2 thick about (-4, 1);
// - a Ball, a kinematic circle of radius 0.25 at (4, 0.25);
// - a box a meter across at (0, 5), kinematic, with no code;
// - the Lever, which has no body, and holds the first.
//
// Each body has the Box2D package's Target, as the build gives every Rigidbody2D of a game whose code sends another
// object's ("sendsEveryBody2D"): spawned here by hand, as a folder's C# has no bake.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Another object's Rigidbody2D sent to a place, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var slab = Spawn(new Slab(), new Body { type = BodyType.Kinematic, position = new float2(-4, 1) }, new Box { size = new float2(2, 0.2f) },
            new Target());
        Spawn(new Ball(), new Body { type = BodyType.Kinematic, position = new float2(4, 0.25f) }, new Circle { radius = 0.25f }, new Target());
        Spawn(new Crate(), new Body { type = BodyType.Kinematic, position = new float2(0, 5) }, new Box(), new Target());
        Spawn(new Lever { slab = slab.GetComponent<Slab>() });
    }
}
