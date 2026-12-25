// What the package's PlayerSpawner does (unity/dev.purrnet.cheetah/Runtime/Components): a prefab of any class, whose
// owner is given through `GetComponent<SimulatedIdentity>()`, and a local that is the spawner's Transform, then a point's.
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Player spawner", tickRate = 50, maxPlayers = 4)]

public struct Main : IScene { }

public class PlayerSpawner : SimulatedIdentity
{
    public GameObject playerPrefab;
    public List<Transform> spawnPoints = new List<Transform>();
    public bool despawnOnLeave = true;

    int next;
    Dictionary<PlayerID, GameObject> players = new Dictionary<PlayerID, GameObject>();

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        if (players.TryGetValue(e.player, out var last) && last != null)
        {
            if (e.rejoined) return; // They still have their body
            // It was somebody else's, who had their number before them, and isn't theirs to steer
            if (despawnOnLeave) Destroy(last);
            else last.GetComponent<SimulatedIdentity>().RemoveOwnership();
        }
        var at = transform;
        if (spawnPoints.Count > 0)
        {
            at = spawnPoints[next % spawnPoints.Count];
            next++;
        }
        var spawned = Instantiate(playerPrefab, at.position, at.rotation); // expect: PCS0938
        spawned.GetComponent<SimulatedIdentity>().GiveOwnership(e.player);
        players[e.player] = spawned;
    }

    [On<Events.PlayerLeft>]
    void Left(Events.PlayerLeft e)
    {
        if (!despawnOnLeave || !players.TryGetValue(e.player, out var spawned)) return; // It is theirs still, should they come back
        players.Remove(e.player);
        if (spawned != null) Destroy(spawned);
    }
}
