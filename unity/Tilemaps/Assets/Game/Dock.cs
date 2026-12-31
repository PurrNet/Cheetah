using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Where rafts are made
public class Dock : SimulatedIdentity
{
    public GameObject raftPrefab;

    [Command]
    public void Launch(Vector2 at, [Sender] PlayerID sender = default) => Instantiate(raftPrefab, at, Quaternion.identity);
}
