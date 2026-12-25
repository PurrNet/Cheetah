using PurrNet.Cheetah;

public class Spawner : SimulatedIdentity
{
    public Tapper playerPrefab;

    [On<Events.PlayerJoined>]
    void AddPlayer(Events.PlayerJoined joined)
    {
        foreach (var theirs in FindAll<Tapper>())
            if (theirs.owner == joined.player) return; // They came back, and still have it

        var body = Instantiate(playerPrefab);
        body.GiveOwnership(joined.player);
    }
}
