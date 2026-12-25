using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Messages : SimulatedIdentity
{
    public int hp;
    public float age;

    // Unity's own messages, unmarked, changing what the simulation owns: the fix writes each in the simulation's own
    // form at once, marked under a name of its own Unity doesn't call
    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        hp = 100;
    }

    [Simulate]
    void OnTick()
    {
        age += Match.deltaTime;
        if (age > 3) Hurt(1);
    }

    /// <summary>As the object goes.</summary>
    [On<Events.Destroyed>]
    void OnDestroyed() => hp = 0;

    // Unity's touch messages, which Unity never sends a simulated body: marked, the simulation sends them, whether
    // they change what it owns or only say so
    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        hp += 10;
    }

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) => Debug.Log("parted");

    [Command]
    void Hurt(int by, [Sender] PlayerID sender = default) => hp -= by;
}
