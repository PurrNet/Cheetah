using PurrNet;
using PurrNet.Cheetah;

public class Seat : SimulatedIdentity
{
    public PlayerID player;
    public bool taken;
    public Lobby by;

    // An event of the game's is sent to an entity, as before
    [On<Seated>]
    void Seated(Seated seated) => by = seated.by;

    [On<Freed>]
    void Free(Freed freed)
    {
        if (player == freed.player) taken = false;
    }

    // Only reads its own: the row's component, with nothing changed through the World
    [On<Events.PlayerJoined>]
    void Count(Events.PlayerJoined joined, ref Score score)
    {
        if (taken) score.taken += 1;
    }

    // Names nothing of its own but the entity
    [On<Events.PlayerLeft>]
    void Left(Events.PlayerLeft left) => entity.Send(new Freed { player = left.player });
}
