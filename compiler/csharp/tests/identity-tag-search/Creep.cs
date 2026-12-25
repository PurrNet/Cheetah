using PurrNet.Cheetah;
using UnityEngine;

// What the turrets aim at: each takes the tag its `kind` holds as it is made, and walks toward the turrets a meter a
// tick.
public class Creep : SimulatedIdentity
{
    public string kind = "Enemy";
    public int walked;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = kind;
    }

    [Simulate] public void OnTick()
    {
        walked++;
        transform.position += new Vector3(-1f, 0f, 0f);
    }
}
