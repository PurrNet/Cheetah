using PurrNet.Cheetah;

[assembly: Settings(title = "The body of what a tick made, kept", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

// What each prefab's root is
public class Disc : SimulatedIdentity
{
    public int number;
}
