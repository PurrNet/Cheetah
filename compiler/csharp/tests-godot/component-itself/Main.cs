using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Arrivals
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Ogre(), new Burning());
        Spawn(new Ogre(), new Blaze());
    }
}
