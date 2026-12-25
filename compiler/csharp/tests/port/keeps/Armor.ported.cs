using PurrNet.Cheetah;
using UnityEngine;

[System.Serializable]
public struct Stats
{
    public int hp;
    public int armor;
}

// Armor that wears down, and floats up as it does.
public class Armor : SimulatedIdentity
{
    public Stats stats;

    [Simulate]
    void FixedUpdate()
    {
        if (stats.armor > 0)
            stats.armor -= 1;
        transform.position += Vector3.up * 0.1f;
    }
}
