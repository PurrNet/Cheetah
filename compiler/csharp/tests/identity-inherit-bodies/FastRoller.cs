using PurrNet.Cheetah;
using UnityEngine;

// A class under it, with code of its own and an override; its plain Update reads the Rigidbody too
public class FastRoller : Roller
{
    public int boosts;

    protected override float Push() => 3f;

    [Simulate]
    void Boost()
    {
        boosts++;
    }

    [Local] public float shown;

    void Update()
    {
        shown = GetComponent<PurrRigidbody>().linearVelocity.magnitude;
    }
}
