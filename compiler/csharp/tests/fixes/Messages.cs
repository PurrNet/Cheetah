using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Messages : SimulatedIdentity
{
    public int hp;
    public float age;

    // Unity's own messages, unmarked, changing what the simulation owns: the fix writes each in the simulation's own
    // form at once, marked under a name of its own Unity doesn't call
    void Awake()
    {
        hp = 100;
    }

    void Update()
    {
        age += Time.deltaTime;
        if (age > 3) Hurt(1);
    }

    /// <summary>As the object goes.</summary>
    void OnDestroy() => hp = 0;

    // Unity's touch messages, which Unity never sends a simulated body: marked, the simulation sends them, whether
    // they change what it owns or only say so
    void OnTriggerEnter(Collider other)
    {
        hp += 10;
    }

    void OnCollisionExit(Collision collision) => Debug.Log("parted");

    [Command]
    void Hurt(int by, [Sender] PlayerID sender = default) => hp -= by;
}
