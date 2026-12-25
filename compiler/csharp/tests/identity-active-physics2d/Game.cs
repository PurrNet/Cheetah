// An object turned off and on with its 2D physics, as Unity's 2D physics has it:
// a plank resting on the ground turns itself off in its third tick, and the keeper turns it
// back on in its sixth. Turned off, its body leaves the physics, and both it and the ground hear the exit, as Unity's 2D
// physics sends both (Physics2D.callbacksOnDisable); back, both hear the enter again. A turn adds and removes Box2D.Off
// beside UnityEngine.Inactive, and a 2D exit's handler is as it was.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active physics 2D", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ground(), new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) });
        var plank = Spawn(new Plank(), new Body { position = new float2(0, 0.5f) }, new Box()).GetComponent<Plank>();
        Spawn(new Keeper { plank = plank });
    }
}
