using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Bodies snapped where they are put")]

public struct Main : IScene { }

public struct Moved : IEvent
{
    public bool home;
    public Vector3 by;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Rig(), new Body(), new Box());
    }
}
