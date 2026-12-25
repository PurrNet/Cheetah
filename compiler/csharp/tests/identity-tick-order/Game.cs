// Tick ordering with `[Before<T>]`/`[After<T>]`, `[Before(Stages.*)]`/`[After(Stages.*)]`, and zero-parameter
// `[On<T>]` / `[On<T>, Local]` / `[On<T>, Local, Verified]` handlers.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tick order", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Hit : IEvent
{
    public int damage;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Prep());
        Spawn(new Player());
        Spawn(new CameraRig());
        Spawn(new Mover(), new PurrNet.Cheetah.Game.Box3D.Body(), new PurrNet.Cheetah.Game.Box3D.Box());
    }
}
