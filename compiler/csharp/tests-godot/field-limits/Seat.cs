using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;

public struct Main : IScene { }

public struct Selection
{
    [Min(0), Max(9)] public int Index;
}

public struct Controls : IInput
{
    [Clamp(-1, 1)] public int Direction;
    public Selection Choice;
}

public partial class Seat : SimulatedIdentity
{
    public int Reservations;

    [On<Events.PlayerJoined>]
    static void Joined(Events.PlayerJoined e) =>
        Match.Spawn(new Seat(), new Owner { player = e.Player });

    [Command, WithOwnership]
    public void Reserve([Min(0)] int count) => Reservations += count;
}
