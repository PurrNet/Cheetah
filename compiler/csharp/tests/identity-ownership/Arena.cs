// First-class ownership on SimulatedIdentity (GiveOwnership, RemoveOwnership, owner, isOwner) and
// direct entity-targeted Send vs Match.Send world broadcast.
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Identity ownership and Send", tickRate = 50, maxPlayers = 4)]

public struct Main : IScene { }
public struct Ping : IEvent { public int value; }
public struct Restarted : IEvent { }
public struct RoundReset : IEvent { public int round; }
public struct MatchState : ISingleton { public int resets; }

public class Arena : SimulatedIdentity
{
    public Player playerPrefab;
    public int joined;
    public int round;
    public bool assign;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        var at = new Vector3(joined * 2f, 0, 0);
        // Post-Instantiate GiveOwnership lowers directly into Owner { player = e.player } on Spawn (no unused local)
        var body = Instantiate(playerPrefab, at, Quaternion.identity);
        body.GiveOwnership(e.player);
        body.number = joined;
        joined++;
    }

    [On<Events.PlayerJoined>]
    void JoinSingleLine(Events.PlayerJoined e)
    {
        // Single-line Instantiate(...).GiveOwnership(...)
        Instantiate(playerPrefab).GiveOwnership(e.player);
    }

    [On<Events.PlayerJoined>]
    void JoinConditional(Events.PlayerJoined e)
    {
        var body = Instantiate(playerPrefab);
        if (assign) body.GiveOwnership(e.player);
    }

    [On<Events.PlayerJoined>]
    void JoinAndPing(Events.PlayerJoined e)
    {
        // Kept local because Send uses it after Spawn; GiveOwnership still folds into Spawn
        var body = Instantiate(playerPrefab);
        body.GiveOwnership(e.player);
        body.Send(new Ping { value = 1 });
    }

    [On<Events.PlayerJoined>]
    void SpawnOwned(Events.PlayerJoined e)
    {
        var made = Spawn(new Player { number = 9 });
        made.GetComponent<Player>().GiveOwnership(e.player);
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Player>())
            if (body.owner == e.player) Destroy(body.gameObject);
    }

    [Command]
    public void Restart([Sender] PlayerID sender = default)
    {
        round++;
        foreach (var body in FindAll<Player>()) body.Send(new Restarted());
        Match.Send(new RoundReset { round = round });
    }

    [Command]
    public void Reassign(PlayerID to, [Sender] PlayerID sender = default)
    {
        foreach (var body in FindAll<Player>())
        {
            if (body.owner == sender) body.GiveOwnership(to);
            else body.RemoveOwnership();
        }
    }

    // An object whose class the game doesn't know: its owner is given and taken through the base class, as its own is
    [Command]
    public void GiveRound(PlayerID to, [Sender] PlayerID sender = default)
    {
        foreach (var body in FindAll<Player>())
        {
            var item = body.gameObject;
            if (body.number == round) item.GetComponent<SimulatedIdentity>().GiveOwnership(to);
            else item.GetComponent<SimulatedIdentity>().RemoveOwnership();
        }
        GetComponent<SimulatedIdentity>().GiveOwnership(to);
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Arena());

    [On<RoundReset>]
    static void OnRoundReset(RoundReset r, ref MatchState state) => state.resets = r.round;
}
