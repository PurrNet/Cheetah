// The scene of compiler/tests/e2e/identity_character2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package, at 50 ticks a second, on the ground y = 0: a Hero that runs, and 100 meters to its right a character a
// Coach runs, by its field.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Characters", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static }, new Segment { a = new float2(-500, 0), b = new float2(500, 0) });
        Spawn(new Hero(), new Body { type = BodyType.Kinematic, position = new float2(0, 0.52f) }, new Circle { radius = 0.5f }, new Target(), new CharacterController());
        var coach = Spawn(new Coach());
        Spawn(new Lent { to = coach.GetComponent<Coach>() }, new Body { type = BodyType.Kinematic, position = new float2(100, 0.52f) }, new Circle { radius = 0.5f }, new Target(), new CharacterController());
    }
}
