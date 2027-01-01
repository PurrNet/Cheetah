using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Moved here only", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// Spawns a prefab with no simulated class of its own on it, so that its field alone says it is the match's
public class Spawner : SimulatedIdentity
{
    public GameObject boxPrefab;

    [Simulate]
    void OnTick()
    {
        if (Match.time > 5) Instantiate(boxPrefab, Vector3.up, Quaternion.identity);
    }

    [Command]
    public void Place(Vector3 at, [Sender] PlayerID sender = default) => Instantiate(boxPrefab, at, Quaternion.identity);

    void Update()
    {
        Instantiate(boxPrefab, Vector3.up, Quaternion.identity); // expect: PCS0948
    }
}
